"""Otimização durante o jogo. Usado pelo ajudante.py, no pedido "jogo".

Vale enquanto a conexão com o launcher estiver aberta. Se ela cair (o jogo acabou, o launcher fechou ou travou), tudo volta.
O que mudou fica anotado ANTES de mudar, em /run/cronos/jogo.json: se este programa for derrubado, o systemd chama "desfazer".

  - para os temporizadores do sistema (atualizações, índices, limpezas) e alguns serviços sem uso durante um jogo;
  - congela, sem fechar, os programas do usuário que não são do jogo, e passa a memória deles para a zram;
  - protege a memória do jogo: se faltar, o kernel tira primeiro dos outros programas;
  - junta a memória livre uma vez, antes de o jogo carregar, e segura as arrumações que o kernel faz sozinho.

Nunca toca em: segurança (firewall, senhas, permissões, antivírus, VPN), rede, som, vídeo, controles, ventoinhas e temperatura.
Na dúvida, um programa continua rodando.
"""
import contextlib
import json
import os
import pathlib
import re
import subprocess
import threading
import time

# Nem o temporizador de uma destas coisas é parado, nem o programa é congelado.
PROTEGIDO = re.compile(
    r"cronos|steam|gamescope|gamemode|mangohud|wine|proton|umu|lutris|heroic|bottles|legendary|gogdl|recomp|"           # jogo
    r"clam|aide|rkhunter|chkrootkit|lynis|usbguard|fail2ban|crowdsec|firewall|nftables|iptables|ufw|audit|selinux|apparmor|"
    r"certbot|acme|keyring|kwallet|ksecret|secret|polkit|gpg|gnupg|ssh|pass|bitwarden|keepass|vault|authenticator|fprint|pcscd|"   # segurança
    r"vpn|wireguard|wg-|tailscale|zerotier|warp|netbird|networkmanager|nm-|resolved|dns|dhcp|iwd|wpa|timesync|chrony|ntp|bluetooth|blueman|"
    r"pipewire|wireplumber|pulse|jack|easyeffects|jamesdsp|audio|mpris|playerctl|"                                                        # rede e som
    r"dbus|portal|systemd|kwin|xwayland|plasma-plasmashell|gnome-shell|mutter|hypr|sway|ibus|fcitx|maliit|onboard|orca|"  # sessão e acessibilidade
    r"input|antimicro|controller|joycon|xbox|dualsense|openrazer|solaar|piper|ratbag|"
    r"corectrl|lact|coolercontrol|fancontrol|openrgb|liquid|thermald|sensors|governor|upower|powerdevil|tuned|tlp|scx|"   # controles, temperatura
    r"sunshine|moonlight|obs|gpu-screen-recorder|replay", re.I)
PROCESSOS = re.compile(rb"^(steam|reaper|pressure-vessel|srt-|gamescope|Xwayland|Xorg|wine|kwin_|plasmashell|gnome-shell|mutter|pipewire|wireplumber|pulseaudio|gamemoded)")
# Peças do próprio KDE e do GNOME: só estas podem parar. O resto delas responde a outros programas.
FUNDO = re.compile(r"baloo|tracker|localsearch|akonadi|discover|geoclue|evolution|zeitgeist|update-notifier|packagekit", re.I)
# Serviços do sistema sem uso durante um jogo. Parados, e religados depois.
PARAR = ("cups.socket", "cups.path", "cups.service", "cups-browsed.service", "plocate-updatedb.service", "updatedb.service", "man-db.service", "reflector.service")
# Pesados, mas com trabalho no meio: congelados.
CONGELAR = ("ollama.service", "jellyfin.service", "plexmediaserver.service")
UNIDADE = re.compile(r"[A-Za-z0-9@:._\\-]{1,200}\.(timer|service|socket|path)$")
PEDACO = 32 << 20
MI = 1 << 20


class Jogo:
    def __init__(self, raiz, uid, pid, ambiente, gravar, diario):
        self.raiz, self.uid, self.pid, self.amb, self.gravar, self.diario = raiz, uid, pid, ambiente, gravar, diario
        self.arquivo = raiz / "run/cronos/jogo.json"
        self.estado = {}
        self.manter = set()
        self.recolher = threading.Event()        # ligado = parar de recolher memória
        self.linha = None
        self.liberado = 0

    # ---- Ajudas ----
    def _systemctl(self, *a, prazo=20):
        try:
            return subprocess.run(["systemctl", *a], stdin=subprocess.DEVNULL, capture_output=True, text=True, env=self.amb, timeout=prazo)
        except (OSError, subprocess.TimeoutExpired):
            return subprocess.CompletedProcess(a, 1, "", "")

    def _anotar(self):
        self.gravar(self.arquivo, json.dumps(self.estado))

    def _ler(self, p):
        try:
            return (self.raiz / p).read_text().strip()
        except OSError:
            return None

    def _por(self, p, v):
        try:
            with open(self.raiz / p, "w") as f:
                f.write(str(v))
            return True
        except OSError:
            return False

    # ---- Serviços do sistema ----
    def _ativos(self):
        l = [x.split()[0] for x in self._systemctl("list-units", "--type=timer", "--state=active", "--plain", "--no-legend", "--no-pager").stdout.splitlines() if x.split()]
        l = [u for u in l if UNIDADE.fullmatch(u) and (not PROTEGIDO.search(u) or u == "systemd-tmpfiles-clean.timer")]
        servicos = [u for u in PARAR if self._systemctl("is-active", "--quiet", u).returncode == 0]
        if any(u.startswith("cups") for u in servicos):
            with contextlib.suppress(OSError, subprocess.TimeoutExpired):
                if subprocess.run(["lpstat", "-o"], stdin=subprocess.DEVNULL, capture_output=True, text=True, env=self.amb, timeout=4).stdout.strip():
                    servicos = [u for u in servicos if not u.startswith("cups")]       # há algo imprimindo
        return l + servicos

    # ---- Programas do usuário ----
    def _processos(self, grupo):
        l = []
        for d, _, _ in os.walk(grupo):
            with contextlib.suppress(OSError):
                l += [int(x) for x in pathlib.Path(d, "cgroup.procs").read_text().split()]
        return l

    def _protegido(self, nome, pids):
        if PROTEGIDO.search(nome) or self.pid in pids or self.manter & set(pids):
            return True
        for p in pids:
            try:
                c = (self.raiz / f"proc/{p}/comm").read_bytes()
                if PROCESSOS.match(c) or PROTEGIDO.search(c.decode(errors="replace")) or b"CRONOS_SESSAO=" in (self.raiz / f"proc/{p}/environ").read_bytes():
                    return True
            except FileNotFoundError:
                continue                # acabou de sair
            except OSError:
                return True
        return False

    def candidatos(self):
        base = self.raiz / f"sys/fs/cgroup/user.slice/user-{self.uid}.slice/user@{self.uid}.service"
        achados = []

        def olhar(pasta, fundo):
            for d in sorted(pasta.iterdir()) if pasta.is_dir() else ():
                if not d.is_dir() or d.is_symlink():
                    continue
                if d.name.endswith(".slice"):
                    olhar(d, fundo)
                elif d.name.endswith((".scope", ".service")) and (not fundo or FUNDO.search(d.name)):
                    pids = self._processos(d)
                    if pids and not self._protegido(d.name, pids):
                        achados.append(d)
        with contextlib.suppress(OSError):
            olhar(base / "app.slice", False)
            olhar(base / "background.slice", True)
            olhar(base / "session.slice", True)
        for u in CONGELAR:
            d = self.raiz / "sys/fs/cgroup/system.slice" / u
            if d.is_dir() and self._processos(d):
                achados.append(d)
        return achados

    def congelar(self):
        self.proteger()                          # de novo: o jogo pode ter aberto em outro grupo
        novos = [str(d) for d in self.candidatos() if (d / "cgroup.freeze").exists()]
        self.estado["congelados"] = novos
        self._anotar()
        for d in novos:
            self._por(pathlib.Path(d, "cgroup.freeze"), 1)
        # Um programa pode ter aberto outra coisa entre a conferência e o congelamento.
        for d in list(novos):
            if self._protegido(pathlib.Path(d).name, self._processos(d)):
                self._por(pathlib.Path(d, "cgroup.freeze"), 0)
                self.estado["congelados"].remove(d)
        self._anotar()
        self._guardar_memoria()

    def descongelar(self):
        self.recolher.set()
        for d in self.estado.get("congelados", []):
            f = pathlib.Path(d, "cgroup.freeze")
            if f.exists():
                self._por(f, 0)
        if self.estado.get("congelados"):
            self.estado["congelados"] = []
            self._anotar()

    # ---- Memória ----
    def _grupo_de(self, pid):
        """O grupo do programa, de fora para dentro: user.slice, user-1000.slice, ..., o dele."""
        partes = pathlib.PurePosixPath((self._ler(f"proc/{pid}/cgroup") or "").rpartition("0::/")[2]).parts
        if len(partes) < 3 or partes[:2] != ("user.slice", f"user-{self.uid}.slice") or ".." in partes:
            return []
        return ["sys/fs/cgroup/" + "/".join(partes[:n]) for n in range(1, len(partes) + 1)]

    def _protecao(self):
        """memory.low: até esse tanto, o kernel só mexe no grupo se não houver mais de onde tirar. É preferência, não reserva: nada
        falta aos outros enquanto houver memória. O som e a tela ganham a parte deles, para não engasgarem no lugar do jogo."""
        try:
            total = int(re.search(r"MemTotal:\s+(\d+)", self._ler("proc/meminfo") or "")[1]) << 10
        except TypeError:
            return {}
        jogo, sessao = min(total * 60 // 100, total - 2048 * MI) // MI * MI, min(512 * MI, total // 32 // MI * MI)
        if jogo < 1024 * MI:
            return {}
        grupos = [self._grupo_de(self.pid)]
        # Um jogo da Steam que já estava aberta fica no grupo dela, e não no do launcher.
        for p in (self.raiz / "proc").glob("[0-9]*/comm"):
            with contextlib.suppress(OSError):
                if p.read_text().strip() == "reaper":
                    grupos.append(self._grupo_de(p.parent.name))
        grupos = [g for g in grupos if g]
        if not grupos:
            return {}
        base = f"sys/fs/cgroup/user.slice/user-{self.uid}.slice/user@{self.uid}.service"
        valores = {base: sessao, base + "/session.slice": sessao}
        for g in grupos:                         # os de fora precisam cobrir os de dentro, senão a proteção não vale
            for d in g[:-1]:
                valores[d] = jogo + sessao
        for g in grupos:
            valores[g[-1]] = jogo
        ajustes = {}
        for d, v in valores.items():
            antes = self._ler(d + "/memory.low")
            if antes is not None and antes.isdigit() and int(antes) < v:
                ajustes[d + "/memory.low"] = [antes, str(v)]
        return ajustes

    def proteger(self):
        # Na segunda vez, o valor de antes continua sendo o que havia antes de tudo.
        novos = {p: [self.estado["ajustes"].get(p, v)[0], v[1]] for p, v in self._protecao().items()}
        if novos:
            self.estado["ajustes"].update(novos)
            self._anotar()
            for p, (_, v) in novos.items():
                self._por(p, v)

    def _zram(self):
        """Quanto de RAM a memória compactada ocupa agora."""
        n = 0
        for f in (self.raiz / "sys/block").glob("zram*/mm_stat"):
            with contextlib.suppress(OSError, ValueError, IndexError):
                n += int(f.read_text().split()[2])
        return n

    def _guardar_memoria(self):
        """Passa para a memória compactada o que está congelado. Só com zram: escrever em disco atrapalharia o jogo."""
        if self.linha and self.linha.is_alive():
            self.recolher.set()
            self.linha.join(5)
        if "/dev/zram" not in (self._ler("proc/swaps") or ""):
            return
        self.recolher = parar = threading.Event()
        grupos = list(self.estado["congelados"])

        def trabalho():
            saiu, ocupava = 0, self._zram()
            for d in grupos:
                g = pathlib.Path(d)
                try:
                    antes = int((g / "memory.current").read_text())
                except (OSError, ValueError):
                    continue
                falta, recusas, extra = antes - (8 << 20), 0, " swappiness=200"
                while falta > 0 and recusas < 2 and not parar.is_set():
                    try:
                        with open(g / "memory.reclaim", "w") as f:
                            f.write(f"{min(PEDACO, falta)}{extra}")
                        recusas = 0
                    except BlockingIOError:
                        recusas += 1
                    except OSError:
                        if not extra:
                            break
                        extra = ""               # núcleos antigos não aceitam dizer o que recolher
                        continue
                    falta -= PEDACO
                    time.sleep(0.02)
                with contextlib.suppress(OSError, ValueError):
                    saiu += max(0, antes - int((g / "memory.current").read_text()))
            # O que saiu, menos o que passou a ocupar compactado.
            self.liberado = max(self.liberado, saiu - max(0, self._zram() - ocupava))
        self.linha = threading.Thread(target=trabalho, daemon=True)
        self.linha.start()

    # ---- Entrar e sair ----
    def entrar(self):
        self.desfazer()                          # sobra de uma vez que não terminou direito
        parar = self._ativos()
        ajustes = {}
        for p, v, se in (("proc/sys/vm/compaction_proactiveness", "0", None), ("sys/kernel/mm/ksm/run", "0", "1")):
            antes = self._ler(p)
            if antes is not None and antes != v and (se is None or antes == se):
                ajustes[p] = [antes, v]
        self.estado = {"unidades": parar, "ajustes": ajustes, "congelados": []}
        self._anotar()
        if parar:
            self._systemctl("stop", *parar, prazo=30)
        self._por("proc/sys/vm/compact_memory", 1)
        for p, (_, v) in ajustes.items():
            self._por(p, v)
        self.proteger()
        self.diario(f"jogo: parados {', '.join(parar) or 'nenhum serviço'}")

    def desfazer(self):
        if not self.estado:
            try:
                self.estado = json.loads(self.arquivo.read_text())
            except (OSError, ValueError):
                self.estado = {}
        if not self.estado:
            return False
        self.descongelar()
        if self.linha:
            self.linha.join(5)
        for p, (antes, nosso) in self.estado.get("ajustes", {}).items():
            if self._ler(p) == nosso:            # se alguém mudou no meio do jogo, fica o dele
                self._por(p, antes)
        unidades = [u for u in self.estado.get("unidades", []) if UNIDADE.fullmatch(u)]
        # Sem esperar: um serviço lento não pode segurar os outros. O systemd recusa sozinho se o PC estiver desligando.
        if unidades:
            self._systemctl("start", "--no-block", *unidades)
        with contextlib.suppress(OSError):
            self.arquivo.unlink()
        self.diario("jogo: tudo voltou ao normal")
        self.estado = {}
        return True

    def resumo(self):
        nomes = []
        for d in self.estado.get("congelados", []):
            n = pathlib.Path(d).name
            with contextlib.suppress(OSError):
                pids = self._processos(d)
                if pids:
                    n = (self.raiz / f"proc/{pids[0]}/comm").read_text().strip() or n
            nomes.append(n[:40])
        return {"pausados": nomes[:60], "parados": self.estado.get("unidades", [])[:60], "liberado": self.liberado}


def rodar(c, manter, **k):
    """Fica aqui durante o jogo inteiro. c = a conversa com o launcher."""
    j = Jogo(**k)
    j.manter = set(manter)
    ativo, medido = False, None
    try:
        j.entrar()
        c.dizer(t="jogo", ativo=False, **j.resumo())
        while not c.caiu:
            x = c.esperar(1 if j.linha and j.linha.is_alive() else 3600)
            for r in x:
                if r.get("cancelar"):
                    return "Tudo voltou ao normal."
                if isinstance(r.get("manter"), list) and len(r["manter"]) <= 4096 and all(type(p) is int for p in r["manter"]):
                    j.manter = set(r["manter"])
                if "frente" in r and (r["frente"] is True) != ativo:
                    # O jogo está na frente: pausa. A pessoa saiu dele para usar outra coisa: tudo volta a andar na hora.
                    ativo = r["frente"] is True
                    j.congelar() if ativo else j.descongelar()
                    medido = None
                    c.dizer(t="jogo", ativo=ativo, **j.resumo())
            if ativo and medido is None and not (j.linha and j.linha.is_alive()):
                medido = j.liberado
                c.dizer(t="jogo", ativo=True, **j.resumo())
        return "O launcher fechou: tudo voltou ao normal."
    finally:
        j.desfazer()
