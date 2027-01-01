#!/usr/bin/env python3
"""Baixa o kernel e o Mesa da BC-250 e garante que são sempre os mesmos arquivos.

O repositório de origem não assina os pacotes. Por isso, na primeira vez, as versões e as somas ficam anotadas em um
arquivo; dali em diante, só entra na ISO exatamente aquilo. "atualizar" aceita versões novas.
    bc250.py PASTA_DO_CACHE ARQUIVO_DE_VERSOES PASTA_DO_REPO [atualizar]
"""
import hashlib, io, os, re, shutil, subprocess, sys, tarfile, urllib.request

ORIGEM = os.environ.get("CRONOS_ORIGEM_BC250", "https://github.com/MastaG/linux-cachyos-bc250/releases/download/repo")
BASES = {"linux-cachyos-bc250": "7.4", "mesa": "26.3", "lib32-mesa": "26.3"}     # as séries que foram conferidas
# De outras placas, ou sem uso em um console.
FORA = re.compile(r"-(debug|docs|headers)$|gfxstream|nouveau|asahi|panfrost|broadcom|freedreno|intel|dzn|powervr|opencl")


def sair(texto):
    sys.exit(f"\nPAREI: {texto}\n")


def abrir(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "cronos-iso"}), timeout=60)


def lista():
    """O índice do repositório: um .tar com um arquivo "desc" por pacote."""
    dados = abrir(f"{ORIGEM}/bc250-cachyos.db").read()
    if dados[:4] == b"\x28\xb5\x2f\xfd":
        dados = subprocess.run(["zstd", "-dc"], input=dados, stdout=subprocess.PIPE, check=True).stdout
    pacotes = []
    with tarfile.open(fileobj=io.BytesIO(dados)) as t:
        for m in t:
            if not m.name.endswith("/desc"):
                continue
            campos = dict(re.findall(r"%(\w+)%\n(.*?)(?:\n\n|\Z)", t.extractfile(m).read().decode(), re.S))
            pacotes.append(campos)
    return [p for p in pacotes if p.get("BASE") in BASES and not FORA.search(p["NAME"])]


def soma(arq):
    h = hashlib.sha256()
    with open(arq, "rb") as f:
        while b := f.read(1 << 20):
            h.update(b)
    return h.hexdigest()


def main(cache, anotado, repo, atualizar):
    fixos = []
    if os.path.exists(anotado) and not atualizar:
        with open(anotado) as f:
            fixos = [l.split() for l in f if l.strip() and not l.startswith("#")]
    if not fixos:
        achados = lista()
        faltam = [b for b in BASES if not any(p["BASE"] == b for p in achados)]
        if faltam:
            sair(f"o repositório da BC-250 está sem {', '.join(faltam)}. Tente mais tarde.")
        for p in achados:
            versao = p["VERSION"].split(":")[-1]
            if not versao.startswith(BASES[p["BASE"]] + ".") and not atualizar:
                sair(f"{p['NAME']} agora está na versão {versao}, e a conferida é a {BASES[p['BASE']]}. "
                     "Me avise antes, ou use \"./cronos.sh atualizar\" para aceitar.")
        fixos = sorted([p["NAME"], p["VERSION"], p["FILENAME"], p["SHA256SUM"]] for p in achados)
    os.makedirs(cache, exist_ok=True)
    for nome, versao, arquivo, certa in fixos:
        if "/" in arquivo or arquivo.startswith("."):
            sair(f"nome de arquivo estranho no repositório: {arquivo}")
        destino = os.path.join(cache, arquivo)
        if not (os.path.exists(destino) and soma(destino) == certa):
            print(f"  baixando {nome} {versao}", flush=True)
            try:
                with abrir(f"{ORIGEM}/{arquivo}") as r, open(destino + ".parte", "wb") as f:
                    shutil.copyfileobj(r, f, 1 << 20)
            except OSError as e:
                sair(f"não consegui baixar {arquivo} ({e}). Se a versão saiu do ar, use \"./cronos.sh atualizar\".")
            if soma(destino + ".parte") != certa:
                os.remove(destino + ".parte")
                sair(f"{arquivo} não é o arquivo esperado. Pode ser um download com defeito: tente de novo.")
            os.replace(destino + ".parte", destino)
        shutil.copy(destino, os.path.join(repo, arquivo))
    with open(anotado, "w") as f:
        f.write("# Kernel e Mesa da BC-250 usados na ISO: nome, versão, arquivo e soma. Não edite.\n")
        f.writelines(" ".join(x) + "\n" for x in fixos)
    print(f"  {len(fixos)} pacotes da BC-250 conferidos.")


if __name__ == "__main__":
    main(*sys.argv[1:4], len(sys.argv) > 4 and sys.argv[4] == "atualizar")
