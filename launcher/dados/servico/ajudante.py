#!/usr/bin/python3
"""Serviço de ajustes do CronOS: aplica, como administrador, os ajustes de desempenho pedidos pelo launcher.

É instalado uma vez, com a senha de administrador, e depois atende sem senha. Por isso:
  - só existe a lista fechada de pedidos em PEDIDOS, e cada valor tem um mínimo e um máximo;
  - nenhum caminho ou comando vem de quem pede: só números, nomes de uma lista e, na instalação, um nome de usuário e uma senha,
    com o formato conferido;
  - desligar as proteções da CPU pede a senha de administrador, porque enfraquece a segurança do PC;
  - quem pede é conferido pelo kernel (SO_PEERCRED): só os usuários de /etc/cronos/permitidos;
  - só roda programas desta pasta, que é do administrador e ninguém mais pode alterar;
  - um pedido de cada vez, e tudo fica anotado no diário do sistema (journalctl -u 'cronos-ajudante@*').

Conversa: uma linha de JSON com o pedido; em resposta, linhas de JSON com o andamento, uma pergunta se houver, e o fim.
  {"op": "swap", "zram": 25, "uso": 150}
  {"t": "andamento", "pct": 40, "x": "3700 MHz"}   {"t": "pergunta", "tipo": "cpu", ...}   {"t": "fim", "ok": true, "x": "..."}
Durante o pedido, quem pediu pode mandar {"responder": true|false} ou {"cancelar": true}. Se a conexão cair no meio de um
teste, ele é desfeito.

  ajudante.py atender                 um pedido, na conexão recebida do systemd (entrada padrão)
  ajudante.py gpu-ligar | gpu-desligar    usados pelo cronos-gpu.service
  ajudante.py jogo-desfazer               se o serviço cair durante um jogo, o systemd chama isto
"""
import contextlib
import fcntl
import glob
import importlib.util
import json
import os
import pathlib
import re
import selectors
import shutil
import signal
import socket
import stat
import struct
import subprocess
import sys
import time

VERSAO = 11
AQUI = pathlib.Path(__file__).resolve().parent
RAIZ = pathlib.Path(os.environ.get("CRONOS_AJUDANTE_RAIZ", "/"))      # outra pasta no lugar de "/", só nos testes
TESTE = "CRONOS_AJUDANTE_RAIZ" in os.environ
SALVOS = RAIZ / "etc/cronos/desempenho.json"                          # o que foi salvo, para conferir com o que está valendo
PERMITIDOS = RAIZ / "etc/cronos/permitidos"
DADOS = RAIZ / "var/lib/cronos"
TRAVA = RAIZ / "run/cronos/trava"
TRAVA_JOGO = RAIZ / "run/cronos/trava-jogo"                          # o jogo dura horas, e os outros ajustes continuam funcionando
ESTADO_CU = DADOS / "cu.json"
GPU_EM_USO, GPU_SUSPENSO = DADOS / "gpu-em-uso", DADOS / "gpu-suspenso"
GOVERNADOR = "cyan-skillfish-governor-smu"
CONFIG_GPU = RAIZ / "etc" / GOVERNADOR / "config.toml"
AMBIENTE = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LANG": "C.UTF-8", "LC_ALL": "C.UTF-8", "CRONOS_SERVICO": "1"}
if TESTE:
    AMBIENTE |= {k: v for k, v in os.environ.items() if k.startswith("CRONOS_") or k in ("PATH", "BASH_ENV")}

TETO_MHZ, TETO_MV, TETO_GRAUS = 2230, 1125, 85
# Tabela de fábrica do governador, com os pontos extras que ele traz desligados. A mesma de src/overclock.cpp.
FABRICA = ((500, 700), (1000, 800), (1175, 850), (1500, 900), (1600, 910), (1700, 920), (1850, 930), (2000, 960),
           (2050, 980), (2100, 1000), (2125, 1020), (2150, 1035), (2200, 1050), (2230, 1085))


class Parar(Exception):
    """Não dá para continuar. O texto vai para a tela."""


def diario(texto):
    with contextlib.suppress(OSError):
        print(texto, file=sys.stderr, flush=True)


def boot():
    try:
        return (RAIZ / "proc/sys/kernel/random/boot_id").read_text().strip()
    except OSError:
        return "?"


def gravar(arquivo, texto, modo=0o644):
    arquivo.parent.mkdir(parents=True, exist_ok=True)
    novo = arquivo.with_name(arquivo.name + ".novo")
    with contextlib.suppress(OSError):
        novo.unlink()
    with open(novo, "x") as f:
        f.write(texto)
        f.flush()
        os.fsync(f.fileno())
    novo.chmod(modo)
    os.replace(novo, arquivo)


def salvos():
    try:
        d = json.loads(SALVOS.read_text())
        return d if isinstance(d, dict) else {}
    except (OSError, ValueError):
        return {}


def salvar(**k):
    """Guarda o que foi aplicado. None = apagar."""
    d = salvos() | k
    gravar(SALVOS, json.dumps({a: b for a, b in d.items() if b is not None}, indent=1) + "\n")


def systemctl(*a):
    return subprocess.run(["systemctl", *a], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=AMBIENTE).returncode == 0


def eh_bc250():
    for d in glob.glob(str(RAIZ / "sys/bus/pci/devices/*")):
        with contextlib.suppress(OSError):
            if (pathlib.Path(d, "vendor").read_text().strip(), pathlib.Path(d, "device").read_text().strip()) == ("0x1002", "0x13fe"):
                return True
    return False


# ---- A conexão com quem pediu ----
class Conversa:
    def __init__(self, s):
        self.s = s
        self.resto = b""
        self.caiu = False
        s.settimeout(5)

    def dizer(self, **k):
        if self.caiu:
            return
        try:
            self.s.sendall(json.dumps(k, ensure_ascii=False).encode() + b"\n")
        except OSError:
            self.caiu = True

    def linha(self, prazo):
        """A próxima linha, ou None se a conexão caiu ou o prazo acabou."""
        fim = time.monotonic() + prazo
        while b"\n" not in self.resto:
            if len(self.resto) > 4096 or time.monotonic() > fim:
                return None
            self.s.settimeout(max(0.1, fim - time.monotonic()))
            try:
                d = self.s.recv(4096)
            except OSError:
                return None
            if not d:
                return None
            self.resto += d
        self.s.settimeout(5)
        l, _, self.resto = self.resto.partition(b"\n")
        return l

    def recados(self):
        """O que chegou agora, sem esperar. Marca se a conexão caiu."""
        try:
            self.s.setblocking(False)
            d = self.s.recv(4096)
            if not d:
                self.caiu = True
            self.resto += d
        except BlockingIOError:
            pass
        except OSError:
            self.caiu = True
        finally:
            with contextlib.suppress(OSError):
                self.s.settimeout(5)
        r = []
        while b"\n" in self.resto:
            l, _, self.resto = self.resto.partition(b"\n")
            with contextlib.suppress(ValueError):
                x = json.loads(l)
                if isinstance(x, dict):
                    r.append(x)
        if len(self.resto) > 4096:
            self.caiu = True
        return r

    def esperar(self, prazo):
        """Os recados que chegarem em até "prazo" segundos."""
        sel = selectors.DefaultSelector()
        sel.register(self.s, selectors.EVENT_READ)
        chegou = sel.select(prazo)
        sel.close()
        return self.recados() if chegou else []

    def perguntar(self, minutos, **k):
        """Pergunta e espera. Sem resposta, com a conexão caída ou com "cancelar", vale não. "minha" = a segunda opção de sim."""
        self.dizer(t="pergunta", minutos=minutos, **k)
        fim = time.monotonic() + minutos * 60
        while time.monotonic() < fim and not self.caiu:
            sel = selectors.DefaultSelector()
            sel.register(self.s, selectors.EVENT_READ)
            sel.select(min(5, max(0.1, fim - time.monotonic())))
            sel.close()
            for x in self.recados():
                if "responder" in x or x.get("cancelar"):
                    return "minha" if x.get("responder") == "minha" else x.get("responder") is True
        return False


def rodar(c, comando, teste=False, erros=None, entrada=None, firme=False):
    """Roda um programa daqui, repassando o que ele diz. teste = se quem pediu sumir ou cancelar, desfaz."""
    p = subprocess.Popen(comando, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=erros or subprocess.STDOUT, env=AMBIENTE, cwd="/", start_new_session=True)
    if entrada is not None:
        p.stdin.write(entrada)
        p.stdin.close()
    os.set_blocking(p.stdout.fileno(), False)
    sel = selectors.DefaultSelector()
    sel.register(p.stdout, selectors.EVENT_READ, "programa")
    sel.register(c.s, selectors.EVENT_READ, "pedinte")
    fim, ultima, salvo, resto, avisado, ouvindo = "", "", None, b"", False, True

    def parar():
        nonlocal avisado
        if not avisado:
            avisado = True
            with contextlib.suppress(OSError):
                p.send_signal(signal.SIGTERM)

    def tratar(l):
        nonlocal fim, ultima, salvo
        t = l.decode(errors="replace").rstrip()
        # Um recado pode vir depois de um texto sem fim de linha ("3700 MHz ... ").
        antes, tem, recado = t.partition("\x1e")
        if tem and antes.strip():
            c.dizer(t="linha", x=antes)
        t = tem + recado if tem else t
        if t.startswith("\x1e"):
            try:
                x = json.loads(t[1:])
            except ValueError:
                return
            if "pergunta" in x:
                c.dizer(t="pergunta", **x["pergunta"])
            elif "fim" in x:
                fim = x["fim"]
            elif "salvo" in x:
                salvo = x["salvo"]
            else:
                c.dizer(t="andamento", pct=x.get("pct", -1), x=x.get("texto", ""))
        elif t.strip():
            ultima = t.strip()
            c.dizer(t="linha", x=t)

    aberto = True
    while aberto:
        for k, _ in sel.select(1):
            if k.data == "programa":
                d = p.stdout.read(65536)
                if d is None:
                    continue
                if not d:
                    aberto = False
                    break
                resto += d
                while b"\n" in resto:
                    l, _, resto = resto.partition(b"\n")
                    tratar(l)
            else:
                for x in c.recados():
                    if x.get("cancelar"):
                        if not firme:
                            parar()
                    elif "responder" in x and entrada is None:
                        with contextlib.suppress(OSError):
                            p.stdin.write(b"SIM\n" if x["responder"] is True else b"NAO\n")
                            p.stdin.flush()
        if c.caiu and ouvindo:
            ouvindo = False
            sel.unregister(c.s)
            if teste:
                parar()
        if p.poll() is not None and not sel.select(0):
            break
    if resto:
        tratar(resto)
    with contextlib.suppress(OSError):
        p.stdin.close()
    return p.wait() == 0, fim or ultima, salvo


# ---- Memória swap ----
def swap(c, arquivo=None, zram=None, compressao=None, uso=None):
    if arquivo is None and zram is None and uso is None and compressao is None:
        raise Parar("Nada para mudar.")
    d, certos, falhas = dict(salvos().get("swap", {})), [], []
    # Cada parte por si: se uma falhar, as outras ainda são aplicadas e salvas.
    partes = [(k, v) for k, v in (("arquivo", arquivo), ("compressao", compressao), ("zram", zram), ("uso", uso)) if v is not None]
    for n, (k, v) in enumerate(partes):
        c.dizer(t="andamento", pct=round(100 * n / len(partes)), x={"arquivo": "Arquivo de swap", "compressao": "Compactação da memória", "zram": "Memória compactada", "uso": "Quando usar a swap"}[k])
        if k == "compressao" and (RAIZ / "run/cronos/jogo.json").exists():
            falhas.append("há um jogo aberto. A compactação só muda sem jogo, porque o que está guardado precisa voltar para a memória.")
            continue
        textos = []
        r = subprocess.run(["bash", str(AQUI / "swap.sh"), k, str(v)], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=AMBIENTE, cwd="/")
        for l in r.stdout.splitlines():
            if l.strip():
                c.dizer(t="linha", x=l)
                textos.append(l.strip())
        motivo = next((t.removeprefix("Não deu certo: ") for t in textos if t.startswith("Não deu certo: ")), "")
        if r.returncode == 0:
            d[k] = v
            certos.append({"arquivo": f"arquivo de {v} GB" if v else "sem arquivo no disco", "zram": f"memória compactada em {v}%" if v else "memória compactada desligada", "compressao": f"compactação {v}", "uso": f"uso em {v}"}[k])
        else:
            falhas.append(motivo or "o sistema recusou o ajuste.")
    if certos:
        salvar(swap=d)
    if falhas:
        raise Parar(("Aplicado: " + ", ".join(certos) + ". Faltou: " if certos else "Não deu certo: ") + " ".join(falhas))
    return "Swap aplicada: " + ", ".join(certos) + ". Vale agora e sempre que o PC ligar."


# ---- CPU ----
def cpu(c, *a, teste=False):
    DADOS.mkdir(parents=True, exist_ok=True)
    # O diário mostra em que ponto o PC parou, se travar. Só o do último teste interessa.
    with open(DADOS / "cpu-diario.txt", "w") if teste else contextlib.nullcontext(subprocess.DEVNULL) as erros:
        if teste:
            os.fchmod(erros.fileno(), 0o644)
        return rodar(c, [sys.executable, "-I", "-B", str(AQUI / "cpu.py"), *map(str, a)], teste, erros)


def cpu_testar(c, mhz, mv, graus, minutos=1, carga="normal"):
    ok, texto, salvo = cpu(c, "testar", mhz, mv, graus, minutos, carga, teste=True)
    if ok and salvo:
        salvar(cpu=salvo)
    return resultado(ok, texto)


def cpu_reaplicar(c):
    return resultado(*cpu(c, "reaplicar")[:2])


def cpu_fabrica(c):
    ok, texto, _ = cpu(c, "fabrica")
    if ok:
        salvar(cpu=None)
    return resultado(ok, texto)


def resultado(ok, texto):
    if not ok:
        raise Parar(texto or "O ajuste não terminou.")
    return texto


# ---- CUs ----
def cus(c, op, *a, teste=False):
    ok, texto, salvo = rodar(c, [sys.executable, "-I", "-B", str(AQUI / "cu.py"), op, str(ESTADO_CU), *map(str, a)], teste)
    if ok and op == "fabrica":
        tinha = salvos().get("cusKernel")
        salvar(cus=None, cusKernel=None)
        if tinha:
            mudar_sistema(c, "menu")
    elif ok and salvo:
        salvar(cus=salvo["cus"], cusKernel=salvo.get("mascaras"))
        if salvo.get("mascaras"):
            try:
                mudar_sistema(c, "menu")
            except Parar:
                # O menu de boot não aceitou: liga como nas outras distros, por um serviço, depois do driver.
                salvar(cusKernel=None)
                return cus(c, "salvar", "servico")
    return resultado(ok, texto)


def cu_reaplicar(c):
    m = salvos().get("cusKernel")
    if not m:
        return cus(c, "reaplicar")
    texto = cus(c, "aplicar", *m)
    mudar_sistema(c, "menu")          # a opção de boot pode ter se perdido
    return texto


def cu_testar(c, cus_, segundos, todas=False):
    DADOS.mkdir(parents=True, exist_ok=True)
    return cus(c, "desbloquear", segundos, cus_, *(["tudo"] if todas else []), teste=True)


# ---- GPU: o perfil, que o governador esquece ao reiniciar ----
def governador(metodo, *a):
    r = subprocess.run(["busctl", "--system", "--timeout=4", "call", "com.cyanskillfish.Governor", "/com/cyanskillfish/Governor", "com.cyanskillfish.Governor.PerformanceMode",
                        metodo, "u" * len(a), *map(str, a)], stdin=subprocess.DEVNULL, capture_output=True, text=True, env=AMBIENTE)
    return "" if r.returncode == 0 else (r.stderr.strip().splitlines() or ["sem resposta"])[-1]


def gpu_por(g, espera=20):
    # Primeiro o limite de temperatura, depois o clock: nunca há um instante sem o freio.
    fim, erro = time.monotonic() + espera, ""
    while True:
        erro = governador("SetTemperatureThresholds", g["temp"], g["temp"] - 8) or governador("SetRange", g["min"], g["max"])
        if not erro or time.monotonic() > fim:
            return erro
        time.sleep(1)


def gpu_valida(g):
    try:
        return isinstance(g, dict) and all(type(g[k]) is int for k in ("min", "max", "temp")) and 200 <= g["min"] <= g["max"] <= TETO_MHZ and 65 <= g["temp"] <= TETO_GRAUS
    except KeyError:
        return False


def gpu_perfil(c, perfil, **g):
    if perfil == "padrao":
        salvar(gpu=None)
        for x in (GPU_EM_USO, GPU_SUSPENSO):
            x.unlink(missing_ok=True)
        return "Clock da GPU no padrão, agora e ao ligar o PC."
    if not gpu_valida(g):
        raise Parar("Valores fora do limite.")
    if erro := gpu_por(g, 3):
        raise Parar(f"O governador recusou: {erro}")
    salvar(gpu={"perfil": perfil, **g})
    GPU_SUSPENSO.unlink(missing_ok=True)
    gravar(GPU_EM_USO, boot())
    return f"Clock da GPU em até {g['max']} MHz, agora e sempre que o PC ligar."


def gpu_reaplicar(c):
    g = salvos().get("gpu")
    if not gpu_valida(g):
        raise Parar("Não há um clock salvo para aplicar.")
    return gpu_perfil(c, **g)


def gpu_ligar():
    g = salvos().get("gpu")
    if not gpu_valida(g) or GPU_SUSPENSO.exists():
        return 0
    # Até 2000 MHz a placa está no que o fabricante previu: um desligamento repentino não é por causa disto.
    if g["max"] > 2000 and GPU_EM_USO.exists() and GPU_EM_USO.read_text().strip() != boot():
        # O PC não desligou direito com este clock. O que foi salvo continua salvo, à espera de a pessoa aplicar de novo.
        GPU_EM_USO.unlink()
        gravar(GPU_SUSPENSO, str(g["max"]))
        diario("O PC desligou de repente da última vez: o clock salvo da GPU não foi aplicado.")
        return 0
    gravar(GPU_EM_USO, boot())
    if erro := gpu_por(g):
        diario(f"O governador não aceitou o clock salvo: {erro}")
        return 1
    return 0


def gpu_desligar():
    GPU_EM_USO.unlink(missing_ok=True)
    return 0


# ---- GPU: tabela de tensão e correção do clock (arquivo do governador) ----
def pontos_bons(v):
    """[[MHz, mV], ...], subindo. A tensão nunca pode cair quando a frequência sobe."""
    return (type(v) is list and 2 <= len(v) <= 24 and all(type(p) is list and len(p) == 2 and all(type(x) is int for x in p) for p in v)
            and all(350 <= f <= TETO_MHZ and 700 <= mv <= TETO_MV for f, mv in v) and all(a[0] < b[0] and a[1] <= b[1] for a, b in zip(v, v[1:])))


def config_com_tabela(atual, pontos):
    saida, ponto, dbus, tem, ligou = [], False, False, False, False
    for linha in atual.split("\n"):
        t = linha.strip()
        if t.startswith("["):
            if dbus and not ligou:
                saida.append("enabled = true")
                ligou = True
            ponto, dbus = t.startswith("[[safe-points]]"), t.startswith("[dbus]")
            tem |= dbus
        if ponto and t and not t.startswith("#"):
            continue                                # sai a tabela antiga; os comentários ficam
        if dbus and t.startswith("enabled"):
            saida.append("enabled = true")
            ligou = True
            continue
        saida.append(linha)
    if dbus and not ligou:
        saida.append("enabled = true")
    while saida and not saida[-1].strip():
        saida.pop()
    if not tem:
        saida += ["", "[dbus]", "enabled = true"]
    saida += ["", "# Tabela gerada pelo CronOS Launcher"]
    for mhz, mv in pontos:
        saida += ["[[safe-points]]", f"frequency = {mhz}", f"voltage = {mv}", ""]
    return "\n".join(saida)


def config_com_clock(atual):
    saida, secao, feito = [], False, False
    for linha in atual.split("\n"):
        t = linha.strip()
        if secao and re.match(r"\s*fix[-_]freq\s*=", linha):
            continue                                # sai a antiga, onde quer que esteja
        saida.append(linha)
        if not t.startswith("["):
            continue
        secao = t.startswith("[gpu-usage]") or t.startswith("[gpu_usage]")
        if secao and not feito:
            saida.append("fix-freq = true")
            feito = True
    if not feito:
        saida += ["[gpu-usage]", "fix-freq = true", ""]
    return "\n".join(saida)


def ler_config_gpu():
    try:
        t = CONFIG_GPU.read_text()
    except OSError:
        t = ""
    if not t.strip():
        raise Parar("Não achei a configuração do governador da GPU em /etc.")
    return t


def guardar_original():
    copia = CONFIG_GPU.with_name(CONFIG_GPU.name + ".antes-do-cronos")
    if not copia.exists():
        shutil.copy2(CONFIG_GPU, copia)


def ultimo_erro():
    r = subprocess.run(["journalctl", "-u", GOVERNADOR, "-n", "1", "--no-pager", "-o", "cat"], stdin=subprocess.DEVNULL, capture_output=True, text=True, env=AMBIENTE)
    return (r.stdout.strip().splitlines() or ["sem explicação"])[-1][:200]


def gpu_tensao(c, modo, pontos, segundos):
    atual = ler_config_gpu()
    DADOS.mkdir(parents=True, exist_ok=True)
    # O diário mostra em que ponto o PC parou, se travar.
    with open(DADOS / "tensao-diario.txt", "w") as erros:
        os.fchmod(erros.fileno(), 0o644)
        ok, texto, medido = rodar(c, [sys.executable, "-I", "-B", str(AQUI / "tensao.py"), "testar", str(segundos), modo, *(f"{f}:{v}" for f, v in pontos)], True, erros)
    if not ok or not medido:
        raise Parar(texto or "O teste de tensão não terminou.")
    medidas = medido["pontos"]
    recomendada = [[x["mhz"], x["recomendada"]] for x in medidas]
    minha = all(x["passou"] == x["pedida"] for x in medidas) and recomendada != pontos
    # A tabela nova roda primeiro de um lugar que some ao reiniciar (/run). Se travar, é só religar o PC.
    nova = config_com_tabela(atual, recomendada)
    teste, sobre = RAIZ / "run/cronos-bc250/config.toml", RAIZ / f"run/systemd/system/{GOVERNADOR}.service.d/cronos.conf"
    programa = shutil.which(GOVERNADOR, path=AMBIENTE["PATH"] + ":/usr/local/bin")
    if not programa:
        raise Parar("O governador da GPU não está instalado.")
    c.dizer(t="andamento", pct=-1, x="Ligando a tabela nova para teste")
    manter = False
    try:
        gravar(teste, nova)
        gravar(sobre, f"[Service]\nExecStart=\nExecStart={programa} {teste}\n")
        systemctl("daemon-reload")
        systemctl("restart", GOVERNADOR)
        time.sleep(0.1 if TESTE else 3)
        if not systemctl("is-active", "--quiet", GOVERNADOR):
            raise Parar(f"O governador não aceitou a tabela: {ultimo_erro()}")
        manter = c.perguntar(60, tipo="tensao", modo=modo, mhz=recomendada[-1][0], mv=recomendada[-1][1], graus=medido["graus"], pontos=medidas, minha=minha)
        if manter == "minha" and not minha:
            manter = False
        if manter:
            final = pontos if manter == "minha" else recomendada
            guardar_original()
            gravar(CONFIG_GPU, config_com_tabela(atual, final))
            salvar(tabela=None, tensao={"modo": modo, "pontos": final, "lidas": {str(x["mhz"]): x["lida"] for x in medidas}})
    finally:
        for x in (sobre, teste):
            x.unlink(missing_ok=True)
        systemctl("daemon-reload")
        systemctl("restart", GOVERNADOR)
    if not manter:
        raise Parar("A tensão da GPU voltou à anterior. Nada foi salvo.")
    return f"Tensão da GPU salva: {final[-1][1]} mV em {final[-1][0]} MHz. Vale agora e sempre que o PC ligar."


def gpu_tensao_padrao(c):
    """A tabela de fábrica, até 2000 MHz. Não precisa de teste: é a mais segura das que o governador traz."""
    atual, pontos = ler_config_gpu(), [[f, v] for f, v in FABRICA if f <= 2000]
    guardar_original()
    gravar(CONFIG_GPU, config_com_tabela(atual, pontos))
    systemctl("restart", GOVERNADOR)
    time.sleep(0.1 if TESTE else 3)
    if not systemctl("is-active", "--quiet", GOVERNADOR):
        motivo = ultimo_erro()
        gravar(CONFIG_GPU, atual)
        systemctl("restart", GOVERNADOR)
        raise Parar(f"O governador não aceitou a tabela: {motivo}")
    salvar(tabela=None, tensao=None)
    return "A GPU voltou à tabela de tensão padrão, até 2000 MHz."


def gpu_clock(c):
    antes = ler_config_gpu()
    guardar_original()
    gravar(CONFIG_GPU, config_com_clock(antes))
    c.dizer(t="andamento", pct=-1, x="Reiniciando o governador da GPU")
    systemctl("restart", GOVERNADOR)
    time.sleep(0.1 if TESTE else 4)
    vivo = systemctl("is-active", "--quiet", GOVERNADOR)
    with contextlib.suppress(OSError):
        if vivo and "patched_freq_metrics" in (RAIZ / "proc/1/mountinfo").read_text():
            return "Leitura do clock corrigida aqui, no MangoHud e em outros programas. Os que já estavam abertos precisam ser abertos de novo."
    motivo = "Esta versão do governador não tem a correção. Atualize o cyan-skillfish-governor-smu e tente de novo." if vivo else ultimo_erro()
    gravar(CONFIG_GPU, antes)
    systemctl("restart", GOVERNADOR)
    raise Parar(f"Não funcionou, então deixei como estava. {motivo}")


def governador_ligar(c):
    if not systemctl("enable", "--now", GOVERNADOR):
        raise Parar(f"O governador não ligou: {ultimo_erro()}")
    return "Governador da GPU ligado, agora e sempre que o PC ligar."


def governador_instalar(c):
    # Só este pacote, do repositório do autor do governador.
    if (RAIZ / "run/ostree-booted").exists():
        passos = [["dnf5", "-y", "copr", "enable", "filippor/bazzite"], ["rpm-ostree", "install", "-y", "--idempotent", GOVERNADOR]]
    elif shutil.which("dnf", path=AMBIENTE["PATH"]):
        passos = [["dnf", "-y", "copr", "enable", "filippor/bazzite"], ["dnf", "-y", "install", GOVERNADOR], ["systemctl", "enable", "--now", GOVERNADOR]]
    else:
        raise Parar("Nesta distro, instale o cyan-skillfish-governor-smu pelo Terminal.")
    for p in passos:
        c.dizer(t="andamento", pct=-1, x="Instalando o governador da GPU")
        ok, texto, _ = rodar(c, p)
        if not ok:
            raise Parar(f"A instalação falhou: {texto[:300]}")
    return "Governador instalado. Reinicie o PC para usar." if passos[1][0] == "rpm-ostree" else "Governador da GPU instalado e ligado."


# ---- Durante o jogo ----
def modulo(nome):
    e = importlib.util.spec_from_file_location(nome, AQUI / f"{nome}.py")
    m = importlib.util.module_from_spec(e)
    e.loader.exec_module(m)
    return m


def jogo(c, manter=()):
    return modulo('jogo').rodar(c, manter, raiz=RAIZ, uid=int(AMBIENTE["CRONOS_UID"]), pid=int(AMBIENTE["CRONOS_PID"]), ambiente=AMBIENTE, gravar=gravar, diario=diario)


def jogo_desfazer():
    TRAVA_JOGO.parent.mkdir(parents=True, exist_ok=True)
    with open(TRAVA_JOGO, "a") as t:
        try:
            fcntl.flock(t, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            return 0                    # há um jogo aberto, e o serviço dele está vivo
        modulo('jogo').Jogo(RAIZ, 0, 0, AMBIENTE, gravar, diario).desfazer()
    return 0


def remover(c):
    r = subprocess.run(["bash", str(AQUI / "instalar.sh"), "remover"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=AMBIENTE, cwd="/")
    if r.returncode:
        raise Parar((r.stdout.strip().splitlines() or ["O serviço não foi removido."])[-1])
    return "Autorização removida. Os ajustes já aplicados continuam como estão."


# ---- Temperatura ----
def temperatura(c, ligada, limite=None):
    arq = RAIZ / "etc/cronos/temperatura.json"
    if limite is None:
        try:
            limite = int(json.loads(arq.read_text()).get("limite", 85))
        except (OSError, ValueError, AttributeError, TypeError):
            limite = 85
    gravar(arq, json.dumps({"ligada": ligada, "limite": limite}) + "\n")
    systemctl("enable", "cronos-temperatura.service")
    systemctl("restart" if ligada else "stop", "cronos-temperatura.service")
    return f"Proteção de temperatura ligada, em {limite} graus." if ligada else "Proteção de temperatura desligada."


# ---- O sistema: instalar, atualizar, voltar (sistema.py) ----
def sistema(*a):
    # Fora desta caixa do systemd, que esconde pastas que o pacman precisa ver. Se o launcher fechar, continua até o fim.
    fora = [] if TESTE else ["systemd-run", "--quiet", "--pipe", "--wait", "--collect", "--service-type=exec", "-p", "OOMScoreAdjust=-500"]
    return [*fora, sys.executable, "-I", "-B", str(AQUI / "sistema.py"), *a]


def ler_sistema(c, op):
    r = subprocess.run(sistema(op), stdin=subprocess.DEVNULL, capture_output=True, text=True, env=AMBIENTE)
    ultima = (r.stdout.strip().splitlines() or [""])[-1]
    if r.returncode:
        try:
            raise Parar(json.loads(ultima.lstrip("\x1e"))["fim"])
        except (ValueError, KeyError, TypeError):
            raise Parar(f"Não deu certo: {(r.stderr.strip().splitlines() or ['sem explicação'])[-1][:200]}") from None
    c.dizer(t="dados", d=json.loads(ultima))
    return ""


def mudar_sistema(c, *a):
    ok, texto, _ = rodar(c, sistema(*a), firme=True)
    return resultado(ok, texto)


def instalar(c, **d):
    if not (RAIZ / "run/archiso").is_dir():
        raise Parar("O CronOS já está instalado neste PC.")
    # A senha segue pela entrada do programa, e não como argumento, que outros veriam.
    e = json.dumps(d).encode()
    ok, texto, _ = rodar(c, sistema("instalar"), entrada=e, firme=True)
    return resultado(ok, texto)


def senha_certa(senha):
    """A senha é da pessoa que pediu, e ela é administradora? Quem responde é o sudo."""
    if TESTE:
        return senha == "certa"
    import pwd
    nome = pwd.getpwuid(int(AMBIENTE["CRONOS_UID"])).pw_name
    r = subprocess.run(["runuser", "-u", nome, "--", "sudo", "-S", "-k", "-p", "", "true"], input=senha.encode() + b"\n", stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=AMBIENTE)
    return r.returncode == 0


def protecoes(c, ligadas, senha=""):
    if not ligadas and not senha_certa(senha):
        raise Parar("Senha incorreta. Nada foi mudado.")
    antes = salvos().get("protecoes")
    salvar(protecoes=None if ligadas else False)
    try:
        return mudar_sistema(c, "protecoes", "sim" if ligadas else "nao")
    except Parar:
        salvar(protecoes=antes)
        raise


def animacao(c, ligada):
    if not systemctl("enable" if ligada else "disable", "cronos-abertura.service"):
        raise Parar("Não consegui mudar a animação de inicialização.")
    salvar(animacao=None if ligada else False)
    return "Animação de inicialização ligada." if ligada else "Animação de inicialização desligada."


# ---- Pedidos ----
def texto(padrao, maximo=64):
    return lambda v: type(v) is str and len(v) <= maximo and re.fullmatch(padrao, v) is not None


def usuario_livre(v):
    return texto(r"[a-z_][a-z0-9_-]{0,30}")(v) and v not in modulo("sistema").RESERVADOS


def senha_boa(v):
    return type(v) is str and 4 <= len(v) <= 128 and v.isprintable()


def fuso(v):
    return texto(r"[A-Za-z]+(/[A-Za-z_+-]+){0,2}")(v) and pathlib.Path("/usr/share/zoneinfo", v).is_file()


def faixa(a, b, passo=1):
    return lambda v: type(v) is int and a <= v <= b and (v - a) % passo == 0


def processos(v):
    return type(v) is list and len(v) <= 4096 and all(type(p) is int and 0 < p < 1 << 22 for p in v)


def um_de(*l):
    return lambda v: type(v) in (int, str, bool) and v in l and type(v) is type(l[0])


# pedido: (função, campos obrigatórios, campos opcionais, só na BC-250)
PEDIDOS = {
    "temperatura": (temperatura, {"ligada": um_de(True, False)}, {"limite": faixa(80, 95)}, False),
    "discos": (lambda c: ler_sistema(c, "discos"), {}, {}, False),
    "procurar": (lambda c: ler_sistema(c, "procurar"), {}, {}, False),
    "instalar": (instalar, {"disco": texto(r"/dev/(nvme\d+n\d+|mmcblk\d+|sd[a-z]{1,2}|vd[a-z])"), "marca": texto(r"[0-9a-f]{16}"), "idioma": um_de("pt_BR", "en_US", "es_ES"),
                            "teclado": um_de("br", "us", "us-intl", "es", "latam", "pt"), "fuso": fuso, "usuario": usuario_livre, "nome": texto(r"[^:,=\x00-\x1f\x7f]*", 60),
                            "senha": senha_boa, "restaurar": um_de(True, False)}, {}, False),
    "atualizar": (lambda c: mudar_sistema(c, "atualizar"), {}, {}, False),
    "voltar": (lambda c: mudar_sistema(c, "voltar"), {}, {}, False),
    "animacao": (animacao, {"ligada": um_de(True, False)}, {}, False),
    "protecoes": (protecoes, {"ligadas": um_de(True, False)}, {"senha": senha_boa}, False),
    "swap": (swap, {}, {"arquivo": faixa(0, 64), "zram": faixa(0, 200), "compressao": um_de("lz4", "zstd"), "uso": faixa(0, 200)}, False),
    "cpu-testar": (cpu_testar, {"mhz": faixa(3500, 4200), "mv": faixa(950, 1300), "graus": faixa(70, 90)}, {"minutos": um_de(1, 5, 15, 30), "carga": um_de("normal", "maxima")}, True),
    "cpu-reaplicar": (cpu_reaplicar, {}, {}, True),
    "cpu-fabrica": (cpu_fabrica, {}, {}, True),
    "cu-testar": (cu_testar, {"cus_": faixa(24, 40, 2), "segundos": faixa(10, 600)}, {"todas": um_de(True, False)}, True),
    "cu-continuar": (lambda c, segundos: cus(c, "continuar", segundos, teste=True), {"segundos": faixa(10, 600)}, {}, True),
    "cu-ler": (lambda c: cus(c, "ler"), {}, {}, True),
    "cu-reaplicar": (cu_reaplicar, {}, {}, True),
    "cu-fabrica": (lambda c: cus(c, "fabrica"), {}, {}, True),
    "gpu-perfil": (gpu_perfil, {"perfil": um_de("padrao", "silencioso", "desempenho", "manual")}, {"min": faixa(200, TETO_MHZ), "max": faixa(200, TETO_MHZ), "temp": faixa(65, TETO_GRAUS)}, True),
    "gpu-reaplicar": (gpu_reaplicar, {}, {}, True),
    "gpu-tensao": (gpu_tensao, {"modo": um_de("pontos", "maximo"), "pontos": pontos_bons, "segundos": faixa(5, 300)}, {}, True),
    "gpu-tensao-padrao": (gpu_tensao_padrao, {}, {}, True),
    "gpu-clock": (gpu_clock, {}, {}, True),
    "governador-ligar": (governador_ligar, {}, {}, True),
    "governador-instalar": (governador_instalar, {}, {}, True),
    "jogo": (jogo, {}, {"manter": processos}, False),
    "remover": (remover, {}, {}, False),
}


def conferir(p):
    """O pedido, se for exatamente um dos que existem. Qualquer coisa a mais é recusada."""
    if not isinstance(p, dict) or not isinstance(p.get("op"), str) or p["op"] not in PEDIDOS:
        raise Parar("Pedido desconhecido.")
    funcao, precisa, pode, so_bc250 = PEDIDOS[p["op"]]
    campos = {k: v for k, v in p.items() if k != "op"}
    if set(precisa) - set(campos) or set(campos) - set(precisa) - set(pode):
        raise Parar("Pedido incompleto ou com campos que não existem.")
    for k, v in campos.items():
        if not (precisa.get(k) or pode[k])(v):
            raise Parar(f"Valor inválido em {k.rstrip('_')}.")
    if so_bc250 and not eh_bc250():
        raise Parar("Este computador não é uma BC-250. Nada foi mudado.")
    return funcao, campos


def permitido(uid):
    if uid == 0:
        return True
    try:
        return str(uid) in PERMITIDOS.read_text().split()
    except OSError:
        return False


def pasta_segura():
    """Se alguém além do administrador puder mudar estes programas, não roda nada."""
    if TESTE:
        return True
    for p in [AQUI, *AQUI.parents, *AQUI.rglob("*")]:
        s = p.lstat()
        if s.st_uid != 0 or (not stat.S_ISLNK(s.st_mode) and s.st_mode & 0o022):
            diario(f"{p} pode ser alterado por outros usuários: nada foi feito.")
            return False
    return True


def atender():
    s = socket.socket(fileno=os.dup(0))
    pid, uid, _ = struct.unpack("3i", s.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
    c = Conversa(s)
    if not permitido(uid):
        diario(f"recusado: usuário {uid} (processo {pid})")
        c.linha(2)                      # lê e joga fora: fechar com algo por ler cortaria a resposta
        c.dizer(t="fim", ok=False, codigo="negado", x="Este usuário ainda não foi autorizado neste PC.")
        return 1
    l = c.linha(10)
    try:
        p = json.loads(l or b"")
    except ValueError:
        p = None
    if isinstance(p, dict) and p.get("op") == "ola":
        c.dizer(t="fim", ok=True, versao=VERSAO, x="")
        return 0
    try:
        if not pasta_segura():
            raise Parar("A pasta do serviço não é segura. Autorize de novo em Configurações > Desempenho.")
        funcao, campos = conferir(p)
        diario(f"usuário {uid} (processo {pid}): {json.dumps({k: v if k != 'senha' else '(escondida)' for k, v in p.items()})}")
        AMBIENTE["CRONOS_UID"], AMBIENTE["CRONOS_PID"] = str(uid), str(pid)
        trava = TRAVA_JOGO if funcao is jogo else TRAVA
        trava.parent.mkdir(parents=True, exist_ok=True)
        with open(trava, "a") as t:
            try:
                fcntl.flock(t, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                raise Parar("Já há um jogo aberto." if funcao is jogo else "Outro ajuste ainda está em andamento.") from None
            texto = funcao(c, **campos)
        diario(f"feito: {texto}")
        c.dizer(t="fim", ok=True, x=texto)
        return 0
    except Parar as e:
        diario(f"não feito: {e}")
        c.dizer(t="fim", ok=False, x=str(e))
        return 0
    except Exception as e:
        diario(f"erro: {type(e).__name__}: {e}")
        c.dizer(t="fim", ok=False, x=f"Erro inesperado: {type(e).__name__}: {e}")
        return 1


class Desligando(BaseException):
    pass


def _sinal(*_):
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
    raise Desligando


def main(a):
    # Desligar o PC no meio de um teste: o que estava em teste é desfeito antes de sair.
    signal.signal(signal.SIGTERM, _sinal)
    signal.signal(signal.SIGPIPE, signal.SIG_IGN)
    try:
        if a == ["atender"]:
            return atender()
        if a == ["gpu-ligar"]:
            return gpu_ligar()
        if a == ["gpu-desligar"]:
            return gpu_desligar()
        if a == ["jogo-desfazer"]:
            return jogo_desfazer()
    except Desligando:
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
