#!/usr/bin/python3
"""Unidades (CUs) da GPU da BC-250: liga, testa e procura as que têm defeito.

Quem decide o que escrever na placa é o bc250-cu-live-manager (de WinnieLV), o mesmo que o BC250 Control Center usa. Ele não
traz uma licença, então não vem junto: é baixado da página do autor quando a pessoa pede o desbloqueio, sempre na mesma versão e
conferido. Ele fala com a placa pelo registros.py, daqui. A leitura da tabela dele segue o Control Center (licença MIT).

As 40 CUs ficam em 4 fileiras de 5 pares. A placa vem com 12 pares ligados (24 CUs). Cada fileira vira uma máscara
de 5 bits: 0x07 = os três primeiros pares, 0x1f = os cinco.

  cu.py testar ESTADO SEGUNDOS M0 M1 M2 M3     liga e testa; se falhar, procura quais pares são os ruins
  cu.py desbloquear ESTADO SEGUNDOS N [tudo]   o mesmo, escolhendo sozinho os pares para chegar a N unidades
  cu.py continuar ESTADO SEGUNDOS              retoma a procura depois de um travamento
  cu.py salvar ESTADO [servico]                passa a ligar com o PC o que foi aprovado
  cu.py aplicar ESTADO M0 M1 M2 M3             liga agora estas, que já foram aprovadas
  cu.py reaplicar ESTADO                       liga agora o que já está salvo para ligar com o PC
  cu.py ler ESTADO                             só lê o que está ligado agora
  cu.py fabrica ESTADO                         volta às unidades de fábrica, agora e ao ligar o PC
"""
import contextlib
import fcntl
import glob
import hashlib
import json
import os
import pathlib
import pwd
import re
import select
import signal
import stat
import subprocess
import sys
import time
import urllib.request

AQUI = pathlib.Path(__file__).resolve().parent
RAIZ = pathlib.Path(os.environ.get("CRONOS_CU_RAIZ", "/"))        # outra pasta no lugar de "/", nos testes
TESTE = "CRONOS_CU_RAIZ" in os.environ
NOSSA = RAIZ / "var/lib/cronos/cu/bc250-cu-live-manager"
REGISTROS = NOSSA.with_name("registros.py")                       # cópia ao lado: o serviço que liga com o PC também usa
ORIGEM = os.environ.get("CRONOS_CU_ORIGEM") if TESTE else None
ORIGEM = ORIGEM or "https://raw.githubusercontent.com/WinnieLV/bc250-cu-live-manager/a929085d791f126ce76a60eb609610820fb08066/bc250-cu-live-manager.sh"
SOMA = "304d0b51838ec4ffc80c56894c4867a04523bf1ba27e51f662cbfc79616e442d"
UMR = ("usr/bin/umr", "usr/local/bin/umr", "opt/umr/build/src/app/umr")      # onde a ferramenta procura o da AMD
FERRAMENTAS = ("var/lib/cronos/cu/bc250-cu-live-manager", "var/lib/bc250-control-center/bc250-cu-live-manager", "var/lib/bc250-cu-live-manager/umr/bc250-cu-live-manager",
               "usr/local/bin/bc250-cu-live-manager", "var/usrlocal/bin/bc250-cu-live-manager", "usr/bin/bc250-cu-live-manager")
CONFIG = RAIZ / "etc/bc250-cu-live-manager.conf"
SERVICO = "bc250-cu-live-manager.service"
TRAVA = RAIZ / "run/bc250-control-center-cu.lock"                 # a mesma do Control Center
AGORA = RAIZ / "run/cronos/cu.json"                               # o que está ligado, para o launcher mostrar
TABELA = RAIZ / "run/cronos/cu-tabela.txt"                        # a tabela da ferramenta, que o launcher repassa ao Control Center
PELO_SERVICO = os.environ.get("CRONOS_SERVICO") == "1"            # quem chamou foi o serviço de ajustes, e não um Terminal
FILEIRAS = ("SE0.SH0", "SE0.SH1", "SE1.SH0", "SE1.SH1")
FABRICA = (0x07, 0x07, 0x07, 0x07)
LIMITE_CALOR = 95
CURTO = int(os.environ.get("CRONOS_CU_CURTO", "40"))              # segundos por par, na procura
MEDIR = 1 if TESTE else 12                                        # segundos só com as de fábrica, para comparar a velocidade
# O kernel do CronOS sabe ligar as unidades enquanto o driver abre. Aí o driver já conta todas, e quem pergunta a ele (LACT, Vulkan)
# vê o número certo. Ligadas depois, elas trabalham, mas a conta do driver, feita uma vez só, continua em 24.
MASCARA_NO_KERNEL = RAIZ / "sys/module/amdgpu/parameters/bc250_cc_wgp_mask"
INSTALADO = RAIZ / "etc/cronos/instalado"


class Parar(Exception):
    """Não dá para continuar. O texto vai para a tela."""


def dizer(texto="", fim="\n"):
    with contextlib.suppress(OSError):     # o Terminal pode ter sido fechado: desfazer é mais importante que avisar
        print(texto, end=fim, flush=True)


def sinal(**k):
    """Recado para o launcher, no meio do texto: andamento, pergunta ou resultado."""
    if PELO_SERVICO:
        dizer("\x1e" + json.dumps(k, ensure_ascii=False))


def encerrar(texto):
    dizer(texto)
    sinal(fim=texto)


def contar(mascaras):
    return sum(bin(m).count("1") * 2 for m in mascaras)


def pares(mascaras):
    return [(f, p) for f in range(4) for p in range(5) if mascaras[f] >> p & 1]


def juntar(base, lista):
    m = list(base)
    for f, p in lista:
        m[f] |= 1 << p
    return tuple(m)


def escolher(quantas, resultados):
    """Os pares para chegar à quantidade: um por fileira de cada vez, pulando os ruins."""
    m = list(FABRICA)
    for p in (3, 4):
        for f in range(4):
            if contar(m) < quantas and resultados.get(codigo((f, p))) != "ruim":
                m[f] |= 1 << p
    return tuple(m)


def codigo(par):
    return f"{par[0] // 2}.{par[0] % 2}.{par[1]}"


def nome(par):
    return f"par {par[1] + 1} da fileira {par[0] + 1}"


def boot():
    try:
        return (RAIZ / "proc/sys/kernel/random/boot_id").read_text().strip()
    except OSError:
        return "?"


def gravar(arquivo, dados, dono=None):
    """Vai para o disco na hora: se o PC travar, dá para saber onde parou."""
    arquivo.parent.mkdir(parents=True, exist_ok=True)
    novo = arquivo.with_name(arquivo.name + ".novo")
    with contextlib.suppress(OSError):
        novo.unlink()
    with open(novo, "x") as f:
        json.dump(dados, f)
        f.flush()
        os.fsync(f.fileno())
    os.chmod(novo, 0o644)
    if dono:
        os.chown(novo, *dono)
    os.replace(novo, arquivo)
    with contextlib.suppress(OSError):
        d = os.open(arquivo.parent, os.O_RDONLY)
        os.fsync(d)
        os.close(d)


class Estado:
    """O que já se sabe dos pares desta placa. Fica na pasta do usuário."""

    def __init__(self, arquivo):
        self.arquivo = pathlib.Path(arquivo)
        pasta = self.arquivo.parent.stat()
        self.dono = (pasta.st_uid, pasta.st_gid)
        try:
            self.d = json.loads(self.arquivo.read_text())
            assert isinstance(self.d.get("pares", {}), dict)
        except (OSError, ValueError, AssertionError, AttributeError):
            self.d = {}
        self.d.setdefault("pares", {})

    def por(self, **k):
        self.d.update(k)
        gravar(self.arquivo, self.d, self.dono if os.geteuid() == 0 else None)

    def par(self, p, resultado):
        self.d["pares"][codigo(p)] = resultado
        self.por()


def deixar_tabela(tabela):
    """O texto da própria ferramenta. O launcher o copia para onde o Control Center guarda a última leitura dele."""
    with contextlib.suppress(OSError):
        TABELA.parent.mkdir(parents=True, exist_ok=True)
        novo = TABELA.with_name(TABELA.name + ".novo")
        novo.write_text(tabela.strip() + "\n")
        novo.chmod(0o644)
        novo.replace(TABELA)


def por_arquivo(destino, dados):
    """Como programa do administrador, e inteiro de uma vez."""
    destino.parent.mkdir(parents=True, exist_ok=True)
    destino.parent.chmod(0o755)
    novo = destino.with_name(destino.name + ".novo")
    with contextlib.suppress(OSError):
        novo.unlink()
    with open(os.open(novo, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o700), "wb") as f:
        f.write(dados)
        f.flush()
        os.fsync(f.fileno())
    novo.chmod(0o755)
    novo.replace(destino)


def baixar():
    dizer("Baixando o programa que liga as unidades, da página do autor…")
    sinal(pct=-1, texto="Baixando o programa que liga as unidades")
    try:
        with urllib.request.urlopen(urllib.request.Request(ORIGEM, headers={"User-Agent": "cronos"}), timeout=30) as r:
            d = r.read(1 << 20)
    except OSError as e:
        raise Parar(f"Não consegui baixar o programa que liga as unidades. Confira a internet e tente de novo. ({e})") from None
    if hashlib.sha256(d).hexdigest() != SOMA:
        raise Parar("O programa que liga as unidades veio diferente do que foi conferido. Ele não foi usado, e nada foi mudado.")
    por_arquivo(NOSSA, d)


# ---- A ferramenta que fala com a placa ----
class Placa:
    LINHA = re.compile(r"\|\s*(SE[01]\.SH[01])\s*\|\s*" + r"\s*\|\s*".join([r"(D\+|S\+|D!|--)"] * 5) + r"\s*\|\s*(0x[0-9a-f]+)\s*\|\s*[^|]+?\s*\|\s*(\d+)\s*/\s*10\s*\|", re.I)
    TOTAL = re.compile(r"^\s*CUs\s+active\s*&\s*routed\s*:\s*(\d+)\s*/\s*40\s*$", re.I | re.M)

    def __init__(self, preparar=True):
        with contextlib.suppress(OSError):
            if (RAIZ / "sys/module/amdgpu/parameters/bc250_cc_write_mode").read_text().strip() == "3":
                raise Parar("O kernel deste sistema já liga todas as unidades sozinho (bc250_cc_write_mode=3). Não há o que mudar aqui.")
        self.programa = next((RAIZ / f for f in FERRAMENTAS if self.confiavel(RAIZ / f)), None)
        if not self.programa:
            if not preparar:
                raise Parar("O programa que liga as unidades ainda não foi baixado. Use Desbloquear unidades da GPU.")
            baixar()
            self.programa = NOSSA
        self.umr = None
        if not any(os.access(RAIZ / u, os.X_OK) for u in UMR):
            self.umr = REGISTROS
            nosso = (AQUI / "registros.py").read_bytes()
            if not self.confiavel(REGISTROS) or REGISTROS.read_bytes() != nosso:
                por_arquivo(REGISTROS, nosso)
            if not TESTE:
                # A ferramenta esconde o motivo quando não consegue ler a placa. Aqui ele aparece.
                r = subprocess.run([str(REGISTROS), "conferir"], capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL)
                if r.returncode:
                    raise Parar("Não dá para mudar as unidades: " + (r.stdout.strip() or "sem explicação").replace("[ERROR] ", ""))
        self.mascaras = self.driver = self.guardada = None
        self.vazao = self.base = 0            # velocidade medida no último teste, e só com as de fábrica
        self.quedas = quedas()

    @staticmethod
    def confiavel(p):
        """Vai rodar como administrador: só serve se ninguém mais puder alterar o arquivo."""
        try:
            s = p.lstat()
        except OSError:
            return False
        return stat.S_ISREG(s.st_mode) and bool(s.st_mode & stat.S_IXUSR) and not s.st_mode & 0o022 and (s.st_uid in (0, 65534) or TESTE)

    def chamar(self, *a, tempo=180):
        e = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LANG": "C.UTF-8", "LC_ALL": "C.UTF-8"} | ({"UMR": str(self.umr)} if self.umr else {}) | ({k: v for k, v in os.environ.items() if k.startswith("CRONOS_")} if TESTE else {})
        try:
            r = subprocess.run([str(self.programa), *a], capture_output=True, text=True, timeout=tempo, env=e, stdin=subprocess.DEVNULL, start_new_session=True)
        except (OSError, subprocess.TimeoutExpired) as x:
            raise Parar(f"A ferramenta das CUs não respondeu: {x}") from x
        if r.returncode != 0:
            raise Parar("A ferramenta das CUs recusou o pedido: " + ((r.stderr.strip() or r.stdout.strip()).splitlines() or ["sem explicação"])[-1][:300])
        return r.stdout

    def ler(self):
        t = self.chamar("status", tempo=60)
        linhas = {}
        for m in self.LINHA.finditer(t):
            marcas = [m.group(i).upper() for i in range(2, 7)]
            ligados = sum(1 << i for i, x in enumerate(marcas) if x in ("D+", "S+"))
            # A tabela traz a mesma informação de três jeitos. Se não baterem, não dá para confiar nela.
            if int(m.group(7), 16) != ligados or int(m.group(8)) != bin(ligados).count("1") * 2 or m.group(1).upper() in linhas:
                raise Parar("A leitura das CUs veio incoerente. Nada foi mudado.")
            linhas[m.group(1).upper()] = (ligados, sum(1 << i for i, x in enumerate(marcas) if x in ("D+", "D!")))
        total = self.TOTAL.findall(t)
        if set(linhas) != set(FILEIRAS) or len(total) != 1 or int(total[0]) != contar([linhas[f][0] for f in FILEIRAS]):
            raise Parar("Não entendi a tabela de CUs que a ferramenta mostrou. Ela pode ser de uma versão mais nova.")
        deixar_tabela(t)
        self.mascaras = tuple(linhas[f][0] for f in FILEIRAS)
        self.driver = tuple(linhas[f][1] for f in FILEIRAS)
        with contextlib.suppress(OSError):
            gravar(AGORA, {"schema": 1, "boot_id": boot(), "cu_active_cus": contar(self.mascaras), "cu_total_cus": 40, "mascaras": list(self.mascaras)})
        return self.mascaras

    def fabrica(self):
        """As 24 que a placa traz. O driver as encontra ao ligar, a não ser que o kernel já tenha ligado as outras."""
        if self.driver and contar(self.driver) == 24:
            return self.driver
        return self.guardada or FABRICA

    def aplicar(self, novas):
        antes = self.ler()
        # Primeiro desliga, depois liga: se parar no meio, nunca há mais unidades ligadas do que o pedido.
        fora = [codigo(p) for p in pares(antes) if p not in pares(novas)]
        dentro = [codigo(p) for p in pares(novas) if p not in pares(antes)]
        if fora:
            self.chamar("--yes", "disable-wgp", *fora)
        if dentro:
            self.chamar("--yes", "enable-wgp", *dentro)
        if self.ler() != tuple(novas):
            raise Parar("A placa não ficou com as unidades pedidas. Reinicie o PC para voltar ao normal.")


@contextlib.contextmanager
def exclusivo():
    TRAVA.parent.mkdir(parents=True, exist_ok=True)
    with open(TRAVA, "a") as f:
        try:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            raise Parar("Outro programa está mudando as CUs agora. Espere ele terminar e tente de novo.") from None
        yield


# ---- Teste ----
def quedas():
    """Quantas vezes o driver já reiniciou a placa desde que o PC ligou."""
    if TESTE:
        with contextlib.suppress(OSError, ValueError):
            return int((RAIZ / "quedas").read_text())
        return 0
    try:
        t = subprocess.run(["dmesg"], capture_output=True, text=True, timeout=20).stdout
    except (OSError, subprocess.TimeoutExpired):
        return 0
    return len(re.findall(r"amdgpu.*(?:GPU reset|ring \S+ timeout)", t))


def sensor():
    for n in glob.glob(str(RAIZ / "sys/class/hwmon/hwmon*/name")):
        with contextlib.suppress(OSError, ValueError):
            if pathlib.Path(n).read_text().strip() == "amdgpu":
                t = pathlib.Path(n).with_name("temp1_input")
                int(t.read_text())
                return t
    return None


def carga(segundos, termometro, parte=(0, 1), texto=""):
    """Ocupa a placa com contas de resultado conhecido. Devolve (motivo, graus, velocidade); motivo vazio = passou."""
    antes, quente, inicio = quedas(), 0, time.monotonic()
    # A conta roda com o seu usuário, e não como administrador.
    quem = {}
    uid = os.environ.get("CRONOS_UID") or os.environ.get("SUDO_UID", "")
    if os.geteuid() == 0 and uid.isdigit() and int(uid) > 0:
        with contextlib.suppress(KeyError):
            dono = pwd.getpwuid(int(uid))
            quem = {"user": dono.pw_uid, "group": dono.pw_gid, "extra_groups": os.getgrouplist(dono.pw_name, dono.pw_gid)}
    p = subprocess.Popen([str(AQUI / "carga-gpu"), str(segundos)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True, **quem)
    try:
        fim = time.monotonic() + segundos + 60
        ultimo = 0.0
        while p.poll() is None:
            time.sleep(0.25)
            if termometro:
                with contextlib.suppress(OSError, ValueError):
                    quente = max(quente, round(int(termometro.read_text()) / 1000))
            if quente >= LIMITE_CALOR:
                return "calor", quente, 0
            feito, total = parte
            sinal(pct=min(99, round(100 * (feito + min(1.0, (time.monotonic() - inicio) / max(1, segundos))) / total)), texto=texto + (f"  •  {quente} graus" if quente else ""))
            if time.monotonic() - ultimo > 3:
                ultimo = time.monotonic()
                if quedas() > antes:
                    return "travou", quente, 0
            if time.monotonic() > fim:
                return "travou", quente, 0
        saida = p.stdout.read().strip()
    finally:
        if p.poll() is None:
            with contextlib.suppress(OSError):
                os.killpg(p.pid, signal.SIGKILL)
            with contextlib.suppress(subprocess.TimeoutExpired):
                p.wait(timeout=5)
    if quedas() > antes:
        return "travou", quente, 0
    if p.returncode == 4:
        raise Parar("O teste da placa de vídeo não abriu: " + (saida.splitlines() or ["?"])[-1])
    v = re.search(r"^VAZAO (\d+)$", saida, re.M)
    return {0: "", 2: "conta", 3: "travou"}.get(p.returncode, "travou"), quente, int(v[1]) if v else 0


MOTIVOS = {"conta": "ERROU contas", "travou": "TRAVOU a placa"}


def experimentar(placa, estado, mascaras, segundos, termometro, texto, fase, par=None, parte=(0, 1)):
    dizer(f"  {texto} ... ", "")
    estado.por(fase=fase, testando=codigo(par) if par else "", mascaras=list(mascaras), boot=boot())
    placa.quedas = quedas()
    placa.aplicar(mascaras)
    motivo, graus, placa.vazao = carga(segundos, termometro, parte, texto[:1].upper() + texto[1:])
    if motivo == "calor":
        dizer(f"parei: {graus} graus.")
        raise Parar(f"A placa chegou a {graus} graus. Melhore a refrigeração ou use um perfil mais fraco da GPU antes de testar mais unidades. Isso não quer dizer que elas têm defeito.")
    dizer((MOTIVOS[motivo] if motivo else "passou") + (f", {graus} graus." if graus else "."))
    return motivo


def numero(x):
    return f"{x:.2f}".replace(".", ",")


def rendeu(ganho, n):
    """Em cálculo puro, a velocidade acompanha a quantidade de unidades. Bem menos que isso quer dizer que elas não estão trabalhando."""
    return not ganho or ganho >= 1 + 0.35 * (n / 24 - 1)


def aprovar(placa, estado, mascaras):
    n = contar(mascaras)
    ganho = round(placa.vazao / placa.base, 2) if placa.base and placa.vazao and n > 24 else 0
    estado.por(fase="aprovado", testando="", aprovadas=list(mascaras), boot=boot(), ganho=ganho)
    dizer()
    dizer(f"Aprovado: {n} CUs ligadas, até você reiniciar.")
    if ganho:
        dizer(f"Velocidade medida: {numero(ganho)} vez a das 24 de fábrica. O máximo possível com {n} é {numero(n / 24)}.")
        if not rendeu(ganho, n):
            dizer("As unidades aceitaram ligar, mas a placa não ficou mais rápida como deveria.")
    sinal(fim=f"{contar(mascaras)} CUs ligadas até você reiniciar.")
    if not PELO_SERVICO:
        dizer("Jogue algo pesado por alguns minutos. Se ficar bom, ligue \"Usar sempre que o PC ligar\" em Configurações > Desempenho.")
    return 0


def perguntar(mascaras, ganho=0):
    """Só pelo serviço: usar sempre, ou só até reiniciar?"""
    sinal(pergunta={"tipo": "cu", "cus": contar(mascaras), "ganho": ganho, "maximo": round(contar(mascaras) / 24, 2), "rendeu": rendeu(ganho, contar(mascaras)), "minutos": 60})
    pronto, _, _ = select.select([sys.stdin], [], [], 3600)
    return bool(pronto) and sys.stdin.readline().strip().upper() == "SIM"


def procurar(placa, estado, segundos, termometro, candidatos):
    base = placa.fabrica()
    dizer()
    dizer(f"Procurando os pares com defeito: {len(candidatos)} para testar, {CURTO} segundos cada.")
    dizer("Se o PC travar, desligue e ligue. O launcher marca o par que estava em teste e continua dali.")
    if experimentar(placa, estado, base, max(CURTO // 2, 1), termometro, "só as 24 de fábrica", "base"):
        raise Parar("Até as unidades de fábrica falharam: o problema não são as extras. Confira a tensão e a frequência da GPU, a temperatura e a fonte.")
    placa.base = placa.base or placa.vazao
    for n, p in enumerate(candidatos):
        ruim = experimentar(placa, estado, juntar(base, [p]), CURTO, termometro, nome(p), "par", p, (n, len(candidatos) + 1))
        estado.par(p, "ruim" if ruim else "bom")
        if ruim == "travou":
            placa.aplicar(base)
            time.sleep(0 if TESTE else 5)      # a placa acabou de reiniciar
    return concluir(placa, estado, segundos, termometro, base)


def concluir(placa, estado, segundos, termometro, base):
    alvo = [p for p in pares((0x1F,) * 4) if p not in pares(base)]
    bons = [p for p in alvo if estado.d["pares"].get(codigo(p)) == "bom"]
    ruins = [p for p in alvo if estado.d["pares"].get(codigo(p)) == "ruim"]
    dizer()
    dizer("Com defeito: " + (", ".join(nome(p) for p in ruins) if ruins else "nenhum par, sozinho."))
    if not bons:
        placa.aplicar(base)
        estado.por(fase="nada", testando="")
        encerrar("Nenhuma unidade extra passou no teste. A placa ficou com as 24 de fábrica.")
        return 1
    m = juntar(base, bons)
    if experimentar(placa, estado, m, segundos, termometro, f"todas as boas juntas, {contar(m)} CUs", "juntas"):
        placa.aplicar(base)
        estado.por(fase="nada", testando="")
        raise Parar("Cada par passa sozinho, mas juntos falham. Costuma ser falta de energia ou tensão baixa: use um perfil mais fraco da GPU, ou escolha menos unidades.")
    return aprovar(placa, estado, m)


def testar(placa, estado, segundos, alvo):
    antes = placa.ler()
    base = placa.fabrica()
    termometro = sensor()
    estado.por(antes=list(antes))
    dizer(f"Ligadas agora: {contar(antes)} CUs. Teste com {contar(alvo)}, por {segundos} segundos, em carga máxima.")
    dizer("A tela pode piscar. Se o PC travar, desligue e ligue: nada fica salvo.")
    dizer()
    parte = (0, 1)
    if contar(alvo) > contar(base):
        if experimentar(placa, estado, base, MEDIR, termometro, "só as 24 de fábrica, para comparar a velocidade", "base", None, (0, (MEDIR + segundos) / MEDIR)):
            raise Parar("Até as unidades de fábrica falharam: o problema não são as extras. Confira a tensão e a frequência da GPU, a temperatura e a fonte.")
        placa.base = placa.vazao
        parte = (MEDIR / segundos, (MEDIR + segundos) / segundos)
    if not experimentar(placa, estado, alvo, segundos, termometro, f"{contar(alvo)} CUs", "tudo", None, parte):
        for p in pares(alvo):
            if p not in pares(base):
                estado.d["pares"][codigo(p)] = "bom"
        return aprovar(placa, estado, alvo)
    return procurar(placa, estado, segundos, termometro, [p for p in pares(alvo) if p not in pares(base)])


def continuar(placa, estado, segundos):
    fase, par = estado.d.get("fase"), estado.d.get("testando")
    placa.ler()
    base = placa.fabrica()
    extras = [p for p in pares((0x1F,) * 4) if p not in pares(base)]
    if fase == "par" and par:
        for p in extras:
            if codigo(p) == par:
                dizer(f"O PC travou testando o {nome(p)}: ele fica marcado como ruim.")
                estado.par(p, "ruim")
    elif fase not in ("tudo", "par", "juntas", "base"):
        raise Parar("Não há teste interrompido.")
    if fase == "base":
        raise Parar("O PC travou só com as unidades de fábrica. O problema não são as extras: confira tensão, frequência, temperatura e fonte.")
    if fase == "juntas":
        estado.por(fase="nada", testando="")
        raise Parar("O PC travou com todas as unidades boas juntas. Costuma ser falta de energia ou tensão baixa: escolha menos unidades.")
    alvo = tuple(estado.d.get("mascaras", (0x1F,) * 4)) if fase == "tudo" else (0x1F,) * 4
    faltam = [p for p in extras if p in pares(alvo) and (fase == "tudo" or codigo(p) not in estado.d["pares"])]
    if faltam:
        return procurar(placa, estado, segundos, sensor(), faltam)
    return concluir(placa, estado, segundos, sensor(), base)


# ---- Ao ligar o PC ----
def salvas():
    m = re.findall(r"^BC250_WGP_MASKS=([^\r\n]+)$", CONFIG.read_text(errors="replace"), re.M) if CONFIG.exists() else []
    try:
        return tuple(int(x.strip().strip("\"'"), 0) for x in m[0].split(",")) if len(m) == 1 else None
    except ValueError:
        return None


def salvar(placa, estado, servico=False):
    a = tuple(estado.d.get("aprovadas") or ())
    if len(a) != 4 or not 24 <= contar(a) <= 40:
        raise Parar("Faça o teste antes: só o que passou nele pode ligar com o PC.")
    placa.aplicar(a)
    if not servico and INSTALADO.exists() and MASCARA_NO_KERNEL.exists():
        if CONFIG.exists() or (RAIZ / "etc/systemd/system" / SERVICO).exists():
            placa.chamar("--yes", "uninstall-service")
            placa.ler()
        # Quem escreve a opção de boot é o serviço de ajustes.
        sinal(salvo={"cus": contar(a), "mascaras": list(a)})
        encerrar(f"Pronto: {contar(a)} CUs, agora e sempre que o PC ligar. Depois de reiniciar, o driver conta todas, e programas como o LACT mostram {contar(a)}. Se um dia o PC não ligar direito, escolha o kernel reserva no menu de início: ele usa só as 24.")
        return 0
    placa.chamar("--yes", "write-service-table")
    if salvas() != a:
        raise Parar("A ferramenta não gravou a tabela como o esperado. Nada vai mudar ao ligar o PC.")
    placa.chamar("--yes", "install-service")
    placa.ler()
    sinal(salvo={"cus": contar(a)})
    encerrar(f"Pronto: {contar(a)} CUs, agora e sempre que o PC ligar.")
    return 0


def reaplicar(placa, estado):
    a = salvas()
    if not a or len(a) != 4 or not 24 <= contar(a) <= 40 or any(not 0 <= m <= 0x1F for m in a):
        raise Parar("Não há unidades salvas para ligar. Faça o teste de novo.")
    placa.aplicar(a)
    # O serviço que liga com o PC pode ter sumido em uma atualização do sistema.
    placa.chamar("--yes", "install-service")
    sinal(salvo={"cus": contar(a)})
    encerrar(f"Pronto: {contar(a)} CUs ligadas, agora e sempre que o PC ligar.")
    return 0


def fabrica(placa, estado):
    placa.ler()
    if CONFIG.exists() or (RAIZ / "etc/systemd/system" / SERVICO).exists():
        placa.chamar("--yes", "uninstall-service")
    placa.aplicar(placa.fabrica())
    estado.por(fase="fabrica", testando="", aprovadas=[], ganho=0)
    encerrar(f"Pronto: a GPU voltou às {contar(placa.mascaras)} CUs de fábrica, agora e ao ligar o PC.")
    return 0


def eh_bc250():
    for d in glob.glob(str(RAIZ / "sys/bus/pci/devices/*")):
        with contextlib.suppress(OSError):
            if (pathlib.Path(d, "vendor").read_text().strip(), pathlib.Path(d, "device").read_text().strip()) == ("0x1002", "0x13fe"):
                return True
    return False


def main(a):
    if os.geteuid() != 0 and not TESTE:
        raise Parar("Precisa de administrador (sudo).")
    if not eh_bc250():
        raise Parar("Este computador não é uma BC-250. Nada foi mudado.")
    if len(a) < 2:
        print(__doc__)
        return 2
    estado = Estado(a[1])
    if a[0] == "desbloquear":
        if len(a) not in (4, 5) or not a[3].isdigit() or not 24 <= int(a[3]) <= 40 or int(a[3]) % 2:
            raise Parar("Quantidade de unidades inválida.")
        a = ["testar", a[1], a[2], *map(str, escolher(int(a[3]), {} if a[4:] == ["tudo"] else estado.d["pares"]))]
    r = executar(a, estado)
    # A pergunta espera sem segurar a placa: o Control Center e os jogos seguem livres.
    if r == 0 and PELO_SERVICO and a[0] in ("testar", "continuar") and perguntar(estado.d["aprovadas"], estado.d.get("ganho", 0)):
        return executar(["salvar", a[1]], estado)
    return r


def executar(a, estado):
    with exclusivo():
        placa = Placa(preparar=a[0] != "ler")
        g = estado.d.get("fabrica")
        placa.guardada = tuple(g) if isinstance(g, list) and len(g) == 4 and contar(g) == 24 else None
        if a[0] in ("testar", "continuar"):
            segundos = int(a[2])
            if not 1 <= segundos <= 3600:
                raise Parar("Duração inválida.")
            alvo = tuple(int(x, 0) for x in a[3:7]) if a[0] == "testar" else None
            if alvo is not None and (len(alvo) != 4 or any(not 0 <= m <= 0x1F for m in alvo) or not 24 <= contar(alvo) <= 40):
                raise Parar("Quantidade de unidades inválida.")
            antes = placa.ler()
            if contar(placa.driver) == 24:
                estado.d["fabrica"] = list(placa.driver)
            certo = False
            try:
                r = testar(placa, estado, segundos, alvo) if alvo else continuar(placa, estado, segundos)
                certo = r == 0
                return r
            finally:
                if not certo:
                    # Fechou o Terminal, esquentou, deu erro: volta ao que estava antes, se era confiável.
                    ruins = [p for p in pares(antes) if estado.d["pares"].get(codigo(p)) == "ruim"]
                    confiavel = contar(antes) == 24 or list(antes) == estado.d.get("aprovadas") or (antes == salvas() and not ruins)
                    seguro = antes if confiavel else placa.fabrica()
                    with contextlib.suppress(Parar):
                        placa.aplicar(seguro)
                    if estado.d.get("fase") in ("tudo", "base", "juntas", "par"):
                        # A placa reiniciou e levou a tela (e este Terminal) junto: foi o que estava em teste. Dá para continuar depois.
                        caiu, testando = quedas() > placa.quedas, estado.d.get("testando")
                        if caiu and testando:
                            estado.d["pares"][testando] = "ruim"
                        estado.por(fase=estado.d["fase"] if caiu else "parado", testando="", boot="" if caiu else boot())
        if a[0] == "ler":
            encerrar(f"{contar(placa.ler())} CUs ligadas.")
            return 0
        if a[0] == "salvar":
            return salvar(placa, estado, a[2:] == ["servico"])
        if a[0] == "aplicar":
            m = tuple(int(x, 0) for x in a[2:6])
            if len(m) != 4 or any(not 0 <= x <= 0x1F for x in m) or not 24 <= contar(m) <= 40:
                raise Parar("Quantidade de unidades inválida.")
            placa.aplicar(m)
            encerrar(f"Pronto: {contar(m)} CUs ligadas, agora e sempre que o PC ligar.")
            return 0
        if a[0] == "reaplicar":
            return reaplicar(placa, estado)
        if a[0] == "fabrica":
            return fabrica(placa, estado)
    print(__doc__)
    return 2


SINAIS = (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)


def _sinal(*_):
    # Um sinal basta. O segundo não pode interromper a volta ao que estava antes.
    for s in SINAIS:
        signal.signal(s, signal.SIG_IGN)
    raise KeyboardInterrupt


if __name__ == "__main__":
    for s in SINAIS:
        signal.signal(s, _sinal)
    try:
        sys.exit(main(sys.argv[1:]))
    except Parar as e:
        dizer()
        encerrar(str(e))
        sys.exit(1)
    except KeyboardInterrupt:
        dizer()
        encerrar("Cancelado. As unidades voltaram ao que eram antes.")
        sys.exit(130)
    except Exception as e:
        dizer()
        encerrar(f"Erro inesperado: {type(e).__name__}: {e}")
        sys.exit(1)
