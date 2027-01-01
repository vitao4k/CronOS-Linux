#!/usr/bin/python3
"""Proteção de temperatura do CronOS. Roda sozinha, mesmo com o launcher fechado ou travado.

  no limite por 10 segundos              alerta
  média no limite por 2 minutos          reduz o clock da GPU e avisa que vai desligar
  média no limite por mais 2 minutos     desliga o PC, do jeito normal
  esfriou                                tudo volta sozinho

O limite e a opção de desligar tudo isto ficam em /etc/cronos/temperatura.json. O launcher lê o andamento em
/run/cronos/temperatura.json e mostra os avisos; no desktop, sem ele, quem avisa é a notificação do sistema.
As proteções da própria placa continuam valendo: esta é só uma camada a mais. Um sensor que falha não desliga nada.
"""
import collections
import contextlib
import json
import os
import pathlib
import signal
import subprocess
import sys
import time

RAIZ = pathlib.Path(os.environ.get("CRONOS_AJUDANTE_RAIZ", "/"))      # outra pasta no lugar de "/", só nos testes
CONFIG = RAIZ / "etc/cronos/temperatura.json"
ESTADO = RAIZ / "run/cronos/temperatura.json"
DESLIGOU = RAIZ / "var/lib/cronos/desligou-por-calor"
AQUI = pathlib.Path(__file__).resolve().parent
FIRME, JANELA, FOLGA, ALIVIO, VOLTA = 10, 120, 3, 20, 60
MINIMO, MAXIMO, PADRAO = 80, 95, 85


def gravar(arquivo, texto):
    arquivo.parent.mkdir(parents=True, exist_ok=True)
    novo = arquivo.with_name(arquivo.name + ".novo")
    novo.write_text(texto)
    novo.chmod(0o644)
    os.replace(novo, arquivo)


def config():
    try:
        d = json.loads(CONFIG.read_text())
        limite = d.get("limite", PADRAO)
        return d.get("ligada") is True, limite if type(limite) is int and MINIMO <= limite <= MAXIMO else PADRAO
    except (OSError, ValueError, AttributeError):
        return False, PADRAO


class Vigia:
    """A decisão, sem tocar em nada: recebe a hora e a temperatura, devolve o que fazer."""

    def __init__(self, limite):
        self.limite = limite
        self.fase = "normal"            # normal | alerta | desligando
        self.reduzido = False
        self.desde = None               # quando passou do limite, sem interrupção
        self.comeco = None              # a primeira leitura
        self.fresco = None              # desde quando está abaixo dele, com folga
        self.inicio = 0                 # quando a fase começou
        self.leituras = collections.deque()

    def media(self, agora, desde):
        l = [t for q, t in self.leituras if q >= max(desde, agora - JANELA)]
        return sum(l) / len(l) if l else 0

    def firme(self, agora):
        """No limite nos dois minutos, e também no fim deles: um PC que já está esfriando não é desligado."""
        return self.media(agora, self.inicio) >= self.limite and self.media(agora, agora - 2 * FIRME) >= self.limite

    def faltam(self, agora):
        return max(0, round(self.inicio + JANELA - agora)) if self.fase == "desligando" else 0

    def passo(self, agora, t):
        """Devolve uma lista com: alertar, reduzir, avisar, desligar, aliviou, voltar."""
        self.leituras.append((agora, t))
        while self.leituras and self.leituras[0][0] < agora - JANELA - 5:
            self.leituras.popleft()
        self.comeco = agora if self.comeco is None else self.comeco
        self.fresco = (self.fresco if self.fresco is not None else agora) if t <= self.limite - FOLGA else None
        esfriou = self.fresco is not None and agora - self.fresco >= ALIVIO
        r = []
        if self.fase == "normal":
            # Dez segundos seguidos, ou a média de vinte se ela oscila em volta do limite. Um pico rápido não conta.
            self.desde = (self.desde if self.desde is not None else agora) if t >= self.limite else None
            seguido = self.desde is not None and agora - self.desde >= FIRME
            if seguido or t >= self.limite and agora - self.comeco >= 2 * FIRME and self.media(agora, agora - 2 * FIRME) >= self.limite:
                self.fase, self.inicio = "alerta", agora - FIRME
                r.append("alertar")
        elif esfriou:
            self.fase = "normal"
            r.append("aliviou")
        elif self.fase == "alerta":
            if agora - self.inicio >= JANELA and self.firme(agora):
                self.fase, self.inicio = "desligando", agora
                if not self.reduzido:
                    self.reduzido = True
                    r.append("reduzir")
                r.append("avisar")
        elif agora - self.inicio >= JANELA:
            if self.firme(agora):
                r.append("desligar")
            else:                       # baixou, mas ainda está perto: continua de olho
                self.fase = "alerta"
                r.append("aliviou")
        if self.reduzido and self.fase == "normal" and self.fresco is not None and agora - self.fresco >= VOLTA:
            self.reduzido = False
            r.append("voltar")
        return r


class Placa:
    def __init__(self):
        self.sensores = []
        self.guardado = {}

    def procurar(self):
        self.sensores = []
        for h in sorted((RAIZ / "sys/class/hwmon").glob("hwmon*")):
            with contextlib.suppress(OSError):
                nome = (h / "name").read_text().strip()
                if nome in ("k10temp", "zenpower", "coretemp", "amdgpu") and (h / "temp1_input").exists():
                    self.sensores.append((h / "temp1_input", "GPU" if nome == "amdgpu" else "CPU"))
        return bool(self.sensores)

    def ler(self):
        """A mais quente: (graus, "CPU" ou "GPU"), ou None. Uma leitura impossível é um sensor com defeito, e não calor."""
        l = []
        for s, quem in self.sensores:
            with contextlib.suppress(OSError, ValueError):
                t = int(s.read_text()) / 1000
                if 0 < t < 125:
                    l.append((t, quem))
        return max(l) if l else None

    def reduzir(self):
        """O que der para reduzir neste PC. A GPU é quem mais esquenta em um jogo."""
        import importlib.util                       # só aqui, para o serviço ficar pequeno na memória
        e = importlib.util.spec_from_file_location("ajudante", AQUI / "ajudante.py")
        a = importlib.util.module_from_spec(e)
        e.loader.exec_module(a)
        if a.eh_bc250():
            self.guardado["governador"] = not a.gpu_por({"min": 500, "max": 1175, "temp": 70}, 5)
        else:
            for f in (RAIZ / "sys/class/drm").glob("card[0-9]*/device/power_dpm_force_performance_level"):
                with contextlib.suppress(OSError):
                    antes = f.read_text().strip()
                    f.write_text("low")
                    self.guardado[str(f)] = antes
        for f in (RAIZ / "sys/devices/system/cpu/cpufreq").glob("policy*/scaling_max_freq"):
            with contextlib.suppress(OSError, ValueError):
                antes, teto = f.read_text().strip(), int((f.parent / "cpuinfo_max_freq").read_text())
                f.write_text(str(teto * 6 // 10))
                self.guardado[str(f)] = antes
        return any(self.guardado.values())

    def voltar(self):
        if self.guardado.pop("governador", False):
            # Ao religar, o governador lê a configuração dele, e o cronos-gpu.service repõe o clock salvo.
            subprocess.run(["systemctl", "restart", "cyan-skillfish-governor-smu"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for f, antes in self.guardado.items():
            with contextlib.suppress(OSError):
                pathlib.Path(f).write_text(antes if antes and type(antes) is str else "auto")
        self.guardado = {}


def notificar(titulo, texto):
    """No desktop, sem o launcher. Só para quem está usando a tela agora."""
    if any(_nome(p) == "cronos-launcher" for p in (RAIZ / "proc").glob("[0-9]*")):
        return
    for s in (RAIZ / "run/user").glob("[0-9]*/bus"):
        uid = s.parent.name
        with contextlib.suppress(OSError, subprocess.TimeoutExpired):
            subprocess.run(["setpriv", "--reuid", uid, "--clear-groups", "env", f"DBUS_SESSION_BUS_ADDRESS=unix:path={s}", "notify-send", "-u", "critical", "-a", "CronOS", titulo, texto],
                           stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)


def _nome(p):
    try:
        return (p / "comm").read_text().strip()
    except OSError:
        return ""


def main():
    ligada, limite = config()
    if not ligada:
        ESTADO.unlink(missing_ok=True)
        return 0
    placa, v = Placa(), Vigia(limite)
    parar = []
    for s in (signal.SIGTERM, signal.SIGINT):
        signal.signal(s, lambda *_: parar.append(1))
    # Os sensores podem aparecer um pouco depois de o PC ligar.
    for _ in range(30):
        if placa.procurar() or parar:
            break
        time.sleep(2)
    anterior = None
    try:
        while not parar:
            lido = placa.ler()
            if lido is None:
                placa.procurar()
                time.sleep(5)
                continue
            t, quem = lido
            agora = time.monotonic()
            for a in v.passo(agora, t):
                print(f"{t:.0f} graus ({quem}): {a}", flush=True)
                if a == "alertar":
                    notificar("Temperatura alta", f"{quem} em {t:.0f} graus. Confira as ventoinhas.")
                elif a == "reduzir":
                    v.conseguiu = placa.reduzir()
                elif a == "avisar":
                    notificar("O PC vai desligar em 2 minutos", f"{quem} em {t:.0f} graus. Feche o jogo e salve o que estiver fazendo.")
                elif a == "voltar":
                    placa.voltar()
                elif a == "desligar":
                    gravar(DESLIGOU, json.dumps({"graus": round(t), "quem": quem, "limite": limite}))
                    subprocess.run(["systemctl", "poweroff"], stdin=subprocess.DEVNULL)
                    parar.append(1)
            novo = {"fase": v.fase, "graus": round(t) if v.fase != "normal" else 0, "quem": quem if v.fase != "normal" else "", "limite": limite,
                    "faltam": v.faltam(agora), "reduzido": v.reduzido and getattr(v, "conseguiu", False)}
            if novo != anterior:
                gravar(ESTADO, json.dumps(novo))
                anterior = novo
            # Longe do limite, olha menos.
            time.sleep(1 if v.fase == "desligando" else 2 if t > limite - 12 else 5)
    finally:
        placa.voltar()
        ESTADO.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
