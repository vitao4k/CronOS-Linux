#!/usr/bin/python3
"""Testes do serviço de ajustes (dados/servico) com uma placa, um governador e um systemd de mentira, em uma pasta separada.
Precisa de administrador, porque confere que outros usuários são recusados. Uso: testes/servico.py [CARGA_CPU]"""
import json
import os
import pathlib
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

FONTE = pathlib.Path(__file__).resolve().parent.parent / "dados"
T = pathlib.Path(tempfile.mkdtemp(prefix="cronos-servico-"))
P, R, B = T / "servico", T / "raiz", T / "bin"
T.chmod(0o755)
certos = falhas = 0


def caso(nome, ok, extra=""):
    global certos, falhas
    certos, falhas = certos + bool(ok), falhas + (not ok)
    print(("ok   " if ok else "FALHA"), nome, "" if ok else f"\n      {extra}", flush=True)


def programa(p, texto):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(texto)
    p.chmod(0o755)


SMU = '''
import json, os, pathlib
R = pathlib.Path(os.environ["CRONOS_CPU_RAIZ"]); F = R / "placa.json"
M = json.loads((R / "modelo.json").read_text()) if (R / "modelo.json").exists() else {}
def ler(): return json.loads(F.read_text()) if F.exists() else {"mhz": 3500, "esc": 0, "temp": 100}
class Bc250Smu:
    def __init__(s, use_flock=True): pass
    def g(s, **k):
        d = ler(); d.update(k); F.write_text(json.dumps(d))
        t = 45 + (d["mhz"] - 3400) * .03 + (s.v(d) - 1000) * .08 + M.get("calor", 0)
        (R / "sys/class/hwmon/hwmon0/temp1_input").write_text(str(int(t * 1000)))
    def v(s, d): m, e = d["mhz"], d["esc"]; return int(.0003 * m * m + (-1.519 + e * .004325) * m + 2800 - e * 10 - 60 + M.get("mv", 0))
    def check_test_message(s): return True
    def q3_0x8f_set_max_cpu_boost_clk(s, m): s.g(mhz=m)
    def q3_0x50_scale_f_vid_curve(s, e): s.g(esc=e)
    def q3_0x8b_set_cpu_max_temperature(s, t): s.g(temp=t)
    def disable_extra_cpu_gpu_voltage(s, x): s.g(extra=not x)
    def gpu(s, **k): G = R / "gpu.json"; d = json.loads(G.read_text()) if G.exists() else {}; d.update(k); G.write_text(json.dumps({a: b for a, b in d.items() if b})); open(R / "gpu.log", "a").write(json.dumps(k) + "\\n"); return d
    def force_gfx_freq(s, m): s.gpu(mhz=m)
    def force_gfx_vid(s, m): s.gpu(mv=m)
    def unforce_gfx_freq(s): s.gpu(mhz=0)
    def unforce_gfx_vid(s): s.gpu(mv=0)
    def q3_0x37_get_current_gpu_voltage(s): d = s.gpu(); return d.get("mv", 0) + M.get("queda", -8)
    def q3_0x36_get_current_cpu_voltage(s): return s.v(ler())
    def q3_0x43_get_core_freq(s, i):
        d = ler(); F.with_name("vezes").write_text(str(n := (int(F.with_name("vezes").read_text()) if F.with_name("vezes").exists() else 0) + 1))
        return 3600 if M.get("preguica") == i and d["mhz"] > 3600 and n > M.get("depois", 0) else d["mhz"]
'''
SYSTEMCTL = f'''#!/bin/bash
R={R}; echo "$*" >> $R/systemctl.log; L=$R/ligados; mkdir -p $L
alg() {{ [ "$1" = "$(cat $R/recusa 2>/dev/null)" ] && return 1; mkdir -p $R/sys/block/zram0; echo "lzo lz4 zstd" | sed "s/\\b$1\\b/[$1]/" > $R/sys/block/zram0/comp_algorithm; }}
nosso() {{ alg $(sed -n 's/.*--algorithm \\([a-z0-9]*\\)).*/\\1/p' $R/etc/systemd/system/cronos-zram.service) && liga 1000; }}
liga() {{ grep -q ^/dev/zram0 $R/proc/swaps || echo "/dev/zram0 partition $1 0 100" >> $R/proc/swaps; }}
case "$*" in
  *governor*) case "$1" in is-active) [ ! -e $R/governador-quebrado ] || ! grep -q "voltage = 9[0-9][0-9]" $R/run/cronos-bc250/config.toml 2>/dev/null ;;
     restart|start|enable) [ -e $R/tem-correcao ] && grep -q "fix-freq = true" $R/etc/cyan-skillfish-governor-smu/config.toml && echo patched_freq_metrics > $R/proc/1/mountinfo; exit 0;; esac ;;
  "enable --now cronos-zram.service") liga $(sed -n 's/.*--size \\([0-9]*\\)KiB.*/\\1/p' $R/etc/systemd/system/cronos-zram.service); nosso ;;
  "start cronos-zram.service") nosso ;;
  "start systemd-zram-setup@zram0.service dev-zram0.swap") alg $(sed -n "s/^compression-algorithm = //p" $R/etc/systemd/zram-generator.conf.d/90-cronos.conf $R/usr/lib/systemd/zram-generator.conf.d/50-cronos.conf 2>/dev/null | head -1) && liga 1000 ;;
  "enable --now var-swap-cronos.swap") echo "/var/swap/cronos file 8388604 0 10" >> $R/proc/swaps ;;
  is-enabled*) [ -e $L/$3 ] ;;
  enable*) touch $L/${{@: -1}}; mkdir -p $R/etc/systemd/system/multi-user.target.wants; touch $R/etc/systemd/system/multi-user.target.wants/${{@: -1}} ;;
  disable*) rm -f $L/${{@: -1}} $R/etc/systemd/system/multi-user.target.wants/${{@: -1}} ;;
esac
'''
FERRAMENTA = f'''#!/usr/bin/python3
import json, os, sys
R = "{R}"; F = R + "/vivo.json"; d = json.load(open(F)); a = [x for x in sys.argv[1:] if x != "--yes"]
N = ("SE0.SH0", "SE0.SH1", "SE1.SH0", "SE1.SH1"); C = R + "/etc/bc250-cu-live-manager.conf"; U = R + "/etc/systemd/system/bc250-cu-live-manager.service"
if a[0] == "status":
    for i, n in enumerate(N):
        c = " | ".join(("D+" if d["d"][i] >> p & 1 else "S+") if d["m"][i] >> p & 1 else ("D!" if d["d"][i] >> p & 1 else "--") for p in range(5))
        print(f"| {{n}} | {{c}} | 0x{{d['m'][i]:02x}} | x | {{bin(d['m'][i]).count('1') * 2}}/10 |")
    print("CUs active & routed : %d/40" % sum(bin(x).count("1") * 2 for x in d["m"]))
elif a[0] in ("enable-wgp", "disable-wgp"):
    for x in a[1:]:
        s, h, p = map(int, x.split(".")); d["m"][s * 2 + h] = d["m"][s * 2 + h] | 1 << p if a[0][0] == "e" else d["m"][s * 2 + h] & ~(1 << p)
    json.dump(d, open(F, "w"))
elif a[0] == "write-service-table": open(C, "w").write("BC250_WGP_MASKS=" + ",".join(f"0x{{x:02x}}" for x in d["m"]) + "\\n")
elif a[0] == "install-service": open(U, "w").write("x")
elif a[0] == "uninstall-service": [os.path.exists(x) and os.remove(x) for x in (C, U)]
'''
CARGA_GPU = f'''#!/usr/bin/python3
import json, os, sys, time
m = json.load(open("{R}/vivo.json"))["m"]; ruins = json.load(open("{R}/defeitos.json"))
G = "{R}/gpu.json"
if os.path.exists(G) and "mhz" in json.load(open(G)):       # teste de tensão: cada frequência precisa de um tanto
    time.sleep(0.35); g = json.load(open(G)); pede = json.load(open("{R}/precisa.json")) if os.path.exists("{R}/precisa.json") else {{}}
    sys.exit(pede.get("codigo", 2) if g["mv"] < pede.get(str(g["mhz"]), 0) else 0)
time.sleep(min(2.0, float(sys.argv[1]) / 20))
n = sum(bin(x).count("1") for x in m)
if os.path.exists("{R}/sem-ganho"): n = 12
print("VAZAO", 500 * n)
sys.exit(2 if any(m[int(r[0]) * 2 + int(r[2])] >> int(r[4]) & 1 for r in ruins) else 0)
'''


def montar(cmdline="", zswap="N", ruins=()):
    for d in (R, P, B):
        shutil.rmtree(d, ignore_errors=True)
    for d in ("proc/sys/vm", "proc/sys/kernel/random", "proc/1", "etc/systemd/system", "etc/sysctl.d", "etc/cronos", "var/lib/bc250-control-center", "var/lib/cronos", "run", "usr/bin",
              "sys/module/zswap/parameters", "sys/bus/pci/devices/0", "sys/class/hwmon/hwmon0", "sys/class/hwmon/hwmon1", "etc/cyan-skillfish-governor-smu"):
        (R / d).mkdir(parents=True)
    por = lambda p, t: (R / p).write_text(t)
    por("proc/meminfo", "MemTotal: 16000000 kB\nMemAvailable: 12000000 kB\n"); por("proc/swaps", "Filename Type Size Used Priority\n"); por("proc/sys/vm/swappiness", "180\n")
    por("proc/cmdline", cmdline); por("proc/sys/kernel/random/boot_id", "boot-A"); por("proc/1/mountinfo", ""); por("sys/module/zswap/parameters/enabled", zswap)
    por("sys/bus/pci/devices/0/vendor", "0x1002"); por("sys/bus/pci/devices/0/device", "0x13fe")
    por("sys/class/hwmon/hwmon0/name", "k10temp"); por("sys/class/hwmon/hwmon0/temp1_input", "45000"); por("sys/class/hwmon/hwmon1/name", "amdgpu"); por("sys/class/hwmon/hwmon1/temp1_input", "70000")
    por("vivo.json", json.dumps({"m": [7] * 4, "d": [7] * 4})); por("defeitos.json", json.dumps(list(ruins)))
    por("etc/cyan-skillfish-governor-smu/config.toml", "[gpu-usage]\nfix-metrics = true\n fix-freq = false\n\n[dbus]\nenabled = true\n\n[[safe-points]]\nfrequency = 500\nvoltage = 700\n\n[[safe-points]]\nfrequency = 2000\nvoltage = 1000\n")
    por("etc/cronos/permitidos", "1500\n")
    programa(R / "var/lib/bc250-control-center/bc250-cu-live-manager", FERRAMENTA)
    for a in (FONTE / "servico/ajudante.py", FONTE / "servico/jogo.py", FONTE / "servico/temperatura.py", FONTE / "servico/sistema.py", FONTE / "servico/versoes-bc250.txt", *(FONTE / "servico").glob("abertura*"), FONTE / "swap/swap.sh", FONTE / "cpu/cpu.py", FONTE / "cu/cu.py", FONTE / "gpu/tensao.py", FONTE / "cu/registros.py"):
        P.mkdir(exist_ok=True)
        shutil.copy(a, P)
    programa(P / "bc250_smu/__init__.py", SMU)
    programa(P / "carga-gpu", CARGA_GPU)
    if len(sys.argv) > 1:
        shutil.copy(sys.argv[1], P / "carga-cpu")
    else:
        programa(P / "carga-cpu", f"#!/bin/sh\necho $1 >> {R}/carga.log\nexec sleep 100\n")
    programa(B / "systemctl", SYSTEMCTL)
    programa(B / "busctl", f'#!/bin/bash\n[ -e {R}/governador-mudo ] && {{ echo "Unknown object" >&2; exit 1; }}\necho "${{@:7}}" >> {R}/busctl.log\n')
    programa(B / "sysctl", f'#!/bin/bash\nv=${{!#}}; echo ${{v#*=}} > {R}/proc/sys/vm/swappiness\n')
    programa(B / "swapoff", f'#!/bin/bash\nsed -i "\\\\#^$1 #d" {R}/proc/swaps\n')
    programa(B / "journalctl", "#!/bin/sh\necho 'config error: ponto invalido'\n")
    programa(B / "cyan-skillfish-governor-smu", "#!/bin/sh\n")
    for x in ("mkswap", "chattr", "chcon", "btrfs", "fallocate", "dmesg", "zramctl"):
        programa(B / x, "#!/bin/sh\nexit 0\n")


AMB = {**os.environ, "PATH": f"{B}:/usr/sbin:/usr/bin:/sbin:/bin", "CRONOS_AJUDANTE_RAIZ": str(R), "CRONOS_SWAP_RAIZ": str(R), "CRONOS_SWAP_FS": "ext4",
       "CRONOS_CPU_RAIZ": str(R), "CRONOS_CPU_SEGUNDOS": "0.3", "CRONOS_CU_RAIZ": str(R), "CRONOS_CU_CURTO": "1"}


class Pedido:
    """Fala com o serviço como o launcher fala. uid != 0 = conecta como outro usuário."""

    def __init__(self, bruto, uid=0):
        self.linhas, self.fim, self.resto = [], None, b""
        nome = str(T / f"s{time.monotonic_ns()}")
        ouvinte = socket.socket(socket.AF_UNIX)
        ouvinte.bind(nome); os.chmod(nome, 0o666); ouvinte.listen()
        if uid:
            a, b = socket.socketpair()
            if not os.fork():
                try:
                    os.setgroups([]); os.setgid(uid); os.setuid(uid)
                    s = socket.socket(socket.AF_UNIX); s.connect(nome); socket.send_fds(b, [b"x"], [s.fileno()])
                finally:
                    os._exit(0)
            self.s = socket.socket(fileno=socket.recv_fds(a, 1, 1)[1][0])
        else:
            self.s = socket.socket(socket.AF_UNIX); self.s.connect(nome)
        la, _ = ouvinte.accept()
        # O grupo de quem pediu, como o sistema mostraria.
        quem = R / f"proc/{struct.unpack('3i', la.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0]}"
        if (R / "proc").is_dir() and not quem.exists() and uid:
            quem.mkdir(); (quem / "cgroup").write_text("0::/user.slice/user-1500.slice/user@1500.service/app.slice/app-terminal-5.scope\n")
        self.p = subprocess.Popen([sys.executable, "-I", "-B", str(P / "ajudante.py"), "atender"], stdin=la, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, env=AMB)
        la.close(); ouvinte.close(); os.unlink(nome)
        self.s.sendall(bruto if isinstance(bruto, bytes) else json.dumps(bruto).encode() + b"\n")

    def ate(self, *tipos, prazo=60):
        self.s.settimeout(prazo)
        while True:
            while b"\n" in self.resto:
                l, _, self.resto = self.resto.partition(b"\n")
                x = json.loads(l)
                self.linhas.append(x)
                if x["t"] in tipos:
                    return x
            d = self.s.recv(65536)
            if not d:
                return {"t": "caiu"}
            self.resto += d

    def acabar(self, prazo=60):
        x = self.ate("fim", prazo=prazo)
        self.diario = self.p.communicate(timeout=30)[1].decode()
        return x

    def mandar(self, **k):
        self.s.sendall(json.dumps(k).encode() + b"\n")


def pedir(**k):
    p = Pedido(k)
    return p.acabar(), p


ler = lambda p: (R / p).read_text() if (R / p).exists() else ""
salvo = lambda: json.loads(ler("etc/cronos/desempenho.json") or "{}")
placa = lambda: json.loads(ler("placa.json") or '{"mhz":3500}')
vivo = lambda: json.loads(ler("vivo.json"))["m"]

# ---- Quem pode pedir, e o quê ----
montar()
x = Pedido({"op": "ola"}).acabar(); caso("ola diz a versão", x["ok"] and x["versao"] == 11, x)
x = Pedido({"op": "ola"}, uid=1500).acabar(); caso("usuário autorizado passa", x["ok"], x)
q = Pedido({"op": "swap", "uso": 10}, uid=1501); x = q.acabar(); caso("outro usuário é recusado", not x["ok"] and x["codigo"] == "negado" and ler("proc/sys/vm/swappiness") == "180\n" and "recusado: usuário 1501" in q.diario, (x, q.diario))
for nome, ruim in {"op que não existe": {"op": "rodar", "comando": "id"}, "campo a mais": {"op": "swap", "uso": 10, "arquivo_de": "/etc/shadow"}, "texto no lugar de número": {"op": "swap", "uso": "10; rm -rf /"},
                   "número fora do limite": {"op": "swap", "uso": 201}, "verdadeiro no lugar de número": {"op": "swap", "uso": True}, "fração": {"op": "swap", "uso": 10.5}, "negativo": {"op": "swap", "arquivo": -1},
                   "tensão de CPU alta demais": {"op": "cpu-testar", "mhz": 4000, "mv": 1400, "graus": 85}, "clock de CPU alto demais": {"op": "cpu-testar", "mhz": 5000, "mv": 1200, "graus": 85},
                   "falta um campo": {"op": "cpu-testar", "mhz": 4000}, "GPU acima do teto": {"op": "gpu-perfil", "perfil": "manual", "min": 1000, "max": 2400, "temp": 80}, "GPU sem freio": {"op": "gpu-perfil", "perfil": "manual", "min": 1000, "max": 2000, "temp": 95},
                   "GPU invertida": {"op": "gpu-perfil", "perfil": "manual", "min": 2000, "max": 1000, "temp": 80}, "perfil com caminho": {"op": "gpu-perfil", "perfil": "../../x", "min": 1000, "max": 2000, "temp": 80},
                   "sobretensão da GPU": {"op": "gpu-tensao", "modo": "pontos", "segundos": 10, "pontos": [[500, 700], [2000, 1200]]}, "tensão que cai": {"op": "gpu-tensao", "modo": "pontos", "segundos": 10, "pontos": [[500, 800], [2000, 700]]}, "ponto com texto": {"op": "gpu-tensao", "modo": "pontos", "segundos": 10, "pontos": [[500, 700], ["2000; id", 900]]}, "CUs ímpares": {"op": "cu-testar", "cus_": 25, "segundos": 60}, "lista no lugar do pedido": [1], "op que é lista": {"op": ["swap"]}}.items():
    x = Pedido(ruim).acabar()
    caso(f"recusa: {nome}", not x["ok"] and not ler("placa.json") and not ler("busctl.log") and ler("proc/sys/vm/swappiness") == "180\n" and vivo() == [7] * 4 and not salvo(), x)
x = Pedido(b"\x00\xff nada\n").acabar(); caso("recusa: lixo", not x["ok"], x)
q = Pedido(b"x" * 200000 + b"\n"); caso("recusa: linha enorme", q.ate("fim")["ok"] is False)
(R / "sys/bus/pci/devices/0/device").write_text("0x9999"); x, _ = pedir(op="cpu-testar", mhz=3600, mv=1200, graus=85); caso("em outra placa, nada de BC-250", not x["ok"] and "BC-250" in x["x"], x)

aj = lambda a: subprocess.run([sys.executable, "-I", "-B", str(P / "ajudante.py"), a], env=AMB, capture_output=True, text=True)

# ---- Durante o jogo ----
U = "sys/fs/cgroup/user.slice/user-1500.slice/user@1500.service"
UNIDADES = {"plocate-updatedb.timer", "systemd-tmpfiles-clean.timer", "atualizar-tudo.timer", "clamav-freshclam.timer", "certbot.timer", "cups.socket", "cups.service"}


def grupo(caminho, *pids, comm="programa", amb=""):
    d = R / caminho; d.mkdir(parents=True, exist_ok=True)
    (d / "cgroup.procs").write_text("".join(f"{p}\n" for p in pids)); (d / "cgroup.freeze").write_text("0"); (d / "memory.current").write_text(str(300 << 20)); (d / "memory.reclaim").write_text("")
    for x in (d, *d.parents):
        if x.name == "cgroup": break
        (x / "memory.low").write_text("0\n")
    for p in pids:
        (R / f"proc/{p}").mkdir(exist_ok=True); (R / f"proc/{p}/comm").write_text(comm + "\n"); (R / f"proc/{p}/environ").write_text(amb); (R / f"proc/{p}/cgroup").write_text("0::/" + str(d.relative_to(R / "sys/fs/cgroup")) + "\n")
    return d


def montar_jogo():
    montar()
    (R / "sys/kernel/mm/ksm").mkdir(parents=True); (R / "sys/kernel/mm/ksm/run").write_text("1\n"); (R / "proc/sys/vm/compaction_proactiveness").write_text("20\n"); (R / "proc/sys/vm/compact_memory").write_text("")
    (R / "proc/swaps").write_text("Filename Type Size Used Priority\n/dev/zram0 partition 8000000 0 100\n")
    (R / "ativas").mkdir(); (R / "proc/meminfo").write_text("MemTotal: 15728640 kB\nMemAvailable: 9000000 kB\n"); (R / U / "session.slice").mkdir(parents=True); (R / U / "session.slice/memory.low").write_text("0\n")
    for u in UNIDADES: (R / "ativas" / u).write_text("")
    programa(B / "systemctl", f"""#!/bin/bash
A={R}/ativas; echo "$*" >> {R}/systemctl.log
case "$1" in
  list-units) for u in $(ls $A | grep timer$); do echo "$u loaded active waiting x"; done ;;
  is-active) [ -e $A/$3 ] ;;
  stop) shift; for u; do rm -f $A/$u; done ;;
  start) shift; for u; do [ "$u" = --no-block ] || touch $A/$u; done ;;
esac
""")
    programa(B / "lpstat", f"#!/bin/sh\ncat {R}/fila 2>/dev/null\n")
    a = f"{U}/app.slice"
    g = {"navegador": grupo(f"{a}/app-firefox-1.scope", 4001, 4002, comm="firefox"), "discord": grupo(f"{a}/app-discord-2.scope", 4010, comm="Discord"), "steam": grupo(f"{a}/cronos-steam-9.scope", 4020, comm="steam"),
         "jogo": grupo(f"{a}/app-coisa-3.scope", 4030, comm="hl2", amb="A=1\0CRONOS_SESSAO=abc\0"), "som": grupo(f"{a}/pipewire.service", 4040, comm="pipewire"), "senhas": grupo(f"{a}/app-org.keepassxc.KeePassXC-4.scope", 4050, comm="keepassxc"),
         "launcher": grupo(f"{a}/app-terminal-5.scope", os.getpid(), comm="python3"), "vazio": grupo(f"{a}/app-vazio.scope"), "dentro": grupo(f"{a}/app-editor.slice/app-editor-6.scope", 4060, comm="kate"),
         "indice": grupo(f"{U}/background.slice/kde-baloo.service", 4070, comm="baloo_file"), "kded": grupo(f"{U}/background.slice/plasma-kded6.service", 4080, comm="kded6"), "outro": grupo("sys/fs/cgroup/user.slice/user-1600.slice/user@1600.service/app.slice/app-x.scope", 4090),
         "servidor": grupo("sys/fs/cgroup/system.slice/jellyfin.service", 4100, comm="jellyfin"), "ssh": grupo("sys/fs/cgroup/system.slice/sshd.service", 4110, comm="sshd"), "embrulho": grupo(f"{a}/app-lancador-7.scope", 4120, comm="wineserver")}
    return g


ativas = lambda: {p.name for p in (R / "ativas").iterdir()}
frios = lambda g: {k for k, d in g.items() if (d / "cgroup.freeze").read_text() == "1"}
SEGURAS = {"clamav-freshclam.timer", "certbot.timer"}
TODOS = {"navegador", "discord", "dentro", "indice", "servidor"}
baixo = lambda: {str(p.parent.relative_to(R / "sys/fs/cgroup")).removeprefix(str(pathlib.Path(U).relative_to("sys/fs/cgroup"))): int(p.read_text()) >> 20 for p in (R / "sys/fs/cgroup").rglob("memory.low") if p.read_text().strip() != "0"}
normal = lambda g: not baixo() and ativas() == UNIDADES and not frios(g) and ler("proc/sys/vm/compaction_proactiveness").strip() == "20" and ler("sys/kernel/mm/ksm/run").strip() == "1" and not (R / "run/cronos/jogo.json").exists()

g = montar_jogo(); (R / "etc/cronos/permitidos").write_text("0\n1500\n")
q = Pedido({"op": "jogo", "manter": [4010]}, uid=1500); x = q.ate("jogo", "fim")
caso("jogo: para os temporizadores e a impressora, menos os de segurança", x["t"] == "jogo" and ativas() == SEGURAS and "cups.service" in x["parados"], (x, ativas()))
caso("jogo: junta a memória e segura as arrumações do kernel", ler("proc/sys/vm/compact_memory") == "1" and ler("proc/sys/vm/compaction_proactiveness") == "0" and ler("sys/kernel/mm/ksm/run") == "0")
caso("jogo: enquanto ele não está na frente, nenhum programa é pausado", not frios(g), frios(g))
(g["launcher"] / "cgroup.procs").write_text("4999\n")
caso("jogo: a memória dele fica protegida, e a do som e da tela também", baixo() == {"/app.slice/app-terminal-5.scope": 9216, "/app.slice": 9696, "": 9696, "user.slice/user-1500.slice": 9696, "user.slice": 9696, "/session.slice": 480}, baixo())
(R / "proc/4021").mkdir(); (R / "proc/4021/comm").write_text("reaper\n"); (R / "proc/4021/cgroup").write_text((R / "proc/4020/cgroup").read_text())
q.mandar(frente=True); x = q.ate("jogo", "fim"); y = q.ate("jogo", "fim")
caso("jogo: aberto pela Steam, a proteção vai para o grupo dela", baixo().get("/app.slice/cronos-steam-9.scope") == 9216 and "/app.slice/app-firefox-1.scope" not in baixo(), baixo())
caso("jogo: na frente, pausa os outros programas, e só eles", x["ativo"] and frios(g) == (TODOS - {"discord"}) | {"launcher"}, (x, frios(g)))
caso("jogo: a memória dos pausados vai para a zram", "swappiness=200" in (g["navegador"] / "memory.reclaim").read_text() and not (g["steam"] / "memory.reclaim").read_text() and y["ativo"], y)
z, _ = pedir(op="swap", uso=10); caso("jogo: os outros ajustes continuam funcionando", z["ok"], z)
z = Pedido({"op": "jogo"}, uid=1500).acabar(); caso("jogo: um por vez", not z["ok"] and "Já há um jogo" in z["x"] and ativas() == SEGURAS, z)
aj("jogo-desfazer"); caso("jogo: o fim de outro pedido não desfaz o deste", ativas() == SEGURAS and "navegador" in frios(g), ativas())
q.mandar(frente=False); x = q.ate("jogo", "fim"); caso("jogo: saiu dele, os programas voltam a andar", not x["ativo"] and not frios(g) and ativas() == SEGURAS, (x, frios(g)))
q.mandar(frente=True, manter=[4001, 4010]); q.ate("jogo"); caso("jogo: a lista do que manter pode mudar no meio", "navegador" not in frios(g) and "dentro" in frios(g), frios(g))
q.mandar(cancelar=True); x = q.acabar(); caso("jogo: acabou, tudo volta", x["ok"] and normal(g), (x, ativas(), frios(g)))
g = montar_jogo(); q = Pedido({"op": "jogo"}); q.ate("jogo"); q.mandar(frente=True); q.ate("jogo"); 
q.s.close(); q.p.wait(30); caso("jogo: o launcher travou ou fechou, tudo volta", normal(g), (ativas(), frios(g)))
g = montar_jogo(); q = Pedido({"op": "jogo"}, uid=1500); q.ate("jogo"); q.mandar(frente=True); q.ate("jogo"); (R / "proc/sys/vm/compaction_proactiveness").write_text("35"); q.p.kill(); q.p.wait(30)
caso("jogo: derrubado à força, deixa anotado o que fez", "navegador" in frios(g) and (R / "run/cronos/jogo.json").exists())
aj("jogo-desfazer"); caso("jogo: e o systemd devolve tudo, sem mexer no que outro mudou", ativas() == UNIDADES and not frios(g) and ler("proc/sys/vm/compaction_proactiveness") == "35" and ler("sys/kernel/mm/ksm/run") == "1", (ativas(), frios(g)))
g = montar_jogo(); q = Pedido({"op": "jogo"}, uid=1500); q.ate("jogo"); q.mandar(frente=True); q.ate("jogo"); q.p.send_signal(signal.SIGTERM); q.p.wait(30); caso("jogo: o PC está desligando, devolve antes de sair", normal(g), (ativas(), frios(g)))
g = montar_jogo(); (R / "fila").write_text("HP-1 fulano 1024\n"); q = Pedido({"op": "jogo"}, uid=1500); q.ate("jogo"); caso("jogo: com algo imprimindo, a impressora fica", {"cups.service", "cups.socket"} <= ativas(), ativas()); q.mandar(cancelar=True); q.acabar()
g = montar_jogo(); (R / "proc/swaps").write_text("Filename Type\n/dev/sda2 partition 8000000 0 -2\n"); q = Pedido({"op": "jogo"}, uid=1500); q.ate("jogo"); q.mandar(frente=True); q.ate("jogo"); time.sleep(.3)
caso("jogo: sem zram, não escreve a memória no disco", "navegador" in frios(g) and not (g["navegador"] / "memory.reclaim").read_text()); q.mandar(cancelar=True); q.acabar()
for nome, ruim in {"texto": ["1"], "negativo": [-1], "número no lugar da lista": 5, "verdadeiro": [True], "lista enorme": list(range(1, 5000))}.items():
    x = Pedido({"op": "jogo", "manter": ruim}).acabar(); caso(f"jogo: recusa {nome}", not x["ok"] and ativas() == UNIDADES, x)

# ---- Swap ----
montar("quiet systemd.zram=0", "Y")
x, q = pedir(op="swap", arquivo=8, zram=25, uso=150)
caso("swap: tudo aplicado e salvo", x["ok"] and salvo()["swap"] == {"arquivo": 8, "zram": 25, "uso": 150} and "150" in ler("proc/sys/vm/swappiness") and "/dev/zram0" in ler("proc/swaps") and "8 GB" in x["x"], (x, q.linhas))
caso("swap: diz o andamento", [l["x"] for l in q.linhas if l["t"] == "andamento"] == ["Arquivo de swap", "Memória compactada", "Quando usar a swap"], q.linhas)
caso("fica anotado no diário do sistema", "usuário 0" in q.diario and '"zram": 25' in q.diario, q.diario)
montar(); shutil.rmtree(R / "etc/sysctl.d"); (R / "etc/sysctl.d").write_text("")
x, _ = pedir(op="swap", zram=25, uso=150); caso("swap: uma parte falha, a outra fica e é salva", not x["ok"] and x["x"].startswith("Aplicado: memória compactada em 25%") and "Faltou" in x["x"] and salvo()["swap"] == {"zram": 25}, x)

# Compactação da memória
usada = lambda: ler("sys/block/zram0/comp_algorithm").strip(); DROP = "etc/systemd/zram-generator.conf.d/90-cronos.conf"
montar(); x, _ = pedir(op="swap", zram=50, compressao="lz4"); caso("zram: já nasce com a compactação escolhida", x["ok"] and usada() == "lzo [lz4] zstd" and salvo()["swap"] == {"zram": 50, "compressao": "lz4"}, (x, usada()))
x, _ = pedir(op="swap", compressao="zstd"); caso("zram: troca sem perder o tamanho", x["ok"] and usada() == "lzo lz4 [zstd]" and "# porcento 50" in ler("etc/systemd/system/cronos-zram.service") and "/dev/zram0" in ler("proc/swaps"), (x, usada()))
(R / "recusa").write_text("lz4"); x, _ = pedir(op="swap", compressao="lz4"); caso("zram: se o sistema recusa, a anterior volta", not x["ok"] and "A anterior voltou" in x["x"] and "/dev/zram0" in ler("proc/swaps") and "zstd" in ler(DROP) and salvo()["swap"]["compressao"] == "zstd", x)
(R / "proc/swaps").write_text("Filename Type Size Used Priority\n/dev/zram0 partition 16000000 11000000 100\n"); (R / "recusa").unlink()
x, _ = pedir(op="swap", compressao="lz4"); caso("zram: não troca se o que está guardado não couber", not x["ok"] and "não cabem" in x["x"] and "zstd" in ler(DROP), x)
(R / "run/cronos").mkdir(parents=True, exist_ok=True); (R / "run/cronos/jogo.json").write_text("{}"); x, _ = pedir(op="swap", compressao="lz4"); caso("zram: não troca com um jogo aberto", not x["ok"] and "jogo aberto" in x["x"], x)
# A do sistema, como no CronOS: feita pelo zram-generator, com lz4
montar(); (R / "usr/lib/systemd/system-generators").mkdir(parents=True); programa(R / "usr/lib/systemd/system-generators/zram-generator", "#!/bin/sh\n"); (R / "usr/lib/systemd/zram-generator.conf.d").mkdir(); (R / "usr/lib/systemd/zram-generator.conf.d/50-cronos.conf").write_text("[zram0]\ncompression-algorithm = lz4\n")
(R / "proc/swaps").write_text("Filename Type Size Used Priority\n/dev/zram0 partition 16000000 5000 100\n"); (R / "sys/block/zram0").mkdir(parents=True); (R / "sys/block/zram0/comp_algorithm").write_text("lzo [lz4] zstd\n")
x, _ = pedir(op="swap", compressao="zstd"); caso("zram do sistema: troca só a compactação", x["ok"] and usada() == "lzo lz4 [zstd]" and not (R / "etc/systemd/zram-generator.conf").exists() and "zstd" in ler(DROP), (x, usada()))
for ruim in ("lzo", "lz4; id", 1): x = Pedido({"op": "swap", "compressao": ruim}).acabar(); caso(f"zram: recusa {ruim!r}", not x["ok"] and x["codigo"] == "invalido" if "codigo" in x else not x["ok"], x)

# ---- Temperatura ----
import importlib.util
def carregar(n):
    e = importlib.util.spec_from_file_location(n, FONTE / f"servico/{n}.py"); m = importlib.util.module_from_spec(e); sys.dont_write_bytecode = True; e.loader.exec_module(m); return m
Tp = carregar("temperatura")
def calor(f, limite=85, ate=900):
    v, r = Tp.Vigia(limite), []
    for a in range(0, ate, 2):
        for x in v.passo(a, f(a)):
            r.append((a, x))
            if x == "desligar": return r
    return r
caso("calor: sempre acima, desliga em 4 minutos, com o clock reduzido antes", calor(lambda a: 90) == [(10, "alertar"), (120, "reduzir"), (120, "avisar"), (240, "desligar")], calor(lambda a: 90))
caso("calor: um pico rápido não é nada", calor(lambda a: 95 if a % 60 < 6 else 78) == [], calor(lambda a: 95 if a % 60 < 6 else 78))
x = [n for _, n in calor(lambda a: 88 if a // 4 % 2 else 84)]; caso("calor: oscilando em volta do limite, vale a média", x == ["alertar", "reduzir", "avisar", "desligar"], x)
x = calor(lambda a: 90 if a < 60 else 70); caso("calor: esfriou no alerta, passou", [n for _, n in x] == ["alertar", "aliviou"], x)
x = calor(lambda a: 90 if a < 150 else 78); caso("calor: reduzir o clock resolveu, e ele volta depois", [n for _, n in x] == ["alertar", "reduzir", "avisar", "aliviou", "voltar"] and x[-1][0] >= 210, x)
x = calor(lambda a: 90 if a < 150 else 84); caso("calor: ficou logo abaixo, não desliga nem devolve o clock", [n for _, n in x] == ["alertar", "reduzir", "avisar", "aliviou"], x)
x = calor(lambda a: 90 if a < 150 or a > 400 else 84); caso("calor: subiu de novo, a contagem recomeça", [n for _, n in x][-2:] == ["avisar", "desligar"] and x[-1][0] > 500, x)
montar(); x, _ = pedir(op="temperatura", ligada=True, limite=90); caso("calor: liga e guarda o limite", x["ok"] and json.loads(ler("etc/cronos/temperatura.json")) == {"ligada": True, "limite": 90} and "restart cronos-temperatura" in ler("systemctl.log"), x)
x, _ = pedir(op="temperatura", ligada=False); caso("calor: desliga sem esquecer o limite", x["ok"] and json.loads(ler("etc/cronos/temperatura.json")) == {"ligada": False, "limite": 90} and "stop cronos-temperatura" in ler("systemctl.log"), x)
for ruim in (79, 96, "85", True): x = Pedido({"op": "temperatura", "ligada": True, "limite": ruim}).acabar(); caso(f"calor: recusa limite {ruim!r}", not x["ok"], x)
# O programa inteiro, com um sensor de mentira
montar(); (R / "etc/cronos/temperatura.json").write_text('{"ligada": true, "limite": 85}'); (R / "sys/class/hwmon/hwmon0/temp1_input").write_text("91000"); (R / "sys/class/hwmon/hwmon1/temp1_input").write_text("200000")
p = subprocess.Popen([sys.executable, "-I", "-B", str(P / "temperatura.py")], env=AMB, stdout=subprocess.PIPE, text=True); time.sleep(14); e = json.loads(ler("run/cronos/temperatura.json"))
caso("calor: mede, ignora sensor com defeito e conta para o launcher", e["fase"] == "alerta" and e["graus"] == 91 and e["quem"] == "CPU", e); p.terminate(); p.wait(10); caso("calor: ao parar, não deixa aviso para trás", not (R / "run/cronos/temperatura.json").exists())

# ---- Instalar e atualizar ----
S = carregar("sistema")
nvme = {"name": "nvme0n1", "path": "/dev/nvme0n1", "type": "disk", "size": 128 * 10**9, "model": "KINGSTON ", "tran": "nvme", "rm": False, "ro": False, "fstype": None, "children": [{"path": "/dev/nvme0n1p1", "type": "part", "label": None, "partlabel": "EFI", "partuuid": "AA"}, {"path": "/dev/nvme0n1p3", "type": "part", "label": "fedora", "partuuid": "BB"}]}
usb = nvme | {"path": "/dev/sda", "tran": "usb", "model": "T7"}; pequeno = nvme | {"path": "/dev/sdb", "tran": "sata", "size": 16 * 10**9}; igual = nvme | {"path": "/dev/sdc", "tran": "sata", "children": []}
l = {x["disco"]: x for x in S.discos([nvme, usb, pequeno, igual, {"path": "/dev/zram0", "type": "disk", "size": 9}, {"path": "/dev/loop0", "type": "loop", "size": 9}], {"/dev/sdc"})}
caso("instalar: lista os discos, e diz o que há neles", set(l) == {"/dev/nvme0n1", "/dev/sda", "/dev/sdb", "/dev/sdc"} and l["/dev/nvme0n1"]["nomes"] == ["EFI", "fedora"] and not l["/dev/nvme0n1"]["impede"] and not l["/dev/nvme0n1"]["vazio"], l)
caso("instalar: o SSD externo, o da ISO e os pequenos ficam travados", all(l[x]["impede"] for x in ("/dev/sda", "/dev/sdb", "/dev/sdc")) and "ISO" not in l["/dev/sda"]["impede"], l)
caso("instalar: percebe se o disco foi trocado", S.marca(nvme) != S.marca(nvme | {"children": []}) != S.marca(nvme | {"size": 1}))
caso("instalar: nomes das partições", S.parte("/dev/nvme0n1", 2) == "/dev/nvme0n1p2" and S.parte("/dev/sda", 1) == "/dev/sda1")
montar(); bom = {"op": "instalar", "disco": "/dev/nvme0n1", "marca": "a" * 16, "idioma": "pt_BR", "teclado": "br", "fuso": "America/Sao_Paulo", "usuario": "fulano", "nome": "Fulano", "senha": "segredo1", "restaurar": False}
x, q = pedir(**bom); caso("instalar: fora da ISO, não faz nada", not x["ok"] and "já está instalado" in x["x"], x); caso("instalar: a senha não vai para o diário", "segredo1" not in q.diario and "(escondida)" in q.diario, q.diario)
for k, ruim in {"disco": "/dev/sda1", "marca": "x", "idioma": "xx", "teclado": "zz", "fuso": "../../etc/passwd", "usuario": "root", "nome": "a:b", "senha": "a\nb", "restaurar": 1}.items(): x = Pedido(bom | {k: ruim}).acabar(); caso(f"instalar: recusa {k} {ruim!r}", not x["ok"] and k in x["x"], x)
iso = (FONTE.parent.parent / "cronos-iso/perfil/efiboot/loader/entries")
if iso.is_dir():
    for arq, nome in (("01-cronos.conf", "linux-cachyos-bc250"), ("02-reserva.conf", "linux-cachyos-lts")):
        o = [w for w in re.search(r"^options\s+(.*)$", (iso / arq).read_text(), re.M)[1].split() if not w.startswith(("archiso", "cow_"))]; caso(f"instalado, o {nome} liga com as mesmas opções da ISO", o == S.KERNELS[nome][2].split(), (o, S.KERNELS[nome][2]))
caso("atualizar: as versões conferidas estão certas", len(S.fixos()) > 5 and all(len(x[3]) == 64 for x in S.fixos()), S.fixos()[:2])
x = Pedido({"op": "protecoes", "ligadas": False}).acabar(); caso("proteções da CPU: desligar sem a senha é recusado", not x["ok"] and "Senha" in x["x"] and not salvo(), x)
x = Pedido({"op": "protecoes", "ligadas": False, "senha": "errada"}).acabar(); caso("proteções da CPU: com a senha errada também", not x["ok"] and not salvo(), x)

with tempfile.TemporaryDirectory() as v:
    v = pathlib.Path(v); (v / "img_dev/cronos-iso/copia").mkdir(parents=True); S.VIVO, S.cmdline = v, lambda: ["img_loop=/cronos-iso/CronOS-1.0.iso"]
    j = lambda **m: json.dumps({"usuario": "jogador1", "ssd": {"uuid": "1234-ABCD", "fs": "exfat", "pasta": "/run/media/system/Games"} | m})
    caso("instalar: sem nada anotado, não inventa o endereço do SSD", S.do_ssd() == {})
    (v / "img_dev/cronos-iso/ssd.json").write_text(j()); r = S.do_ssd()
    caso("instalar: sem cópia, o SSD continua no mesmo endereço", r == {"ssd": {"uuid": "1234-ABCD", "fs": "exfat", "pasta": "/run/media/system/Games"}, "usuario": "jogador1"} and S.copia() == {}, r)
    for ruim in ({"pasta": "/etc"}, {"pasta": "/run/media/../../etc"}, {"uuid": "x y"}, {"fs": "ext4,suid"}, {"pasta": "/run/media/a\nb"}):
        (v / "img_dev/cronos-iso/ssd.json").write_text(j(**ruim)); caso(f"instalar: recusa SSD com {ruim}", S.do_ssd() == {}, S.do_ssd())
    (v / "img_dev/cronos-iso/copia/copia.json").write_text(j()); caso("instalar: o endereço da cópia serve de reserva", S.do_ssd().get("usuario") == "jogador1")

# ---- CPU ----
montar(); q = Pedido({"op": "cpu-testar", "mhz": 3800, "mv": 1275, "graus": 85}); x = q.ate("pergunta", "fim")
caso("CPU: testa, mostra andamento e pergunta", x["t"] == "pergunta" and x["tipo"] == "cpu" and x["mhz"] == 3800 and any(l["t"] == "andamento" and 0 < l["pct"] <= 100 for l in q.linhas) and placa()["mhz"] == 3800, (x, q.linhas))
y, _ = pedir(op="swap", uso=10); caso("um pedido de cada vez", not y["ok"] and "em andamento" in y["x"], y)
q.mandar(responder=True); x = q.acabar()
caso("CPU: manter salva e liga com o PC", x["ok"] and {k: salvo()["cpu"][k] for k in ("mhz", "mv", "graus", "teste", "carga")} == {"mhz": 3800, "mv": 1275, "graus": 85, "teste": 2, "carga": "normal"} and "frequency = 3800" in ler("etc/bc250-smu-oc.conf") and (R / "ligados/bc250-smu-oc.service").exists() and json.loads(ler("run/cronos/cpu.json"))["mhz"] == 3800, (x, salvo()))
for i in range(4):
    for n, v in (("scaling_governor", "powersave"), ("scaling_min_freq", "1400000"), ("scaling_max_freq", "3500000")): (d := R / f"sys/devices/system/cpu/cpu{i}/cpufreq").mkdir(parents=True, exist_ok=True); (d / n).write_text(v)
freq = lambda n: {ler(f"sys/devices/system/cpu/cpu{i}/cpufreq/{n}") for i in range(4)}
q = Pedido({"op": "cpu-testar", "mhz": 3600, "mv": 1275, "graus": 90, "minutos": 5, "carga": "maxima"}); q.ate("andamento"); usada = "maxima" if len(sys.argv) > 1 else ler("carga.log").split()[-1]; g = freq("scaling_governor"), freq("scaling_min_freq"); x = q.ate("pergunta", "fim")
caso("CPU: usa a carga escolhida", usada == "maxima", usada)
caso("CPU: no teste, todos os núcleos pedem o máximo", g == ({"performance"}, {"3500000"}), g)
caso("CPU: fica o tempo escolhido no clock final", x["t"] == "pergunta" and x["duracao"] == 5 and sum("Faltam" in l.get("x", "") for l in q.linhas) >= 20 and any("8 núcleos a 3600 MHz" in l.get("x", "") for l in q.linhas), (x, q.linhas[-3:]))
caso("CPU: depois do teste, o sistema volta a economizar", freq("scaling_governor") == {"powersave"} and freq("scaling_min_freq") == {"1400000"}, freq("scaling_governor"))
q.mandar(responder=False); q.acabar()
(R / "modelo.json").write_text(json.dumps({"preguica": 2}))
q = Pedido({"op": "cpu-testar", "mhz": 3700, "mv": 1275, "graus": 90}); x = q.ate("pergunta", "fim"); q.s.close(); q.p.wait(30)
caso("CPU: um núcleo que não acompanha é apontado", any("núcleo 3 caiu para 3600" in l.get("x", "") for l in q.linhas) and placa()["mhz"] == 3800, (x, q.linhas[-6:]))
(R / "vezes").unlink(); (R / "modelo.json").write_text(json.dumps({"preguica": 5, "depois": 150})); x, l = pedir(op="cpu-testar", mhz=3800, mv=1275, graus=90, minutos=15)
caso("CPU: falhar no teste longo não salva nada", not x["ok"] and "não no teste de 15 min" in x["x"] and "núcleo 6" in x["x"] and placa()["mhz"] == 3800 and salvo()["cpu"]["mhz"] == 3800, (x, l.linhas[-4:]))
(R / "modelo.json").unlink()
q = Pedido({"op": "cpu-testar", "mhz": 4000, "mv": 1275, "graus": 90}); q.ate("pergunta"); q.mandar(responder=False); x = q.acabar()
caso("CPU: desfazer volta ao salvo", not x["ok"] and placa()["mhz"] == 3800 and salvo()["cpu"]["mhz"] == 3800, (x, placa()))
q = Pedido({"op": "cpu-testar", "mhz": 4000, "mv": 1275, "graus": 90}); q.ate("andamento"); q.mandar(cancelar=True); x = q.acabar()
caso("CPU: cancelar no meio volta ao salvo", not x["ok"] and "Cancelado" in x["x"] and placa()["mhz"] == 3800, (x, placa()))
q = Pedido({"op": "cpu-testar", "mhz": 4000, "mv": 1275, "graus": 90}); q.ate("pergunta"); q.s.close(); q.p.wait(30)
caso("CPU: o launcher caiu na pergunta: volta ao salvo", placa()["mhz"] == 3800, placa())
q = Pedido({"op": "cpu-testar", "mhz": 4000, "mv": 1275, "graus": 90}); q.ate("andamento"); q.s.close(); q.p.wait(30)
caso("CPU: o launcher caiu no meio do teste: volta ao salvo", placa()["mhz"] == 3800, placa())
q = Pedido({"op": "cpu-testar", "mhz": 4000, "mv": 1275, "graus": 90}); q.ate("pergunta")
for pid in [q.p.pid, *map(int, subprocess.run(["pgrep", "-f", f"{P}/cpu.py"], capture_output=True, text=True).stdout.split())]: os.kill(pid, signal.SIGTERM)
q.p.wait(30); time.sleep(.5); caso("CPU: o PC foi desligado no meio: volta antes de sair", placa()["mhz"] == 3800, placa())
cpu = lambda *a: subprocess.run([sys.executable, "-I", "-B", str(R / "usr/local/lib/cronos-cpu/cpu.py"), *a], env=AMB, capture_output=True, text=True)
os.remove(R / "placa.json"); (R / "proc/sys/kernel/random/boot_id").write_text("boot-B"); cpu("ligar")
caso("CPU: depois de cair, não aplica sozinho, mas não esquece", placa()["mhz"] == 3500 and (R / "var/lib/cronos-cpu/suspenso").exists() and salvo()["cpu"]["mhz"] == 3800 and "3800" in ler("etc/bc250-smu-oc.conf"), placa())
cpu("ligar"); caso("CPU: continua à espera", placa()["mhz"] == 3500)
x, _ = pedir(op="cpu-reaplicar"); caso("CPU: aplicar de novo resolve", x["ok"] and placa()["mhz"] == 3800 and not (R / "var/lib/cronos-cpu/suspenso").exists(), x)
cpu("desligar"); os.remove(R / "placa.json"); (R / "proc/sys/kernel/random/boot_id").write_text("boot-C"); cpu("ligar"); caso("CPU: desligou direito, liga com o clock salvo", placa()["mhz"] == 3800 and json.loads(ler("run/cronos/cpu.json")) == {"boot": "boot-C", "mhz": 3800, "mv": 0}, placa())
x, _ = pedir(op="cpu-fabrica"); caso("CPU: fábrica apaga o salvo", x["ok"] and placa()["mhz"] == 3500 and "cpu" not in salvo() and not (R / "etc/bc250-smu-oc.conf").exists(), x)

x, _ = pedir(op="cpu-testar", mhz=3600, mv=1275, graus=90, carga="; id"); caso("CPU: recusa uma carga que não existe", not x["ok"] and "carga" in x["x"], x)

# ---- CUs ----
montar(); q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); x = q.ate("pergunta", "fim")
caso("CUs: 40 ligadas e pergunta se é para sempre", x["t"] == "pergunta" and x["cus"] == 40 and vivo() == [31] * 4, (x, q.linhas))
q.mandar(responder=True); x = q.acabar(); caso("CUs: sempre", x["ok"] and salvo()["cus"] == 40 and "0x1f,0x1f,0x1f,0x1f" in ler("etc/bc250-cu-live-manager.conf") and (R / "etc/systemd/system/bc250-cu-live-manager.service").exists(), x)
caso("CUs: deixa a tabela para o Control Center", "40/40" in ler("run/cronos/cu-tabela.txt"))
(R / "vivo.json").write_text(json.dumps({"m": [7] * 4, "d": [7] * 4})); os.remove(R / "etc/systemd/system/bc250-cu-live-manager.service")
x, _ = pedir(op="cu-reaplicar"); caso("CUs: não ligaram com o PC, aplicar de novo resolve", x["ok"] and vivo() == [31] * 4 and (R / "etc/systemd/system/bc250-cu-live-manager.service").exists(), x)
q = Pedido({"op": "cu-testar", "cus_": 28, "segundos": 10}); q.ate("andamento"); q.mandar(cancelar=True); x = q.acabar(); caso("CUs: cancelar volta às 40 salvas, e não às 24", vivo() == [31] * 4 and "Cancelado" in x["x"], (x, vivo()))
x, _ = pedir(op="cu-fabrica"); caso("CUs: fábrica", x["ok"] and vivo() == [7] * 4 and "cus" not in salvo(), x)
montar(ruins=["0.1.4"]); q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=False); y = q.acabar()
caso("CUs: acha o par ruim e fica com 38 até reiniciar", x.get("cus") == 38 and y["ok"] and "até você reiniciar" in y["x"] and vivo() == [31, 15, 31, 31] and "cus" not in salvo(), (x, y))
q = Pedido({"op": "cu-testar", "cus_": 38, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=True); y = q.acabar(); caso("CUs: na próxima, pula o par ruim", x.get("cus") == 38 and salvo()["cus"] == 38, (x, y))

montar(); F = R / "var/lib/bc250-control-center/bc250-cu-live-manager"; shutil.move(F, R / "origem"); nossa = R / "var/lib/cronos/cu/bc250-cu-live-manager"
x, _ = pedir(op="cu-ler"); caso("CUs: só olhar não baixa nada", not x["ok"] and "ainda não foi baixado" in x["x"] and not nossa.exists(), x)
AMB["CRONOS_CU_ORIGEM"] = f"file://{R}/origem"; x, _ = pedir(op="cu-testar", cus_=40, segundos=10)
caso("CUs: programa diferente do conferido é recusado", not x["ok"] and "veio diferente" in x["x"] and not nossa.exists() and vivo() == [7] * 4, x)
t = (P / "cu.py").read_text(); i = t.index('SOMA = "') + 8; (P / "cu.py").write_text(t[:i] + __import__("hashlib").sha256((R / "origem").read_bytes()).hexdigest() + t[i + 64:])
q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=True); y = q.acabar()
caso("CUs: sem o Control Center, baixa uma vez e desbloqueia", x.get("cus") == 40 and y["ok"] and salvo()["cus"] == 40 and nossa.stat().st_mode & 0o777 == 0o755 and (nossa.parent / "registros.py").exists(), (x, y))
os.remove(R / "origem"); x, _ = pedir(op="cu-fabrica"); caso("CUs: depois disso não precisa de internet", x["ok"] and vivo() == [7] * 4, x); del AMB["CRONOS_CU_ORIGEM"]

# A prova: a velocidade com as de fábrica e com as outras
montar(); q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=False); y = q.acabar(); e = json.loads(ler("var/lib/cronos/cu.json"))
caso("CUs: mede a velocidade antes e depois", x["ganho"] == 1.67 and x["rendeu"] and e["ganho"] == 1.67 and e["fabrica"] == [7] * 4 and any("1,67 vez" in l.get("x", "") for l in q.linhas), (x, e, q.linhas))
(R / "sem-ganho").write_text(""); q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=False); q.acabar(); (R / "sem-ganho").unlink()
caso("CUs: ligadas sem ganho, diz a verdade", x["ganho"] == 1 and not x["rendeu"] and x["cus"] == 40, x)
# No CronOS instalado, quem liga é o kernel, antes de o driver contar
def cronos():
    montar(); (R / "etc/cronos/instalado").write_text("{}"); (R / "sys/module/amdgpu/parameters").mkdir(parents=True); (R / "sys/module/amdgpu/parameters/bc250_cc_wgp_mask").write_text("(null)\n")
    for n, k in (("7.4", "linux-cachyos-bc250"), ("6.18", "linux-cachyos-lts")): d = R / "usr/lib/modules" / n; d.mkdir(parents=True); (d / "pkgbase").write_text(k + "\n"); (d / "vmlinuz").write_text("x")
    programa(B / "findmnt", "#!/bin/sh\necho 'abcd-1234 /@'\n")
linha = lambda a: next(l for l in ler(f"boot/loader/entries/{a}.conf").splitlines() if l.startswith("options"))
cronos(); q = Pedido({"op": "cu-testar", "cus_": 38, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=True); y = q.acabar()
caso("CUs no CronOS: salva na opção de início", y["ok"] and linha("cronos").endswith(" amdgpu.bc250_cc_wgp_mask=0x1f,0x1f,0x1f,0x0f") and "wgp_mask" not in linha("cronos-reserva") and salvo()["cus"] == 38 and salvo()["cusKernel"] == [31, 31, 31, 15] and not (R / "etc/systemd/system/bc250-cu-live-manager.service").exists() and "LACT" in y["x"], (y, salvo()))
z = json.loads(ler("etc/cronos/desempenho.json")); S.RAIZ = R; caso("CUs no CronOS: a versão anterior liga com as de fábrica", "wgp_mask" in S.opcoes("linux-cachyos-bc250", "u") and "wgp_mask" not in S.opcoes("linux-cachyos-bc250", "u", "@anterior") + S.opcoes("linux-cachyos-lts", "u"))
for ruim in ([31, 31, 31], [31, 31, 31, 99], ["1f", 1, 1, 1], "x", [0, 0, 0, 0], [True, 31, 31, 31]): (R / "etc/cronos/desempenho.json").write_text(json.dumps(z | {"cusKernel": ruim})); caso(f"CUs no CronOS: {ruim} não vai para o início", "wgp_mask" not in S.opcoes("linux-cachyos-bc250", "u"))
(R / "etc/cronos/desempenho.json").write_text(json.dumps(z))
# Depois de reiniciar: o driver já conta 38. Testar de novo precisa voltar às 24 de verdade para comparar.
(R / "sys/module/amdgpu/parameters/bc250_cc_wgp_mask").write_text("0x1f,0x1f,0x1f,0x0f\n"); (R / "vivo.json").write_text(json.dumps({"m": [31, 31, 31, 15], "d": [31, 31, 31, 15]}))
q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); x = q.ate("pergunta", "fim"); q.mandar(responder=False); q.acabar()
caso("CUs no CronOS: já ligadas pelo kernel, ainda compara com as 24", x["ganho"] == 1.67 and vivo() == [31] * 4 and salvo()["cus"] == 38, (x, vivo()))
(M_ := R / "boot/loader/entries/cronos.conf").write_text("options x\n"); x, _ = pedir(op="cu-reaplicar"); caso("CUs no CronOS: aplicar de novo conserta o início", x["ok"] and vivo() == [31, 31, 31, 15] and "wgp_mask=0x1f,0x1f,0x1f,0x0f" in linha("cronos"), (x, vivo()))
x, _ = pedir(op="cu-fabrica"); caso("CUs no CronOS: fábrica tira do início", x["ok"] and vivo() == [7] * 4 and "wgp_mask" not in linha("cronos") and "cus" not in salvo() and "cusKernel" not in salvo(), (x, salvo()))
cronos(); shutil.rmtree(R / "usr/lib/modules"); q = Pedido({"op": "cu-testar", "cus_": 40, "segundos": 10}); q.ate("pergunta", "fim"); q.mandar(responder=True); y = q.acabar()
caso("CUs no CronOS: sem poder mudar o início, usa o serviço", y["ok"] and salvo()["cus"] == 40 and "cusKernel" not in salvo() and (R / "etc/systemd/system/bc250-cu-live-manager.service").exists(), (y, salvo()))
os.remove(B / "findmnt")

# ---- GPU ----
montar(); x, _ = pedir(op="gpu-perfil", perfil="manual", min=1000, max=2100, temp=80)
caso("GPU: aplica o freio antes do clock, e salva", x["ok"] and ler("busctl.log") == "SetTemperatureThresholds uu 80 72\nSetRange uu 1000 2100\n" and salvo()["gpu"] == {"perfil": "manual", "min": 1000, "max": 2100, "temp": 80}, (x, ler("busctl.log")))
aj("gpu-desligar"); os.remove(R / "busctl.log"); (R / "proc/sys/kernel/random/boot_id").write_text("boot-B"); aj("gpu-ligar"); caso("GPU: vale ao ligar o PC", "1000 2100" in ler("busctl.log"))
os.remove(R / "busctl.log"); (R / "proc/sys/kernel/random/boot_id").write_text("boot-C"); aj("gpu-ligar"); caso("GPU: caiu com overclock: suspende sem esquecer", not ler("busctl.log") and (R / "var/lib/cronos/gpu-suspenso").exists() and salvo()["gpu"]["max"] == 2100)
x, _ = pedir(op="gpu-reaplicar"); caso("GPU: aplicar de novo resolve", x["ok"] and "1000 2100" in ler("busctl.log") and not (R / "var/lib/cronos/gpu-suspenso").exists(), x)
pedir(op="gpu-perfil", perfil="desempenho", min=1000, max=2000, temp=85); os.remove(R / "busctl.log"); (R / "proc/sys/kernel/random/boot_id").write_text("boot-D"); aj("gpu-ligar"); caso("GPU: até 2000 MHz, uma queda de luz não atrapalha", "1000 2000" in ler("busctl.log"))
(R / "governador-mudo").write_text(""); x, _ = pedir(op="gpu-perfil", perfil="manual", min=1000, max=1900, temp=80); caso("GPU: o governador recusou, nada é salvo", not x["ok"] and salvo()["gpu"]["max"] == 2000, x); os.remove(R / "governador-mudo")
x, _ = pedir(op="gpu-perfil", perfil="padrao"); caso("GPU: padrão apaga o salvo", x["ok"] and "gpu" not in salvo(), x)
CFG = "etc/cyan-skillfish-governor-smu/config.toml"; antes = ler(CFG)
PT = [[500, 700], [1500, 900], [2000, 960]]; T_ = {"op": "gpu-tensao", "modo": "pontos", "pontos": PT, "segundos": 10}; vivo_ = lambda: not (R / "run/cronos-bc250/config.toml").exists() and not list((R / "run/systemd").rglob("*.conf"))
gpu_solta = lambda: json.loads(ler("gpu.json")) == {}
q = Pedido(T_); x = q.ate("pergunta", "fim")
caso("tensão: lê, recomenda a lida + 5 e nunca menos do que passou", x["t"] == "pergunta" and [(p["mhz"], p["pedida"], p["passou"], p["lida"], p["recomendada"]) for p in x["pontos"]] == [(500, 700, 700, 692, 700), (1500, 900, 900, 892, 900), (2000, 960, 960, 952, 960)] and not x["minha"] and ler(CFG) == antes and "voltage = 960" in ler("run/cronos-bc250/config.toml") and gpu_solta(), (x, q.linhas[-5:]))
caso("tensão: mostra andamento com a leitura", any("lendo 952 mV" in l.get("x", "") and 0 < l["pct"] < 100 for l in q.linhas if l["t"] == "andamento"), q.linhas)
ordem = [json.loads(l) for l in ler("gpu.log").splitlines()]; f_ = [next(iter(x)) for x in ordem if x]; caso("tensão: subindo, a tensão entra antes da frequência", f_[:2] == ["mv", "mhz"], ordem[:6])
q.mandar(responder=False); x = q.acabar(); caso("tensão: desfazer", not x["ok"] and ler(CFG) == antes and vivo_() and "start cyan-skillfish-governor-smu.service" in ler("systemctl.log"), x)
q = Pedido(T_); q.ate("pergunta"); q.s.close(); q.p.wait(30); caso("tensão: o launcher caiu, volta", ler(CFG) == antes and vivo_())
q = Pedido(T_); q.ate("andamento"); q.mandar(cancelar=True); x = q.acabar(); caso("tensão: cancelar no meio solta a placa", not x["ok"] and "Cancelado" in x["x"] and gpu_solta() and ler(CFG) == antes, x)
# Artefato em 2000 MHz com menos de 975: sobe de 5 em 5 até passar
(R / "precisa.json").write_text('{"2000": 973}'); q = Pedido(T_); x = q.ate("pergunta", "fim"); u = x["pontos"][-1]
caso("tensão: artefato faz subir de 5 em 5", (u["pedida"], u["passou"], u["lida"], u["recomendada"]) == (960, 975, 967, 975) and not x["minha"] and sum("artefato" in l.get("x", "") for l in q.linhas) == 3, (x, q.linhas))
q.mandar(responder=True); x = q.acabar(); caso("tensão: salva a recomendada e guarda o arquivo original", x["ok"] and "frequency = 2000\nvoltage = 975" in ler(CFG) and "fix-metrics = true" in ler(CFG) and ler(CFG + ".antes-do-cronos") == antes and salvo()["tensao"]["pontos"] == [[500, 700], [1500, 900], [2000, 975]] and salvo()["tensao"]["lidas"]["2000"] == 967 and "tabela" not in salvo(), (x, salvo()))
# Um ponto do meio falha no modo "só a máxima": a curva inteira sobe
(R / "precisa.json").write_text('{"1500": 915}'); q = Pedido(T_ | {"modo": "maximo"}); x = q.ate("pergunta", "fim"); r_ = [p["recomendada"] for p in x["pontos"]]; q.mandar(responder=False); q.acabar()
caso("tensão: só a máxima, um ponto do meio levanta a curva", r_[1] >= 915 and r_[2] > 975 and r_[0] == 700 and r_ == sorted(r_), x)
# A placa usa mais do que se pediu: aí a recomendada sobe, e a escolhida também pode ficar
(R / "precisa.json").unlink(); (R / "modelo.json").write_text('{"queda": 7}'); q = Pedido(T_); x = q.ate("pergunta", "fim"); caso("tensão: lida maior que a pedida", [p["recomendada"] for p in x["pontos"]] == [712, 912, 972] and x["minha"], x)
q.mandar(responder="minha"); x = q.acabar(); caso("tensão: manter a que eu escolhi", x["ok"] and "frequency = 2000\nvoltage = 960" in ler(CFG) and salvo()["tensao"]["pontos"] == PT, (x, salvo()))
(R / "modelo.json").write_text('{"queda": 40000}'); q = Pedido(T_); x = q.ate("pergunta", "fim"); q.mandar(responder=False); q.acabar(); (R / "modelo.json").unlink(); caso("tensão: leitura absurda não vira recomendação", [p["recomendada"] for p in x["pontos"]] == [700, 900, 960], x)
m = ler(CFG); (R / "precisa.json").write_text('{"2000": 5000}'); x, _ = pedir(**T_ | {"pontos": [[500, 700], [2000, 1115]]}); caso("tensão: no limite, desiste sem salvar", not x["ok"] and "1125 mV" in x["x"] and ler(CFG) == m, x)
(R / "precisa.json").write_text('{"2000": 5000, "codigo": 3}'); x, _ = pedir(**T_); caso("tensão: depois de três travadas, desiste", not x["ok"] and "travou 3 vezes" in x["x"] and ler(CFG) == m and gpu_solta(), x); (R / "precisa.json").unlink()
(R / "sys/class/hwmon/hwmon1/temp1_input").write_text("93000"); x, _ = pedir(**T_); caso("tensão: para no calor", not x["ok"] and "93 graus" in x["x"] and gpu_solta(), x); (R / "sys/class/hwmon/hwmon1/temp1_input").write_text("70000")
(R / "run/cronos/jogo.json").write_text("{}"); x, _ = pedir(**T_); caso("tensão: com um jogo aberto, não testa", not x["ok"] and "jogo aberto" in x["x"], x); (R / "run/cronos/jogo.json").unlink()
(R / "governador-quebrado").write_text(""); q = Pedido(T_ | {"pontos": [[500, 700], [1500, 905], [2000, 960]]}); x = q.ate("pergunta", "fim"); caso("tensão: o governador não aceitou", x["t"] == "fim" and not x["ok"] and "ponto invalido" in x["x"] and ler(CFG) == m and vivo_(), x)
(R / "governador-quebrado").unlink(); x, _ = pedir(op="gpu-tensao-padrao"); caso("tensão: voltar à padrão", x["ok"] and ler(CFG).count("[[safe-points]]") == 8 and "frequency = 2000\nvoltage = 960" in ler(CFG) and "tensao" not in salvo(), x)
(R / "tem-correcao").unlink(missing_ok=True); m = ler(CFG); x, _ = pedir(op="gpu-clock"); caso("clock: sem a correção, deixa como estava", not x["ok"] and ler(CFG) == m, x)
(R / "tem-correcao").write_text(""); x, _ = pedir(op="gpu-clock"); caso("clock: corrigido", x["ok"] and ler(CFG).count("fix-freq") == 1 and "fix-freq = true" in ler(CFG), x)

# ---- Instalação ----
D = T / "origem"; shutil.rmtree(D, ignore_errors=True); shutil.copytree(P, D); [shutil.copy(FONTE / "servico" / x, D) for x in ("instalar.sh", "papel.jpg", "papel.js")]
velho = T / "estado.json"; velho.write_text(json.dumps({"pares": {"0.1.4": "ruim", "../x": "ruim", "1.1.3": "outra"}, "aprovadas": [31, 15, 31, 31], "extra": "x"}))
inst = lambda *a: subprocess.run(["bash", str(D / "instalar.sh"), *a], env={**AMB, "BASH_ENV": str(T / "env")}, capture_output=True, text=True)
(T / "env").write_text(f"systemctl() {{ {B}/systemctl \"$@\"; }}\n")
x = inst("1500", str(velho)); L = R / "usr/local/libexec/cronos"
caso("instala, e só o administrador pode mudar", x.returncode == 0 and (L / "versao").read_text() == "11\n" and all(f.stat().st_uid == 0 and not f.stat().st_mode & 0o022 for f in [L, *L.rglob("*")]), x.stdout + x.stderr)
M = R / "boot/loader/entries"; M.mkdir(parents=True, exist_ok=True); CM = R / "proc/cmdline"; cm0 = CM.read_text() if CM.exists() else None; CM.parent.mkdir(exist_ok=True)
def boot(cmd):
    for a in ("cronos", "cronos-reserva", "recuperacao"): (M / f"{a}.conf").write_text("title x\noptions  root=UUID=x rw iommu=off usbcore.quirks=a quiet\n")
    CM.write_text(cmd); r = inst("1500"); return r.returncode, [" amd_iommu=off usb" in (M / f"{a}.conf").read_text() for a in ("cronos", "cronos-reserva", "recuperacao")]
x = boot("iommu=off"); caso("boot: em outra distro, não mexe", x == (0, [False] * 3), x)
caso("papel de parede: em outra distro, não mexe", not (R / "usr/share/wallpapers/CronOS").exists())
OS = R / "etc/os-release"; osr = lambda v: OS.write_text(f'NAME="CronOS"\nPRETTY_NAME="CronOS {v}"\nID=cronos\nVERSION_ID={v}\nBUILD_ID=rolling\n')
osr("1.0"); (R / "etc/cronos/instalado").write_text("{}"); x = boot("iommu=off"); W = R / "usr/share/wallpapers/CronOS"
caso("CronOS 1.1: papel de parede e versão", json.loads((W / "metadata.json").read_text())["KPlugin"]["Id"] == "CronOS" and (W / "contents/images/3840x2160.jpg").stat().st_size > 5e5 and "CronOS/" in ler("usr/share/plasma/shells/org.kde.plasma.desktop/contents/updates/cronos-papel.js") and OS.read_text() == 'NAME="CronOS"\nPRETTY_NAME="CronOS 1.1"\nID=cronos\nVERSION_ID=1.1\nBUILD_ID=rolling\n', OS.read_text())
osr("2.0"); inst("1500"); caso("CronOS 1.1: nunca volta a versão", "VERSION_ID=2.0" in OS.read_text()); OS.unlink()
x = boot("iommu=off"); caso("boot: corrige só a opção principal, e deixa por onde voltar", x == (0, [True, False, False]), x)
x = boot("rw amd_iommu=off"); caso("boot: já ligou com a correção, corrige as outras", x == (0, [True] * 3), x)
antes_ = (M / "cronos.conf").read_text(); inst("1500"); caso("boot: de novo, não muda nada", (M / "cronos.conf").read_text() == antes_ and len(list(M.iterdir())) == 3)
(R / "etc/cronos/instalado").unlink(); CM.write_text(cm0 or "")
caso("autoriza uma vez cada usuário", (inst("1500"), inst("1600"))[1].returncode == 0 and ler("etc/cronos/permitidos") == "1500\n1600\n", ler("etc/cronos/permitidos"))
caso("traz só o que é válido dos testes antigos", json.loads(ler("var/lib/cronos/cu.json"))["pares"] == {"0.1.4": "ruim"} and json.loads(ler("var/lib/cronos/cu.json"))["aprovadas"] == [31, 15, 31, 31], ler("var/lib/cronos/cu.json"))
caso("recusa um usuário inválido", inst("0").returncode and inst("1500; id").returncode and inst().returncode)
u = R / "etc/systemd/system"; v = subprocess.run(["systemd-analyze", "verify", str(u / "cronos-ajudante.socket"), str(u / "cronos-ajudante@.service"), str(u / "cronos-gpu.service")], capture_output=True, text=True).stderr if shutil.which("systemd-analyze") else ""
caso("as unidades do systemd são válidas", not [l for l in v.splitlines() if "cronos" in l and "not executable" not in l and "No such file" not in l and "not found" not in l], v)
(R / "etc/cronos/desempenho.json").write_text('{"cus": 40}')
for f in L.iterdir():      # o serviço instalado também sabe se remover, a pedido do launcher
    if f.is_file() and f.name != "versao": shutil.copy(f, P)
AMB["BASH_ENV"] = str(T / "env"); x, _ = pedir(op="remover"); caso("remove pelo launcher, sem desfazer os ajustes", x["ok"] and not L.exists() and salvo() == {"cus": 40}, x)
inst("1500"); caso("remove", inst("remover").returncode == 0 and not L.exists() and not list(u.glob("cronos-*")) and not (R / "etc/cronos/permitidos").exists())
print(f"{certos} certos, {falhas} falhas")
shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if falhas else 0)
