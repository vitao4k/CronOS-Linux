#!/usr/bin/python3
"""Instalar, atualizar e voltar atrás: o que só existe no CronOS, e não no launcher instalado em outra distro.

Usado pelo ajudante.py, que já conferiu quem pede e cada valor. Fala com ele por linhas:
    texto comum            vai para o diário
    \\x1e{"pct", "texto"}   andamento      \\x1e{"fim": "..."}   o que dizer no final

  sistema.py discos                 os discos deste PC, em JSON
  sistema.py instalar               instala. Os dados vêm pela entrada, em JSON (a senha nunca é um argumento)
  sistema.py procurar | atualizar | voltar | protecoes sim|nao

Disposição do disco: uma partição EFI (montada em /boot, com os kernels) e um btrfs com
    @ (sistema)   @home (os seus arquivos)   @registros (/var/log)   @pacotes (cache do pacman)   @anterior (antes da última atualização)
"""
import contextlib
import glob
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time
import urllib.request

AQUI = pathlib.Path(__file__).resolve().parent
RAIZ = pathlib.Path(os.environ.get("CRONOS_AJUDANTE_RAIZ", "/"))       # só nos testes
ALVO = pathlib.Path("/run/cronos/alvo")
TOPO = pathlib.Path("/run/cronos/topo")
VIVO = RAIZ / "run/archiso"
INSTALADO = RAIZ / "etc/cronos/instalado"
ORIGEM_BC250 = "https://github.com/MastaG/linux-cachyos-bc250/releases/download/repo"
# O mesmo que está nas entradas de boot da ISO (perfil/efiboot/loader/entries).
# "iommu=off" não serve: ele também desliga o swiotlb, e as portas USB 2.0 da placa (EHCI e OHCI) param de responder.
COMUNS = "amd_iommu=off usbcore.quirks=045e:028e:g"
KERNELS = {
    "linux-cachyos-bc250": ("cronos", "CronOS", f"{COMUNS} ttm.pages_limit=3538944 ttm.page_pool_size=3538944 amdgpu.bc250_dynamic_uma=1 quiet loglevel=3"),
    "linux-cachyos-lts": ("cronos-reserva", "CronOS com o kernel reserva", f"{COMUNS} loglevel=4"),
}
MENOR_DISCO = 40 * 10**9
IDIOMAS = {"pt_BR": "pt_BR.UTF-8", "en_US": "en_US.UTF-8", "es_ES": "es_ES.UTF-8"}
# nome: (console, xkb, variante)
TECLADOS = {"br": ("br-abnt2", "br", ""), "us": ("us", "us", ""), "us-intl": ("us-acentos", "us", "intl"), "es": ("es", "es", ""), "latam": ("la-latin1", "latam", ""), "pt": ("pt-latin1", "pt", "")}
RESERVADOS = {"root", "jogador", "greeter", "nobody", "daemon", "bin", "mail", "ftp", "http", "dbus", "polkitd", "avahi", "alpm", "git", "uuidd", "rtkit", "sddm", "wheel", "users", "audio", "video", "input", "games", "adm", "log", "sys"}


class Parar(Exception):
    """O texto vai para a tela."""


def dizer(pct, texto):
    print("\x1e" + json.dumps({"pct": round(pct), "texto": texto}, ensure_ascii=False), flush=True)


def anotar(*t):
    print(*t, flush=True)


def rodar(*c, entrada=None, certo=True, calado=False):
    """Um comando. certo = se falhar, para tudo com a última linha do que ele disse."""
    r = subprocess.run([str(x) for x in c], input=entrada, capture_output=True, text=True, env=os.environ | {"LC_ALL": "C.UTF-8"})
    saida = (r.stdout + r.stderr).strip()
    if saida and not calado:
        anotar("\n".join("  " + l for l in saida.splitlines()[-15:]))
    if certo and r.returncode:
        raise Parar(f"{pathlib.Path(str(c[0])).name} falhou: {(saida.splitlines() or ['sem explicação'])[-1][:200]}")
    return r


def ler(p, padrao=""):
    try:
        return pathlib.Path(p).read_text()
    except OSError:
        return padrao


def cmdline():
    return ler(RAIZ / "proc/cmdline").split()


# ---- Discos ----
def lsblk():
    r = subprocess.run(["lsblk", "-J", "-b", "-o", "NAME,PATH,TYPE,SIZE,MODEL,TRAN,RM,RO,FSTYPE,LABEL,PARTUUID,PARTLABEL,MOUNTPOINTS,PKNAME"], capture_output=True, text=True, check=True)
    return json.loads(r.stdout)["blockdevices"]


def todos(d):
    return [d] + [x for f in d.get("children", []) for x in todos(f)]


def disco_de(caminho):
    """O disco em que está uma pasta montada. "" se não der para saber."""
    r = subprocess.run(["findmnt", "-no", "SOURCE", "-T", str(caminho)], capture_output=True, text=True)
    fonte = r.stdout.strip().split("[")[0]
    for _ in range(4):
        if not fonte.startswith("/dev/"):
            return ""
        if fonte.startswith("/dev/loop"):           # a ISO, dentro de um arquivo de outro disco
            atras = ler(f"/sys/block/{fonte[5:]}/loop/backing_file").strip()
            return disco_de(atras) if atras and os.path.exists(atras) else ""
        p = subprocess.run(["lsblk", "-ndo", "PKNAME", fonte], capture_output=True, text=True).stdout.strip().splitlines()
        if not p or not p[0]:
            return fonte
        fonte = "/dev/" + p[0]
    return fonte


def discos(lista=None, usados=None):
    """Os discos, com o motivo de cada um que não pode ser apagado. O da ISO nunca pode."""
    if usados is None:
        usados = {disco_de(p) for p in (VIVO / "img_dev", VIVO / "bootmnt") if os.path.ismount(p)} | ({disco_de("/")} if not VIVO.is_dir() else set())
    r = []
    for d in lsblk() if lista is None else lista:
        if d["type"] != "disk" or re.match(r"/dev/(zram|loop|ram|fd|sr|nbd|md)", d["path"]) or not d.get("size"):
            continue
        partes = todos(d)[1:]
        nomes = [x for x in [(p.get("label") or p.get("partlabel") or "").strip() for p in partes] if x]
        impede = ("É o disco de onde o CronOS está rodando: fica protegido." if d["path"] in usados
                  else "Disco externo: fica protegido." if d.get("tran") == "usb" or d.get("rm")
                  else "Só permite leitura." if d.get("ro")
                  else "Pequeno demais: são necessários 40 GB." if int(d["size"]) < MENOR_DISCO else "")
        r.append({"disco": d["path"], "modelo": (d.get("model") or "Disco").strip(), "bytes": int(d["size"]), "nomes": nomes[:6], "vazio": not partes and not d.get("fstype"), "impede": impede,
                  "marca": marca(d)})
    return r


def marca(d):
    """Muda se o disco for trocado por outro entre a escolha e a instalação."""
    return hashlib.sha256(f"{d['path']}|{d['size']}|{d.get('model')}|{'|'.join(str(p.get('partuuid')) for p in todos(d)[1:])}".encode()).hexdigest()[:16]


def parte(disco, n):
    return f"{disco}p{n}" if disco[-1].isdigit() else f"{disco}{n}"


def uuid(dev):
    u = subprocess.run(["blkid", "-c", "/dev/null", "-s", "UUID", "-o", "value", dev], capture_output=True, text=True).stdout.strip()
    if not u:
        raise Parar(f"não consegui identificar {dev}.")
    return u


# ---- A cópia feita no outro sistema ----
def pasta_da_iso():
    """A pasta em que a ISO está, quando ela foi aberta de dentro de um disco."""
    loop = next((x[9:] for x in cmdline() if x.startswith("img_loop=")), "")
    return VIVO / "img_dev" / os.path.dirname(loop.lstrip("/")) if loop else None


def copia():
    p = pasta_da_iso()
    try:
        d = json.loads((p / "copia/copia.json").read_text())
        assert re.fullmatch(r"[a-z_][a-z0-9_-]{0,30}", d["usuario"]) and all(re.fullmatch(r"[a-z-]{1,40}\.tar\.zst", i["arquivo"]) for i in d["itens"])
        if any((p / "copia" / i["arquivo"]).stat().st_size != i["bytes"] for i in d["itens"]):
            return {"quebrada": True}
        return d | {"pasta": str(p / "copia")}
    except (OSError, ValueError, KeyError, AssertionError, TypeError):
        return {}


def do_ssd():
    """O disco em que a ISO está: quem o usava e em que endereço. Vale também sem cópia dos dados."""
    p, r = pasta_da_iso(), {}
    if not p:
        return r
    for arq in ("ssd.json", "copia/copia.json"):
        try:
            d = json.loads((p / arq).read_text())
            s = d["ssd"]
            if re.fullmatch(r"[0-9A-Fa-f-]{4,40}", s["uuid"]) and re.fullmatch(r"/run/media/[\w./ -]+", s["pasta"]) and ".." not in s["pasta"] and s["fs"] in ("exfat", "ntfs", "ntfs3", "ext4", "btrfs", "xfs"):
                return {"ssd": {k: s[k] for k in ("uuid", "fs", "pasta")}} | ({"usuario": d["usuario"]} if re.fullmatch(r"[a-z_][a-z0-9_-]{0,30}", str(d.get("usuario"))) else {})
        except (OSError, ValueError, KeyError, TypeError):
            pass
    return r


def situacao():
    c = copia()
    efi = (RAIZ / "sys/firmware/efi").is_dir()
    return {"discos": discos(), "efi": efi, "doDisco": pasta_da_iso() is not None, "usuario": do_ssd().get("usuario", ""), "copia": {k: c[k] for k in ("usuario", "quando", "total", "quebrada", "ssd") if k in c}}


# ---- Instalação ----
class Instalar:
    def __init__(self, d):
        self.d = d
        self.montados = []

    def montar(self, *a, onde):
        os.makedirs(onde, exist_ok=True)
        rodar("mount", *a, onde)
        self.montados.append(str(onde))

    def soltar(self):
        subprocess.run(["sync"])
        for m in reversed(self.montados):
            if subprocess.run(["umount", m], capture_output=True).returncode:
                subprocess.run(["umount", "-l", m], capture_output=True)
        self.montados = []

    def dentro(self, *c, **k):
        return rodar("chroot", ALVO, "/usr/bin/env", "-i", "PATH=/usr/bin:/usr/sbin", "LC_ALL=C.UTF-8", "HOME=/root", *c, **k)

    def escrever(self, p, texto, modo=0o644):
        p = ALVO / p
        p.parent.mkdir(parents=True, exist_ok=True)
        if p.is_symlink():
            p.unlink()
        p.write_text(texto)
        p.chmod(modo)

    def conferir(self):
        """Tudo o que pode dar errado e dá para saber ANTES de apagar o disco."""
        dizer(1, "Conferindo antes de começar")
        if not VIVO.is_dir():
            raise Parar("isto só funciona com o CronOS aberto pela ISO.")
        if not (RAIZ / "sys/firmware/efi").is_dir():
            raise Parar("o PC ligou no modo antigo (BIOS). Ative o UEFI na BIOS e abra o CronOS de novo.")
        for x in ("sfdisk", "wipefs", "mkfs.fat", "mkfs.btrfs", "btrfs", "bootctl", "blkid", "tar", "zstd"):
            if not shutil.which(x):
                raise Parar(f"falta o programa {x} nesta ISO.")
        achado = next((x for x in discos() if x["disco"] == self.d["disco"]), None)
        if not achado or achado["marca"] != self.d["marca"]:
            raise Parar("o disco mudou desde a escolha. Volte e escolha de novo. Nada foi apagado.")
        if achado["impede"]:
            raise Parar(f"este disco não pode ser usado. {achado['impede']} Nada foi apagado.")
        self.arquivos = VIVO / "bootmnt/cronos/x86_64"
        if not (VIVO / "airootfs/usr").is_dir() or not self.arquivos.is_dir():
            raise Parar("não achei os arquivos da ISO. Abra o CronOS de novo, sem copiar para a memória.")
        dizer(2, "Conferindo se a ISO está inteira")
        soma = self.arquivos / "airootfs.sha512"
        if soma.exists() and subprocess.run(["sha512sum", "--quiet", "-c", soma.name], cwd=self.arquivos, capture_output=True).returncode:
            raise Parar("a ISO está com defeito. Monte de novo no outro sistema. Nada foi apagado.")
        self.copia = {}
        if self.d["restaurar"]:
            self.copia = copia()
            if not self.copia.get("itens"):
                raise Parar("a cópia dos seus dados não está inteira. Nada foi apagado.")
            tudo = sum(i["bytes"] for i in self.copia["itens"]) or 1
            feito = 0
            for i in self.copia["itens"]:
                h = hashlib.sha256()
                with open(f"{self.copia['pasta']}/{i['arquivo']}", "rb") as f:
                    while b := f.read(4 << 20):
                        h.update(b)
                        feito += len(b)
                        self.passo(3 + 7 * feito / tudo, "Conferindo a cópia dos seus dados")
                if h.hexdigest() != i["sha256"]:
                    raise Parar(f"a cópia dos seus dados está com defeito ({i['nome']}). Faça outra no outro sistema. Nada foi apagado.")

    _ultimo = 0

    def passo(self, pct, texto):
        if time.monotonic() - self._ultimo > 0.7:
            self._ultimo = time.monotonic()
            dizer(pct, texto)

    def disco(self):
        d = self.d["disco"]
        dizer(11, "Preparando o disco")
        arvore = next(x for x in lsblk() if x["path"] == d)
        antigos = {str(p.get("partuuid")).lower() for p in todos(arvore)[1:] if p.get("partuuid")}
        for p in reversed(todos(arvore)):
            for m in p.get("mountpoints") or []:
                if m == "[SWAP]":
                    rodar("swapoff", p["path"], certo=False)
                elif m:
                    rodar("umount", "-R", m, certo=False)
        ainda = [m for p in todos(next(x for x in lsblk() if x["path"] == d)) for m in p.get("mountpoints") or [] if m]
        if ainda:
            raise Parar(f"há algo usando o disco ({ainda[0]}). Reinicie e tente de novo. Nada foi apagado.")
        anotar(f"apagando {d}")
        for p in reversed(todos(arvore)):
            rodar("wipefs", "-a", "-f", p["path"], certo=p["path"] == d)
        rodar("sfdisk", "--wipe", "always", "--wipe-partitions", "always", d, entrada='label: gpt\nsize=2GiB, type=uefi, name="CronOS EFI"\ntype=linux, name="CronOS"\n')
        rodar("udevadm", "settle", certo=False)
        self.p1, self.p2 = parte(d, 1), parte(d, 2)
        for _ in range(20):
            if os.path.exists(self.p2):
                break
            time.sleep(0.5)
        rodar("mkfs.fat", "-F", "32", "-n", "CRONOSEFI", self.p1)
        rodar("mkfs.btrfs", "-f", "-L", "CronOS", self.p2)
        rodar("udevadm", "settle", certo=False)
        self.u1, self.u2 = uuid(self.p1), uuid(self.p2)
        self.montar("-o", "noatime,compress=zstd:1", self.p2, onde=ALVO)
        for s in ("@", "@home", "@registros", "@pacotes"):
            rodar("btrfs", "subvolume", "create", ALVO / s)
        self.soltar()
        op = "noatime,compress=zstd:1,subvol="
        self.montar("-o", op + "@", self.p2, onde=ALVO)
        for s, p in (("@home", "home"), ("@registros", "var/log"), ("@pacotes", "var/cache/pacman/pkg")):
            self.montar("-o", op + s, self.p2, onde=ALVO / p)
        self.montar("-o", "umask=0077", self.p1, onde=ALVO / "boot")
        # Primeiro a saída de emergência: se faltar luz daqui para a frente, o PC ainda abre a ISO do outro disco.
        dizer(13, "Gravando a recuperação")
        rodar("bootctl", f"--esp-path={ALVO}/boot", "--no-variables", "install")
        k = next((x for x in cmdline() if x.startswith("BOOT_IMAGE=")), "")
        nome = "linux-cachyos-lts" if "lts" in k or os.uname().release.endswith("-lts") else "linux-cachyos-bc250"
        origem = VIVO / "bootmnt/cronos/boot/x86_64"
        (ALVO / "boot/recuperacao").mkdir()
        shutil.copyfile(origem / f"vmlinuz-{nome}", ALVO / "boot/recuperacao/vmlinuz")
        shutil.copyfile(origem / f"initramfs-{nome}.img", ALVO / "boot/recuperacao/initramfs.img")
        ops = " ".join(x for x in cmdline() if not x.startswith(("BOOT_IMAGE=", "initrd=", "systemd.machine_id=")))
        self.escrever("boot/loader/entries/recuperacao.conf", f"title    Recuperação (precisa do {'SSD' if pasta_da_iso() else 'pendrive'} com a ISO)\nsort-key 09-recuperacao\nlinux    /recuperacao/vmlinuz\ninitrd   /recuperacao/initramfs.img\noptions  {ops}\n")
        self.escrever("boot/loader/loader.conf", "timeout 3\ndefault recuperacao.conf\neditor no\n")
        subprocess.run(["sync"])
        self.entrada_efi(antigos)

    def entrada_efi(self, antigos):
        """As opções da BIOS: tira as que apontavam para o que foi apagado e põe o CronOS em primeiro."""
        if not shutil.which("efibootmgr"):
            return
        t = subprocess.run(["efibootmgr", "-v"], capture_output=True, text=True).stdout
        for l in t.splitlines():
            m = re.match(r"Boot([0-9A-Fa-f]{4})\*?\s+(.*)", l)
            if m and (any(a in l.lower() for a in antigos) or m[2].split("\t")[0].strip() in ("CronOS", "CronOS (teste)")):
                rodar("efibootmgr", "-q", "-b", m[1], "-B", certo=False)
        rodar("efibootmgr", "-q", "-c", "-d", self.d["disco"], "-p", "1", "-L", "CronOS", "-l", r"\EFI\systemd\systemd-bootx64.efi", certo=False)

    def copiar(self):
        dizer(15, "Calculando o tamanho do sistema")
        origem = VIVO / "airootfs"
        total = int(subprocess.run(["du", "-sb", str(origem)], capture_output=True, text=True).stdout.split()[0] or 1)
        op = ["--xattrs", "--xattrs-include=*", "--acls", "--numeric-owner"]
        a = subprocess.Popen(["tar", "-cf", "-", *op, "-C", str(origem), "."], stdout=subprocess.PIPE)
        b = subprocess.Popen(["tar", "-xpf", "-", *op, "-C", str(ALVO)], stdin=subprocess.PIPE)
        feito = 0
        try:
            while d := a.stdout.read(1 << 20):
                b.stdin.write(d)
                feito += len(d)
                self.passo(16 + 56 * min(1, feito / total), "Copiando o CronOS para o disco")
            b.stdin.close()
        except BrokenPipeError:
            pass
        if b.wait() or a.wait():
            raise Parar("a cópia do sistema parou no meio. O disco pode estar com defeito.")

    def configurar(self):
        d = self.d
        dizer(73, "Preparando o sistema")
        for f, p in (("proc", "proc"), ("sysfs", "sys"), ("devtmpfs", "dev"), ("tmpfs", "run"), ("tmpfs", "tmp")):
            self.montar("-t", f, f, onde=ALVO / p)
        self.montar("-t", "devpts", "devpts", onde=ALVO / "dev/pts")
        if os.path.isdir("/sys/firmware/efi/efivars"):
            self.montar("-t", "efivarfs", "efivarfs", onde=ALVO / "sys/firmware/efi/efivars")
        # O que só serve para a ISO
        for x in ("etc/mkinitcpio.conf.d/archiso.conf", "etc/systemd/journald.conf.d/cronos-ao-vivo.conf", "etc/sudoers.d/cronos-ao-vivo"):
            (ALVO / x).unlink(missing_ok=True)
        # O disco. A raiz vai sem "subvol": quem diz qual é a do dia é a opção de boot, e assim voltar atrás funciona.
        linhas = [f"UUID={self.u2} / btrfs noatime,compress=zstd:1 0 0", f"UUID={self.u1} /boot vfat umask=0077 0 2"]
        linhas += [f"UUID={self.u2} {p} btrfs noatime,compress=zstd:1,subvol={s} 0 0" for s, p in (("@home", "/home"), ("@registros", "/var/log"), ("@pacotes", "/var/cache/pacman/pkg"))]
        ssd = do_ssd().get("ssd")
        if ssd:
            # O disco dos jogos, no mesmo endereço de antes: a Steam e o launcher continuam achando tudo.
            op = "nofail,x-systemd.device-timeout=8s,x-systemd.automount,noatime" + (",uid=1000,gid=1000,umask=022" if ssd["fs"] in ("exfat", "ntfs", "ntfs3") else "")
            linhas.append(f"UUID={ssd['uuid']} {ssd['pasta'].replace(' ', chr(92) + '040')} {'ntfs3' if ssd['fs'] == 'ntfs' else ssd['fs']} {op} 0 0")
        self.escrever("etc/fstab", "\n".join(linhas) + "\n")
        # Idioma, teclado e hora
        lang, (console, xkb, var) = IDIOMAS[d["idioma"]], TECLADOS[d["teclado"]]
        geradas = {"pt_BR.UTF-8", "en_US.UTF-8", lang}
        self.escrever("etc/locale.gen", "".join(f"{x} UTF-8\n" for x in sorted(geradas)))
        self.dentro("locale-gen", certo=False)
        self.escrever("etc/locale.conf", f"LANG={lang}\n")
        self.escrever("etc/vconsole.conf", f"KEYMAP={console}\nXKBLAYOUT={xkb}\n" + (f"XKBVARIANT={var}\n" if var else ""))
        self.escrever("etc/skel/.config/kxkbrc", f"[Layout]\nLayoutList={xkb}\nVariantList={var}\nUse=true\n")
        (ALVO / "etc/localtime").unlink(missing_ok=True)
        (ALVO / "etc/localtime").symlink_to(f"/usr/share/zoneinfo/{d['fuso']}")
        self.escrever("etc/hostname", "cronos\n")
        self.escrever("etc/hosts", "127.0.0.1 localhost\n::1 localhost\n127.0.1.1 cronos\n")
        # A pessoa
        dizer(75, "Criando o seu usuário")
        self.dentro("userdel", "-f", "-r", "jogador", certo=False, calado=True)
        shutil.rmtree(ALVO / "home/jogador", ignore_errors=True)
        existem = {l.split(":")[0] for l in ler(ALVO / "etc/group").splitlines()}
        grupos = ",".join(g for g in ("wheel", "input", "video", "render", "audio", "storage", "gamemode", "realtime") if g in existem)
        self.dentro("useradd", "-m", "-u", "1000", "-s", "/bin/bash", "-c", d["nome"] or d["usuario"], "-G", grupos, d["usuario"])
        self.dentro("chpasswd", entrada=f"{d['usuario']}:{d['senha']}\n", calado=True)
        self.escrever("etc/sudoers.d/cronos", "%wheel ALL=(ALL:ALL) ALL\n", 0o440)
        self.escrever("etc/greetd/config.toml", "# Liga direto no CronOS. A tela de login em texto só aparece se tudo o mais falhar.\n[terminal]\nvt = 1\n\n[initial_session]\n"
                      f'command = "cronos-sessoes"\nuser = "{d["usuario"]}"\n\n[default_session]\ncommand = "agreety --cmd cronos-sessoes"\nuser = "greeter"\n')
        self.escrever("etc/cronos/permitidos", "1000\n")
        versao = next((l.split("=")[1].strip('"') for l in ler(ALVO / "etc/os-release").splitlines() if l.startswith("VERSION_ID=")), "")
        self.escrever("etc/cronos/instalado", json.dumps({"versao": versao, "quando": int(time.time())}) + "\n")
        self.dentro("systemd-machine-id-setup", certo=False)
        self.dentro("systemctl", "enable", "fstrim.timer", "systemd-boot-update.service", certo=False, calado=True)
        dizer(77, "Preparando as atualizações")
        # A ISO não traz as chaves que conferem os pacotes: cada PC cria as suas.
        if (ALVO / "usr/bin/pacman-key").exists():
            self.dentro("pacman-key", "--init", certo=False, calado=True)
            self.dentro("pacman-key", "--populate", certo=False, calado=True)
            self.dentro("gpgconf", "--homedir", "/etc/pacman.d/gnupg", "--kill", "all", certo=False, calado=True)

    def ligar(self):
        """Kernels, imagens de boot e o menu."""
        achados = instalados(ALVO)
        if not achados:
            raise Parar("não achei o kernel dentro do sistema copiado.")
        self.escrever("etc/mkinitcpio.conf.d/cronos.conf", "# Criado pelo instalador do CronOS\nMODULES=(btrfs)\nHOOKS=(base udev autodetect microcode modconf kms keyboard keymap consolefont block filesystems fsck)\nCOMPRESSION=\"zstd\"\n")
        for n, (nome, pasta) in enumerate(achados.items()):
            dizer(80 + 6 * n, f"Criando a imagem de boot {n + 1} de {len(achados)}")
            shutil.copyfile(pasta / "vmlinuz", ALVO / f"boot/vmlinuz-{nome}")
            # O kernel reserva leva os módulos de qualquer placa: é o que salva se a peça for trocada.
            extra = "default_options=\"-S autodetect\"\n" if nome.endswith("-lts") else ""
            self.escrever(f"etc/mkinitcpio.d/{nome}.preset", f"ALL_kver=\"/boot/vmlinuz-{nome}\"\nPRESETS=('default')\ndefault_image=\"/boot/initramfs-{nome}.img\"\n{extra}")
            r = self.dentro("mkinitcpio", "-p", nome, certo=False)
            img = ALVO / f"boot/initramfs-{nome}.img"
            if not img.exists() or img.stat().st_size < 4 << 20:
                raise Parar(f"a imagem de boot de {nome} não foi criada: {((r.stdout + r.stderr).strip().splitlines() or [''])[-1][:160]}")
        menu(ALVO, self.u2)
        base = "cronos.conf" if "linux-cachyos-bc250" in achados else f"{KERNELS[next(iter(achados))][0]}.conf"
        self.escrever("boot/loader/loader.conf", f"timeout 3\ndefault {base}\neditor no\n")

    def restaurar(self):
        """Os dados da pessoa, extraídos como ela, e não como administrador."""
        if not self.copia:
            return
        casa, tudo, feito = ALVO / "home" / self.d["usuario"], sum(i["bytes"] for i in self.copia["itens"]) or 1, 0
        self.falhas = []
        for i in self.copia["itens"]:
            if not i.get("volta"):
                continue
            p = subprocess.Popen(["setpriv", "--reuid", "1000", "--regid", "1000", "--clear-groups", "tar", "--zstd", "-xf", "-", "-C", str(casa), "--no-same-owner", "--warning=no-timestamp"], stdin=subprocess.PIPE)
            with open(f"{self.copia['pasta']}/{i['arquivo']}", "rb") as f:
                with contextlib.suppress(BrokenPipeError):
                    while b := f.read(1 << 20):
                        p.stdin.write(b)
                        feito += len(b)
                        self.passo(92 + 6 * feito / tudo, "Trazendo os seus dados de volta")
                    p.stdin.close()
            if p.wait():
                self.falhas.append(i["nome"])
        # Os endereços antigos continuam valendo (no Bazzite, a sua pasta fica em /var/home).
        if not (ALVO / "var/home").exists():
            (ALVO / "var/home").symlink_to("../home")
        antigo = self.copia["usuario"]
        if antigo != self.d["usuario"] and not (ALVO / "home" / antigo).exists():
            (ALVO / "home" / antigo).symlink_to(self.d["usuario"])

    def rodar(self):
        try:
            self.conferir()
            self.disco()
            self.copiar()
            self.configurar()
            self.ligar()
            self.restaurar()
            dizer(99, "Terminando de gravar")
        finally:
            self.soltar()
        fora = getattr(self, "falhas", [])
        return "CronOS instalado." + (f" Uma parte da sua cópia não voltou ({', '.join(fora)}), e continua guardada no outro disco." if fora else "")


def instalados(raiz):
    """Os kernels que estão no sistema: {nome: pasta dos módulos}, na ordem do menu."""
    r = {}
    for p in sorted(glob.glob(f"{raiz}/usr/lib/modules/*/pkgbase")):
        n = ler(p).strip()
        if n in KERNELS and os.path.exists(os.path.dirname(p) + "/vmlinuz"):
            r[n] = pathlib.Path(p).parent
    return {k: r[k] for k in KERNELS if k in r}


def opcoes(nome, u, subvol="@"):
    d = json.loads(ler(RAIZ / "etc/cronos/desempenho.json", "{}") or "{}")
    # As unidades da GPU aprovadas no teste. Só na opção principal: o kernel reserva e a versão anterior ligam com as de fábrica.
    m = d.get("cusKernel") if nome == "linux-cachyos-bc250" and subvol == "@" else None
    cus = isinstance(m, list) and len(m) == 4 and all(type(x) is int and 0 <= x <= 0x1F for x in m) and sum(bin(x).count("1") for x in m) >= 12
    return (f"root=UUID={u} rootflags=subvol={subvol} rw {KERNELS[nome][2]}" + (" mitigations=off" if d.get("protecoes") is False else "")
            + (" amdgpu.bc250_cc_wgp_mask=" + ",".join(f"0x{x:02x}" for x in m) if cus else ""))


def menu(raiz, u):
    """As opções do menu que aparece ao ligar."""
    pasta = pathlib.Path(raiz) / "boot/loader/entries"
    pasta.mkdir(parents=True, exist_ok=True)
    for n, nome in enumerate(instalados(raiz)):
        arq, titulo, _ = KERNELS[nome]
        # A partição de boot não tem diário: grava ao lado, espera chegar ao disco e só então troca.
        novo = pasta / f"{arq}.novo"
        novo.write_text(f"title    {titulo}\nsort-key 0{n + 1}-{arq}\nlinux    /vmlinuz-{nome}\ninitrd   /initramfs-{nome}.img\noptions  {opcoes(nome, u)}\n")
        with open(novo, "rb") as f:
            os.fsync(f.fileno())
        os.replace(novo, pasta / f"{arq}.conf")
    subprocess.run(["sync"])


# ---- Depois de instalado ----
def raiz_atual():
    """O btrfs do sistema e a parte dele que está em uso: (uuid, "@")."""
    f = subprocess.run(["findmnt", "-no", "UUID,FSROOT", "/"], capture_output=True, text=True).stdout.split()
    if len(f) != 2 or not INSTALADO.exists():
        raise Parar("isto só funciona no CronOS instalado.")
    return f[0], f[1].strip("/")


@contextlib.contextmanager
def topo(u):
    TOPO.mkdir(parents=True, exist_ok=True)
    rodar("mount", "-o", "subvolid=5", f"UUID={u}", TOPO)
    try:
        yield TOPO
    finally:
        rodar("umount", TOPO, certo=False)


def apagar_parte(p):
    if p.exists():
        # O systemd pode ter criado outras partes dentro desta: saem primeiro.
        l = subprocess.run(["btrfs", "subvolume", "list", "-o", str(p)], capture_output=True, text=True).stdout.splitlines()
        for x in sorted((TOPO / s.split(" path ", 1)[1] for s in l if " path " in s), key=lambda q: -len(str(q))):
            rodar("btrfs", "subvolume", "delete", x, certo=False)
        rodar("btrfs", "subvolume", "delete", p)


def sem_jogo():
    if (RAIZ / "run/cronos/jogo.json").exists():
        raise Parar("há um jogo aberto. Feche-o primeiro.")


MARCA = pathlib.Path("/var/lib/cronos/tem-anterior")
NA_ANTERIOR = "o PC está ligado na versão anterior. Escolha \"Voltar à versão anterior\" para ficar nela, ou reinicie na atual."


def guardar():
    """O sistema de agora, inteiro, para poder voltar. Ocupa só o que mudar depois."""
    u, parte_ = raiz_atual()
    if parte_ != "@":
        raise Parar(NA_ANTERIOR)
    with topo(u) as t:
        for x in ("@quebrado", "@anterior-nova"):
            apagar_parte(t / x)
        # A marca existe só no sistema de agora, e não na cópia: ao voltar, some sozinha.
        MARCA.unlink(missing_ok=True)
        rodar("btrfs", "subvolume", "snapshot", t / "@", t / "@anterior-nova")
        apagar_parte(t / "@anterior")
        (t / "@anterior-nova").rename(t / "@anterior")
    MARCA.write_text(f"{int(time.time())}\n")
    b = pathlib.Path("/boot/anterior")
    shutil.rmtree(b, ignore_errors=True)
    b.mkdir()
    nomes = [n for n in instalados("/") if os.path.exists(f"/boot/vmlinuz-{n}") and os.path.exists(f"/boot/initramfs-{n}.img")]
    if not nomes:
        raise Parar("não achei o kernel atual em /boot.")
    for n in nomes:                                 # todos: cada um só funciona com os módulos do mesmo dia
        for x in (f"vmlinuz-{n}", f"initramfs-{n}.img"):
            shutil.copyfile(f"/boot/{x}", b / x)
    nome = nomes[0]
    pathlib.Path("/boot/loader/entries/cronos-anterior.conf").write_text(
        f"title    CronOS, antes da última atualização\nsort-key 05-anterior\nlinux    /anterior/vmlinuz-{nome}\ninitrd   /anterior/initramfs-{nome}.img\noptions  {opcoes(nome, u, '@anterior')}\n")
    subprocess.run(["sync"])


def fixos():
    """As versões conferidas do kernel e do Mesa da BC-250, que vêm com o launcher."""
    l = [x.split() for x in ler(AQUI / "versoes-bc250.txt").splitlines() if x.strip() and not x.startswith("#")]
    return [x for x in l if len(x) == 4 and re.fullmatch(r"[a-z0-9.+_-]+", x[0]) and re.fullmatch(r"[A-Za-z0-9.:+_-]+\.pkg\.tar\.zst", x[2]) and re.fullmatch(r"[0-9a-f]{64}", x[3])]


def faltam_fixos():
    tem = dict(x.split() for x in subprocess.run(["pacman", "-Q"], capture_output=True, text=True).stdout.splitlines() if len(x.split()) == 2)
    # Só atualiza o que já existe, e só para a frente: quem voltou uma versão de propósito não é contrariado.
    r = []
    for x in fixos():
        if x[0] in tem and tem[x[0]] != x[1] and subprocess.run(["vercmp", x[1], tem[x[0]]], capture_output=True, text=True).stdout.strip() == "1":
            r.append(x)
    return r


def procurar():
    """O que há para atualizar, sem mexer no sistema: a lista nova vai para uma pasta à parte."""
    raiz_atual()
    bd = pathlib.Path("/run/cronos/bd")
    shutil.rmtree(bd, ignore_errors=True)
    bd.mkdir(parents=True)
    (bd / "local").symlink_to("/var/lib/pacman/local")
    r = subprocess.run(["pacman", "-Sy", "--dbpath", str(bd), "--logfile", "/dev/null", "--disable-sandbox"], capture_output=True, text=True)
    if r.returncode:
        raise Parar("não consegui falar com os servidores do Arch e do CachyOS. Confira a internet.")
    l = [x.split()[0] for x in subprocess.run(["pacman", "-Qu", "--dbpath", str(bd)], capture_output=True, text=True).stdout.splitlines() if x.strip() and "[ignored]" not in x]
    shutil.rmtree(bd, ignore_errors=True)
    return {"pacotes": len(l), "nomes": l[:200], "bc250": [x[0] + " " + x[1] for x in faltam_fixos()], "anterior": tem_anterior()}


def tem_anterior():
    return os.path.exists("/boot/loader/entries/cronos-anterior.conf")


def pacman(*a, de=0, ate=0, texto=""):
    """Roda o pacman contando os passos dele. Devolve (deu certo, o que ele disse)."""
    p = subprocess.Popen(["pacman", *a], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=os.environ | {"LC_ALL": "C.UTF-8"})
    tudo, baixados, total = [], 0, 0
    for l in p.stdout:
        l = l.rstrip()
        tudo.append(l)
        anotar("  " + l)
        if m := re.match(r"Packages? \((\d+)\)", l):
            total = int(m[1])
        elif l.endswith("downloading...") and total:
            baixados += 1
            dizer(de + (ate - de) * 0.5 * min(1, baixados / total), f"Baixando {l.split()[0]}")
        elif m := re.match(r"\(\s*(\d+)/(\d+)\)\s+(upgrading|installing|reinstalling|downgrading) (\S+)", l):
            dizer(de + (ate - de) * (0.5 + 0.45 * int(m[1]) / int(m[2])), f"{texto} ({m[1]} de {m[2]})")
    return p.wait() == 0, "\n".join(tudo[-80:])


def baixar_fixos(l):
    pasta = pathlib.Path("/var/cache/pacman/pkg")
    for n, (nome, versao, arq, certa) in enumerate(l):
        dizer(3 + 14 * n / len(l), f"Baixando {nome} {versao}")
        h, destino = hashlib.sha256(), pasta / arq
        try:
            q = urllib.request.Request(f"{ORIGEM_BC250}/{arq}", headers={"User-Agent": "cronos"})
            with urllib.request.urlopen(q, timeout=60) as r, open(f"{destino}.parte", "wb") as f:
                while b := r.read(1 << 20):
                    h.update(b)
                    f.write(b)
        except OSError as e:
            raise Parar(f"não consegui baixar {nome}: {e}") from None
        if h.hexdigest() != certa:
            os.remove(f"{destino}.parte")
            raise Parar(f"{arq} não é o arquivo conferido. Nada foi mudado.")
        os.replace(f"{destino}.parte", destino)
    return [str(pasta / x[2]) for x in l]


def atualizar():
    sem_jogo()
    u, onde = raiz_atual()
    if onde != "@":
        raise Parar(NA_ANTERIOR)
    s = os.statvfs("/")
    if s.f_bavail * s.f_frsize < 5 * 10**9:
        raise Parar("são necessários 5 GB livres no disco do sistema.")
    dizer(1, "Procurando atualizações")
    novos = faltam_fixos()
    p = procurar()
    if not p["pacotes"] and not novos:
        return "O sistema já está em dia."
    if os.path.exists("/var/lib/pacman/db.lck"):
        if subprocess.run(["pgrep", "-x", "pacman"], capture_output=True).returncode == 0:
            raise Parar("outro programa está atualizando o sistema.")
        os.remove("/var/lib/pacman/db.lck")          # sobrou de uma vez em que faltou luz
    # Baixa e confere antes: se der errado aqui, a versão guardada continua sendo a de antes.
    arquivos = baixar_fixos(novos) if novos else []
    dizer(18, "Guardando o sistema atual, para poder voltar")
    guardar()
    dizer(20, "Atualizando as chaves")
    pacman("-Sy", "--noconfirm", "--needed", *[x for x in ("archlinux-keyring", "cachyos-keyring") if subprocess.run(["pacman", "-Q", x], capture_output=True).returncode == 0], de=20, ate=22)
    if novos:
        ok, t = pacman("-U", "--noconfirm", *arquivos, de=22, ate=35, texto="Atualizando o kernel e o Mesa da BC-250")
        if not ok:
            raise Parar(f"o kernel e o Mesa da BC-250 não foram atualizados: {motivo(t)}")
    esperar, ok, t = [], False, ""
    for _ in range(6):
        ok, t = pacman("-Su", "--noconfirm", *(["--ignore", ",".join(esperar)] if esperar else []), de=35, ate=92, texto="Atualizando")
        if ok:
            break
        # Um programa novo que o Mesa da BC-250 ainda não aceita: fica para quando ele também tiver versão conferida.
        presos = re.findall(r"(?:installing|removing) (\S+?)(?: \([^)]*\))? breaks dependency '[^']*' required by \S+", t)
        presos = [x for x in presos if x not in esperar]
        if not presos:
            break
        esperar += presos
    if not ok:
        raise Parar(f"a atualização parou: {motivo(t)}. O sistema continua ligando. Se algo ficar estranho, use \"Voltar à versão anterior\".")
    dizer(94, "Conferindo o que faz o PC ligar")
    menu("/", u)
    for nome in instalados("/"):
        img = pathlib.Path(f"/boot/initramfs-{nome}.img")
        if not img.exists() or img.stat().st_size < 4 << 20 or not os.path.exists(f"/boot/vmlinuz-{nome}"):
            rodar("mkinitcpio", "-p", nome, certo=False)
        if not img.exists() or not os.path.exists(f"/boot/vmlinuz-{nome}"):
            raise Parar(f"o kernel {nome} não ficou pronto em /boot. NÃO reinicie: use \"Voltar à versão anterior\".")
    rodar("paccache", "-rk1", certo=False, calado=True) if shutil.which("paccache") else None
    return "Sistema atualizado. Reinicie para usar." + (f" Ficaram para depois, à espera do Mesa da BC-250: {', '.join(esperar)}." if esperar else "")


def motivo(t):
    l = [x.removeprefix("error: ") for x in t.splitlines() if x.startswith("error:") or "breaks dependency" in x or "conflict" in x]
    return (l or ["o pacman não explicou"])[-1][:200]


def voltar():
    sem_jogo()
    u, atual = raiz_atual()
    b = pathlib.Path("/boot/anterior")
    k = sorted(b.glob("vmlinuz-*"))
    if not tem_anterior() or not k:
        raise Parar("não há uma versão anterior guardada.")
    dizer(20, "Voltando o sistema")
    with topo(u) as t:
        if not (t / "@anterior").exists():
            raise Parar("não há uma versão anterior guardada.")
        apagar_parte(t / "@quebrado")
        # O que está em uso muda só de nome: continua funcionando até reiniciar.
        (t / "@").rename(t / "@quebrado")
        try:
            rodar("btrfs", "subvolume", "snapshot", t / "@anterior", t / "@")
        except Parar:
            (t / "@quebrado").rename(t / "@")
            raise
    dizer(70, "Voltando o kernel")
    for x in (n.name for n in sorted(b.iterdir())):
        shutil.copyfile(b / x, f"/boot/{x}.novo")
        os.replace(f"/boot/{x}.novo", f"/boot/{x}")
    subprocess.run(["sync"])
    return "Pronto. Reinicie para usar a versão anterior. Os seus arquivos e jogos continuam como estão."


def protecoes(ligadas):
    u, _ = raiz_atual()
    menu(RAIZ, u)
    return ("Proteções da CPU ligadas." if ligadas else "Proteções da CPU desligadas.") + " Vale depois de reiniciar."


def main(a):
    try:
        if a == ["discos"]:
            print(json.dumps(situacao()))
            return 0
        if a == ["procurar"]:
            print(json.dumps(procurar()))
            return 0
        if a == ["instalar"]:
            texto = Instalar(json.load(sys.stdin)).rodar()
        elif a == ["atualizar"]:
            texto = atualizar()
        elif a == ["voltar"]:
            texto = voltar()
        elif a in (["protecoes", "sim"], ["protecoes", "nao"]):
            texto = protecoes(a[1] == "sim")
        elif a == ["menu"]:
            if not instalados(RAIZ):
                raise Parar("não achei o kernel do CronOS.")
            menu(RAIZ, raiz_atual()[0])
            texto = "Opções de boot atualizadas."
        else:
            print(__doc__)
            return 2
    except Parar as e:
        t = str(e)
        print("\x1e" + json.dumps({"fim": t[:1].upper() + t[1:]}, ensure_ascii=False), flush=True)
        return 1
    print("\x1e" + json.dumps({"fim": texto}, ensure_ascii=False), flush=True)
    return 0


if __name__ == "__main__":
    os.umask(0o022)
    sys.exit(main(sys.argv[1:]))
