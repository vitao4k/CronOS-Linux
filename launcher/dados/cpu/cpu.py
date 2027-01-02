#!/usr/bin/python3
"""Clock e tensão da CPU da BC-250, com teste antes de valer.

Usa a biblioteca bc250_smu (bc250-collective, licença MIT), que vai junto na pasta ao lado, e segue o mesmo
caminho do bc250-detect: sobe de 100 em 100 MHz, com o processador em carga máxima, e abaixa a curva de tensão
sempre que ela passaria do limite escolhido. A diferença é que aqui a temperatura, a tensão e as contas feitas
pelo processador são conferidas durante todo o passo, e não só no fim.

  cpu.py testar MHZ MV GRAUS [MINUTOS [normal|maxima]]   testa e, se você confirmar, usa sempre que o PC ligar. Depois da subida, fica
                                 MINUTOS em carga máxima no clock escolhido (1, se não disser). A carga normal é a mesma
                                 conta do bc250-detect; a maxima usa contas vetoriais, que esquentam bem mais
  cpu.py reaplicar               aplica de novo o que está salvo (depois de um desligamento repentino, por exemplo)
  cpu.py fabrica                 volta aos valores de fábrica e deixa de ligar com o PC
  cpu.py ligar | desligar        usados pelo serviço, ao ligar e ao desligar o PC
"""
import configparser
import contextlib
import fcntl
import glob
import json
import os
import pathlib
import select
import shutil
import signal
import subprocess
import sys
import time

AQUI = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(AQUI))

FABRICA, PASSO = 3500, 100
MHZ, MV, GRAUS, ESCALA, MINUTOS = (3500, 4200), (950, 1300), (70, 90), (-50, 0), (1, 30)
SEGUNDOS = float(os.environ.get("CRONOS_CPU_SEGUNDOS", "10"))     # carga em cada passo; menor só nos testes
RAIZ = pathlib.Path(os.environ.get("CRONOS_CPU_RAIZ", "/"))       # outra pasta no lugar de "/", nos testes

CONFIG = RAIZ / "etc/bc250-smu-oc.conf"                           # o mesmo arquivo do bc250-apply e do Control Center
SERVICO = "bc250-smu-oc.service"
UNIDADE = RAIZ / "etc/systemd/system" / SERVICO
PASTA = RAIZ / "usr/local/lib/cronos-cpu"
MARCA = RAIZ / "var/lib/cronos-cpu/em-uso"
AVISO = RAIZ / "var/lib/cronos-cpu/aviso"
SUSPENSO = RAIZ / "var/lib/cronos-cpu/suspenso"                   # salvo, mas à espera de a pessoa aplicar de novo
AGORA = RAIZ / "run/cronos/cpu.json"                              # o que está valendo, para o launcher mostrar
PELO_SERVICO = os.environ.get("CRONOS_SERVICO") == "1"            # quem chamou foi o serviço de ajustes, e não um Terminal
GOVERNADORES = ("cyan-skillfish-governor-smu.service", "oberon-governor.service")


class Parar(Exception):
    """O teste não pode continuar. O texto vai para a tela."""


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


def anotar(texto):
    """Diário do teste (saída de erros). Vai para o disco na hora: se o PC travar, dá para saber onde parou."""
    with contextlib.suppress(OSError):
        print(texto, file=sys.stderr, flush=True)
        os.fsync(2)


# ---- Conversa com a placa ----
class Placa:
    def __init__(self):
        from bc250_smu import Bc250Smu
        self.smu = Bc250Smu(use_flock=True)
        self.pedir(self.smu.check_test_message)

    @staticmethod
    def pedir(f, *a):
        # A placa às vezes demora a responder ("status 0x00") quando outro programa acabou de usá-la. Repetir resolve.
        for vez in range(4):
            try:
                return f(*a)
            except Exception:
                if vez == 3:
                    raise
                time.sleep(0.4)

    def aplicar(self, mhz, escala):
        # Sempre passa pelo clock de fábrica: mudar a curva com o clock alto daria um pico de tensão.
        self.pedir(self.smu.q3_0x8f_set_max_cpu_boost_clk, FABRICA)
        self.pedir(self.smu.q3_0x50_scale_f_vid_curve, escala)
        if mhz != FABRICA:
            self.pedir(self.smu.q3_0x8f_set_max_cpu_boost_clk, mhz)

    def limitar(self, graus):
        self.pedir(self.smu.q3_0x8b_set_cpu_max_temperature, graus)
        self.pedir(self.smu.disable_extra_cpu_gpu_voltage, True)

    def fabrica(self):
        self.aplicar(FABRICA, 0)
        self.pedir(self.smu.disable_extra_cpu_gpu_voltage, False)
        self.pedir(self.smu.q3_0x8b_set_cpu_max_temperature, 100)

    def tensao(self):
        return int(self.pedir(self.smu.q3_0x36_get_current_cpu_voltage))

    def clocks(self):
        return [int(self.pedir(self.smu.q3_0x43_get_core_freq, i)) for i in range(8)]


class Carga:
    """Ocupa todos os núcleos com contas de resultado conhecido (programa carga-cpu)."""

    def __init__(self, tipo="normal"):
        self.p, self.tipo = None, tipo

    def ligar(self):
        self.p = subprocess.Popen([str(AQUI / "carga-cpu"), self.tipo], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def errou(self):
        return self.p is not None and self.p.poll() is not None

    def desligar(self):
        if self.p is None:
            return
        self.p.terminate()
        try:
            self.p.wait(timeout=2)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()
        self.p = None


def sensor():
    for nome in glob.glob(str(RAIZ / "sys/class/hwmon/hwmon*/name")):
        with contextlib.suppress(OSError):
            if pathlib.Path(nome).read_text().strip() in ("k10temp", "zenpower"):
                t = pathlib.Path(nome).with_name("temp1_input")
                int(t.read_text())
                return t
    return None


def previsao(mhz, escala):
    """Tensão esperada, em mV: a mesma conta do bc250-detect."""
    return 0.0003 * mhz * mhz + (-1.519 + escala * 0.004325) * mhz + 2800.0 - escala * 10.0


@contextlib.contextmanager
def no_maximo():
    """Enquanto o teste roda, o sistema pede o clock mais alto em todos os núcleos. No fim, volta a ser como era."""
    antes = []
    for p in sorted(glob.glob(str(RAIZ / "sys/devices/system/cpu/cpu[0-9]*/cpufreq"))):
        pasta = pathlib.Path(p)
        for arquivo, novo in (("scaling_governor", "performance"), ("scaling_min_freq", None)):
            with contextlib.suppress(OSError):
                era = (pasta / arquivo).read_text().strip()
                valor = novo or (pasta / "scaling_max_freq").read_text().strip()
                if era != valor:
                    (pasta / arquivo).write_text(valor)
                    antes.append((pasta / arquivo, era))
    try:
        yield
    finally:
        for arquivo, era in reversed(antes):
            with contextlib.suppress(OSError):
                arquivo.write_text(era)


# ---- Teste ----
def relogio(s):
    s = max(0, round(s))
    return f"{s // 60}:{s % 60:02d}"


def passo(placa, carga, termometro, mhz, escala, mv_max, graus, nucleos, parte=(0, 1), segundos=None):
    """Um clock, uma curva. Devolve (motivo, mV, graus); motivo vazio = passou. parte: segundos já feitos, e o total do teste.
    segundos: a permanência no clock final, depois da subida. Todos os núcleos ligados precisam ficar no clock pedido."""
    firme = segundos is not None
    segundos = segundos or SEGUNDOS
    placa.aplicar(mhz, escala)
    placa.baixo = None
    carga.ligar()
    pior_mv = quente = 0
    try:
        time.sleep(0.25)
        pior_mv = placa.tensao()
        if pior_mv > mv_max:
            return "tensao", pior_mv, 0
        fim = time.monotonic() + segundos
        anotar(f"{'MANTENDO' if firme else 'TESTANDO'} {mhz} {pior_mv}")
        dizer(f"  {mhz} MHz por {relogio(segundos)} ... " if firme else f"  {mhz} MHz com {pior_mv} mV ... ", "")
        abaixo, vezes = [0] * len(nucleos), 0
        while time.monotonic() < fim:
            time.sleep(min(0.5, SEGUNDOS / 4))
            clocks = placa.clocks()
            vezes += 1
            for i, (ligado, c) in enumerate(zip(nucleos, clocks)):
                # Só conta se durar: uma leitura baixa sozinha é oscilação. Três seguidas já não são.
                abaixo[i] = abaixo[i] + 1 if ligado and c < mhz - 50 else 0
                if abaixo[i] >= (3 if time.monotonic() < fim else min(2, vezes)):
                    placa.baixo = (i + 1, c)
                    return "lento", pior_mv, quente
            pior_mv = max(pior_mv, placa.tensao())
            if termometro:
                quente = max(quente, round(int(termometro.read_text()) / 1000))
            feito, total = parte
            falta = max(0.0, fim - time.monotonic())
            agora = [c for ligado, c in zip(nucleos, clocks) if ligado]
            sinal(pct=min(100, round(100 * (feito + segundos - falta) / total)),
                  texto=(f"Faltam {relogio(falta)}  •  " if firme else "") + f"{len(agora)} núcleos a {min(agora)} MHz  •  {pior_mv} mV" + (f"  •  {quente} graus" if quente else ""))
            if carga.errou():
                return "conta", pior_mv, quente
            if pior_mv > mv_max + 6:      # um degrau de folga: a leitura oscila
                return "tensao", pior_mv, quente
            if quente >= graus:
                return "calor", pior_mv, quente
        return "", pior_mv, quente
    finally:
        carga.desligar()


def nucleos_ligados(placa, carga):
    placa.aplicar(FABRICA, 0)
    carga.ligar()
    try:
        time.sleep(min(1.0, SEGUNDOS))
        l = [c > 3000 for c in placa.clocks()]
    finally:
        carga.desligar()
    if not any(l):
        raise Parar("A placa não informou o clock dos núcleos.")
    dizer(f"Núcleos ativos: {sum(l)}")
    return l


def explicar(placa, motivo, quente):
    if motivo == "lento" and placa.baixo:
        return f"o núcleo {placa.baixo[0]} caiu para {placa.baixo[1]} MHz sozinho (calor ou energia no limite)."
    return {"calor": f"chegou a {quente} graus.", "conta": "o processador errou uma conta.", "tensao": "a tensão passou do limite.",
            "lento": "o clock caiu sozinho (calor ou energia no limite)."}[motivo]


def manter(placa, carga, termometro, bom, mv_max, graus, minutos, subida):
    """O teste longo, no clock que passou. Devolve o ponto com as medidas novas."""
    mhz, escala, mv, quente = bom
    segundos = minutos * 6 * SEGUNDOS           # 60 segundos por minuto; menos só nos testes
    motivo, mv2, quente2 = passo(placa, carga, termometro, mhz, escala, mv_max, graus, placa.nucleos, (subida, subida + segundos), segundos)
    if motivo:
        anotar(f"PAROU {motivo} {mhz} {quente2}")
        texto = explicar(placa, motivo, quente2)
        dizer("parei: " + texto)
        raise Parar(f"{mhz} MHz passou na subida, mas não no teste de {minutos} min: {texto} Tente um clock menor. Nada mudou.")
    anotar(f"MANTEVE {mhz} {minutos} {mv2} {quente2}")
    dizer(f"passou, {quente2} graus.")
    return mhz, escala, max(mv, mv2), max(quente, quente2)


def procurar(placa, carga, termometro, alvo, mv_max, graus, minutos=0):
    """Sobe até o alvo. Devolve o último ponto que passou: (MHz, escala, mV, graus), ou None."""
    placa.limitar(graus)
    nucleos = placa.nucleos = nucleos_ligados(placa, carga)
    bom = None
    mhz, escala = FABRICA + alvo % PASSO, 0
    inicio, total = mhz, ((alvo - mhz) // PASSO + 1) * SEGUNDOS + minutos * 6 * SEGUNDOS
    while True:
        motivo, mv, quente = passo(placa, carga, termometro, mhz, escala, mv_max, graus, nucleos, ((mhz - inicio) // PASSO * SEGUNDOS, total))
        if motivo == "tensao":
            if quente:                    # já estava no meio do passo
                dizer("tensão alta demais, vou baixar a curva.")
            escala -= max(int((mv - mv_max) / 6.0), 1)
            if escala < ESCALA[0]:
                anotar(f"PAROU tensao {mhz} {mv}")
                dizer(f"  {mhz} MHz não cabe em {mv_max} mV.")
                return bom
            continue
        if motivo:
            anotar(f"PAROU {motivo} {mhz} {quente}")
            dizer("parei: " + explicar(placa, motivo, quente))
            return bom
        bom = (mhz, escala, mv, quente)
        anotar(f"PASSOU {mhz} {mv} {quente}")
        dizer(f"passou, {quente} graus.")
        if mhz >= alvo:
            return bom
        antes = mhz
        mhz = min(mhz + PASSO, alvo)
        # Já começa o próximo passo com a curva que deve caber no limite.
        base = previsao(antes, escala)
        while escala > ESCALA[0] and mv + 0.75 * (previsao(mhz, escala) - base) > mv_max:
            escala -= 1


# ---- Arquivos do sistema ----
def ler_config():
    """O que está salvo. A UNIDADE pode estar desligada: quem chama confere isso."""
    c = configparser.ConfigParser()
    try:
        c.read(CONFIG)
        o = c["overclock"]
        m, e, g = o.getint("frequency"), o.getint("scale"), o.getint("max_temperature")
    except (KeyError, ValueError, TypeError, configparser.Error, OSError):
        return None
    if not (3100 <= m <= 4500 and ESCALA[0] <= e <= ESCALA[1] and 60 <= g <= 100) or previsao(m, e) > 1400:   # estimativa: costuma ficar acima da tensão medida
        return None
    return m, e, g


def systemctl(*a):
    return subprocess.run(["systemctl", *a], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0


def gravar(arquivo, texto, modo=0o644):
    arquivo.parent.mkdir(parents=True, exist_ok=True)
    novo = arquivo.with_name(arquivo.name + ".novo")
    novo.write_text(texto)
    novo.chmod(modo)
    os.replace(novo, arquivo)


def salvar(mhz, escala, graus):
    copia = CONFIG.with_name(CONFIG.name + ".antes-do-cronos")
    if CONFIG.exists() and not copia.exists():
        shutil.copy2(CONFIG, copia)
    # Outro programa (Control Center, bc250-apply) já cuida do serviço? Então ele continua cuidando.
    alheio = UNIDADE.exists() and "cronos-cpu" not in UNIDADE.read_text(errors="replace")
    if not alheio:
        if PASTA.exists():
            shutil.rmtree(PASTA)
        PASTA.mkdir(parents=True)
        shutil.copy(AQUI / "cpu.py", PASTA)
        shutil.copytree(AQUI / "bc250_smu", PASTA / "bc250_smu", ignore=shutil.ignore_patterns("__pycache__"))
        for p in [PASTA, *PASTA.rglob("*")]:
            os.chown(p, 0, 0)
            p.chmod(0o755 if p.is_dir() else 0o644)
        gravar(UNIDADE, "[Unit]\nDescription=Clock da CPU da BC-250 (CronOS)\n"
                        "Before=" + " ".join(GOVERNADORES) + "\n\n[Service]\nType=oneshot\nRemainAfterExit=yes\n"
                        f"ExecStart=/usr/bin/python3 {PASTA}/cpu.py ligar\nExecStop=/usr/bin/python3 {PASTA}/cpu.py desligar\n\n"
                        "[Install]\nWantedBy=multi-user.target\n")
        if shutil.which("restorecon"):
            subprocess.run(["restorecon", "-R", str(PASTA), str(UNIDADE)], check=False)
        gravar(MARCA, boot())
    AVISO.unlink(missing_ok=True)
    SUSPENSO.unlink(missing_ok=True)
    gravar(CONFIG, f"[overclock]\nfrequency = {mhz}\nscale = {escala}\nmax_temperature = {graus}\n\n")
    systemctl("daemon-reload")
    if not systemctl("enable", SERVICO):
        raise Parar("Os valores foram gravados, mas não consegui ligar o serviço que os aplica ao iniciar o PC.")
    if not alheio:
        systemctl("start", SERVICO)      # para o fim normal do PC ser registrado já nesta vez


def anotar_agora(mhz, mv=0):
    with contextlib.suppress(OSError):
        gravar(AGORA, json.dumps({"boot": boot(), "mhz": mhz, "mv": mv}))


def boot():
    try:
        return (RAIZ / "proc/sys/kernel/random/boot_id").read_text().strip()
    except OSError:
        return "?"


# ---- Quem mais usa a placa ----
@contextlib.contextmanager
def exclusivo():
    """Só um programa pode conversar com a placa por vez. Usa as mesmas travas do Control Center."""
    if (RAIZ / "sys/module/bc250_memory").exists():
        raise Parar("O módulo bc250_memory está lendo a placa e atrapalharia o teste. Descarregue com: sudo modprobe -r bc250_memory")
    coletor = RAIZ / "run/bc250-memory/smu.lock"
    if coletor.exists():
        with open(coletor) as f:
            try:
                fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
            except OSError:
                raise Parar("O bc250-memory.service está usando a placa. Desligue com: sudo systemctl stop bc250-memory.service") from None
    trava = RAIZ / "run/bc250-smu-run.lock"
    trava.parent.mkdir(parents=True, exist_ok=True)
    with open(trava, "a") as f:
        for _ in range(60):
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except OSError:
                time.sleep(0.25)
        else:
            raise Parar("Outro programa da BC-250 está usando a placa. Feche-o e tente de novo.")
        parados = [g for g in GOVERNADORES if systemctl("is-active", "--quiet", g)]
        for g in parados:
            systemctl("stop", g)
        try:
            yield
        except (Parar, KeyboardInterrupt):
            raise
        except Exception as e:
            raise Parar(f"A placa não respondeu como esperado ({e}). Reinicie o PC para garantir os valores de fábrica.") from e
        finally:
            for g in parados:
                systemctl("start", g)


def eh_bc250():
    for d in glob.glob(str(RAIZ / "sys/bus/pci/devices/*")):
        with contextlib.suppress(OSError):
            if (pathlib.Path(d, "vendor").read_text().strip(), pathlib.Path(d, "device").read_text().strip()) == ("0x1002", "0x13fe"):
                return True
    return False


# ---- Comandos ----
def voltar(placa, antes):
    if antes:
        placa.limitar(antes[2])
        placa.aplicar(antes[0], antes[1])
        dizer(f"A CPU voltou para {antes[0]} MHz, como estava.")
        anotar_agora(antes[0])
    else:
        placa.fabrica()
        dizer(f"A CPU voltou ao padrão de fábrica ({FABRICA} MHz).")
        anotar_agora(FABRICA)


def testar(alvo, mv_max, graus, minutos=1, tipo="normal"):
    for v, (a, b), nome in ((alvo, MHZ, "O clock"), (mv_max, MV, "A tensão"), (graus, GRAUS, "A temperatura"), (minutos, MINUTOS, "A duração")):
        if not a <= v <= b:
            raise Parar(f"{nome} precisa ficar entre {a} e {b}.")
    # Com o ajuste suspenso, o que vale agora é o de fábrica: é para ele que se volta.
    antes = ler_config() if systemctl("is-enabled", "--quiet", SERVICO) and not SUSPENSO.exists() else None
    termometro = sensor()
    if not termometro:
        raise Parar("Não achei o sensor de temperatura da CPU. Sem ele o teste não é seguro.")
    carga = Carga(tipo)
    anotar(f"INICIO {boot()} {alvo} {mv_max} {graus} {tipo}")
    dizer(f"Testando a CPU até {alvo} MHz, no máximo {mv_max} mV e {graus} graus.")
    dizer(f"São {SEGUNDOS:.0f} segundos em carga máxima por passo, e {minutos} min no último. Se o PC travar, desligue e ligue: nada fica salvo.")
    dizer()
    with exclusivo(), no_maximo():
        placa = Placa()
        bom = passou = None
        try:
            bom = procurar(placa, carga, termometro, alvo, mv_max, graus, minutos)
            if bom:
                bom = manter(placa, carga, termometro, bom, mv_max, graus, minutos, ((bom[0] - FABRICA) // PASSO + 1) * SEGUNDOS)
                placa.aplicar(bom[0], bom[1])
                passou = True
        finally:
            carga.desligar()
            if not passou:
                voltar(placa, antes)
    if not bom:
        anotar("FIM nada")
        dizer()
        encerrar("Nenhum passo passou. Tente uma tensão ou uma temperatura máxima maior, ou melhore a refrigeração. Nada mudou.")
        return 1
    anotar(f"RESULTADO {bom[0]} {bom[2]} {bom[3]}")
    anotar_agora(bom[0], bom[2])
    dizer()
    dizer(f"Resultado: {bom[0]} MHz com {bom[2]} mV, chegando a {bom[3]} graus.")
    resposta = ""
    try:
        resposta = perguntar(alvo, bom, minutos)
    finally:
        if resposta != "SIM":
            with exclusivo():
                voltar(Placa(), antes)
            anotar("FIM voltou")
    if resposta != "SIM":
        encerrar("O clock da CPU voltou ao que era. Nada foi salvo.")
        return 1
    salvar(bom[0], bom[1], graus)
    anotar(f"FIM salvo {bom[0]}")
    # teste 2: a carga que ocupa o processador de verdade. Até a 1.5.0, ela era leve demais.
    sinal(salvo={"mhz": bom[0], "mv": mv_max, "graus": graus, "teste": 2, "carga": tipo, "quente": bom[3]})
    encerrar(f"Pronto: a CPU usa {bom[0]} MHz, agora e sempre que o PC ligar.")
    return 0


def perguntar(alvo, bom, minutos=1):
    if PELO_SERVICO:
        sinal(pergunta={"tipo": "cpu", "alvo": alvo, "mhz": bom[0], "mv": bom[2], "graus": bom[3], "duracao": minutos, "minutos": 60})
        pronto, _, _ = select.select([sys.stdin], [], [], 3600)
        return sys.stdin.readline().strip().upper() if pronto else ""
    dizer("Já está valendo, mas só até reiniciar. Este teste é curto: vá jogar algo pesado por alguns minutos e volte aqui.")
    dizer()
    dizer("Funcionou bem? Digite SIM para usar sempre. Outra resposta desfaz (60 minutos para responder): ", "")
    # 60 minutos: dá tempo de jogar um pouco antes de decidir.
    pronto, _, _ = select.select([sys.stdin], [], [], 3600)
    return sys.stdin.readline().strip().upper() if pronto else ""


def fabrica():
    systemctl("disable", "--now", SERVICO)
    with exclusivo():
        Placa().fabrica()
    for x in (AVISO, MARCA, SUSPENSO):
        x.unlink(missing_ok=True)
    anotar_agora(FABRICA)
    if CONFIG.exists():
        os.replace(CONFIG, CONFIG.with_name(CONFIG.name + ".desligado"))
    anotar("FIM fabrica")
    encerrar("Pronto: a CPU voltou aos valores de fábrica, agora e ao ligar o PC.")
    return 0


def reaplicar():
    c = ler_config()
    if not c:
        raise Parar("Não há um clock salvo para aplicar. Faça o teste de novo.")
    with exclusivo():
        placa = Placa()
        placa.limitar(c[2])
        placa.aplicar(c[0], c[1])
    for x in (AVISO, SUSPENSO):
        x.unlink(missing_ok=True)
    anotar_agora(c[0])
    if UNIDADE.exists():
        if "cronos-cpu" in UNIDADE.read_text(errors="replace"):
            gravar(MARCA, boot())
        systemctl("enable", SERVICO)
        systemctl("start", SERVICO)
    encerrar(f"Pronto: a CPU usa {c[0]} MHz, agora e sempre que o PC ligar.")
    return 0


def ligar():
    c = ler_config()
    if not c:
        dizer("Configuração ausente ou fora dos limites: nada foi mudado.")
        return 1
    if SUSPENSO.exists():
        dizer("O clock salvo está à espera de confirmação, porque o PC desligou de repente. Nada foi mudado.")
        return 0
    if MARCA.exists() and MARCA.read_text().strip() == boot():
        return 0                          # já está valendo desde que o PC ligou
    if MARCA.exists():
        # O PC não desligou direito da última vez: pode ter travado por causa disto.
        # O que está salvo continua salvo. Só não é aplicado sozinho até a pessoa dizer que pode.
        gravar(AVISO, str(c[0]))
        gravar(SUSPENSO, str(c[0]))
        MARCA.unlink()
        anotar_agora(FABRICA)
        dizer("O PC desligou de repente da última vez. O clock da CPU ficou no padrão até você aplicar de novo.")
        return 0
    gravar(MARCA, boot())
    placa = Placa()
    placa.limitar(c[2])
    placa.aplicar(c[0], c[1])
    anotar_agora(c[0])
    return 0


def desligar():
    MARCA.unlink(missing_ok=True)
    return 0


def main(a):
    if os.geteuid() != 0:
        raise Parar("Precisa de administrador (sudo).")
    if a[:1] == ["desligar"]:
        return desligar()
    if not eh_bc250():
        raise Parar("Este computador não é uma BC-250. Nada foi mudado.")
    if a[:1] == ["testar"] and len(a) in (4, 5, 6) and all(x.isdigit() for x in a[1:5]) and a[5:] in ([], ["normal"], ["maxima"]):
        return testar(*map(int, a[1:5]), *a[5:])
    if a == ["fabrica"]:
        return fabrica()
    if a == ["reaplicar"]:
        return reaplicar()
    if a == ["ligar"]:
        return ligar()
    print(__doc__)
    return 2


SINAIS = (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)


def _sinal(*_):
    # Um sinal basta. O segundo não pode interromper a volta aos valores de antes.
    for s in SINAIS:
        signal.signal(s, signal.SIG_IGN)
    raise KeyboardInterrupt


if __name__ == "__main__":
    # Fechar o Terminal ou apertar Ctrl+C também desfaz o que estava em teste.
    for s in SINAIS:
        signal.signal(s, _sinal)
    try:
        sys.exit(main(sys.argv[1:]))
    except Parar as e:
        anotar(f"ERRO {e}")
        dizer()
        encerrar(str(e))
        sys.exit(1)
    except KeyboardInterrupt:
        anotar("FIM cancelado")
        dizer()
        encerrar("Cancelado. O clock da CPU voltou ao que era.")
        sys.exit(130)
    except Exception as e:
        anotar(f"ERRO {type(e).__name__}: {e}")
        dizer()
        encerrar(f"Erro inesperado: {type(e).__name__}: {e}")
        sys.exit(1)
