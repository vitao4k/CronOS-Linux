#!/usr/bin/python3
"""Teste da tensão da GPU da BC-250, um safe point de cada vez.

Para o governador da GPU, prende a placa em cada frequência com a tensão pedida e a ocupa com contas e desenhos de
resultado conhecido (carga-gpu). Conta ou desenho errado é o que aparece na tela como artefato: aí sobe de 5 em 5 mV até passar.
Durante a carga, lê a tensão real. A recomendada é a lida mais 5 mV, e nunca menos do que a que passou.

  tensao.py testar SEGUNDOS pontos|maximo MHZ:MV MHZ:MV ...
      pontos: cada tensão é ajustada sozinha. maximo: só a do último ponto; as outras acompanham na mesma proporção.

Nada é gravado aqui: no fim, a placa volta ao governador, e quem decide o que salvar é o serviço de ajustes.
"""
import contextlib
import os
import pathlib
import pwd
import signal
import subprocess
import sys
import time

AQUI = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(AQUI))
import cpu  # noqa: E402  a mesma conversa com a placa, as mesmas travas e os mesmos recados
from cpu import RAIZ, Parar, anotar, dizer, encerrar, sinal  # noqa: E402

MHZ, MV, PASSO, FOLGA, CALOR = (350, 2230), (700, 1125), 5, 5, 92
QUEDAS = 3                                   # depois de tantos reinícios da placa no mesmo teste, desiste
TESTE = str(RAIZ) != "/"


class Placa(cpu.Placa):
    mhz = 0

    def prender(self, mhz, mv):
        # Subindo, primeiro a tensão. Descendo, primeiro a frequência: nunca há um instante com tensão de menos.
        if mhz < self.mhz:
            self.pedir(self.smu.force_gfx_freq, mhz)
            self.pedir(self.smu.force_gfx_vid, mv)
        else:
            self.pedir(self.smu.force_gfx_vid, mv)
            self.pedir(self.smu.force_gfx_freq, mhz)
        self.mhz = mhz

    def soltar(self):
        for f in (self.smu.unforce_gfx_freq, self.smu.unforce_gfx_vid):
            with contextlib.suppress(Exception):
                self.pedir(f)

    def tensao_gpu(self):
        return int(self.pedir(self.smu.q3_0x37_get_current_gpu_voltage))


def sensor():
    for n in RAIZ.glob("sys/class/hwmon/hwmon*/name"):
        with contextlib.suppress(OSError, ValueError):
            if n.read_text().strip() == "amdgpu":
                t = n.with_name("temp1_input")
                int(t.read_text())
                return t
    return None


def quem():
    """A conta roda com o usuário que pediu, e não como administrador."""
    uid = os.environ.get("CRONOS_UID", "")
    if os.geteuid() == 0 and uid.isdigit() and int(uid) > 0:
        with contextlib.suppress(KeyError):
            d = pwd.getpwuid(int(uid))
            return {"user": d.pw_uid, "group": d.pw_gid, "extra_groups": os.getgrouplist(d.pw_name, d.pw_gid)}
    return {}


def ocupar(placa, termometro, mhz, mv, segundos, feito, total):
    """Devolve (motivo, tensão lida, graus). Motivo vazio = passou; "conta" = saiu errado; "travou" = a placa reiniciou."""
    placa.prender(mhz, mv)
    time.sleep(0 if TESTE else 0.3)
    p = subprocess.Popen([str(AQUI / "carga-gpu"), str(segundos)], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True, **quem())
    lidas, quente, inicio = [], 0, time.monotonic()
    try:
        while p.poll() is None:
            time.sleep(0.05 if TESTE else 0.25)
            passou = time.monotonic() - inicio
            # No primeiro segundo o programa ainda está abrindo, e a placa, parada.
            if passou > (0.1 if TESTE else min(1.5, segundos / 4)):
                lidas.append(placa.tensao_gpu())
            with contextlib.suppress(OSError, ValueError):
                quente = max(quente, round(int(termometro.read_text()) / 1000))
            if quente >= CALOR:
                return "calor", 0, quente
            if passou > segundos + 60:
                return "travou", 0, quente
            sinal(pct=min(99, round(100 * (feito + min(passou, segundos)) / total)),
                  texto=f"{mhz} MHz com {mv} mV" + (f"  •  lendo {lidas[-1]} mV" if lidas else "") + (f"  •  {quente} graus" if quente else ""))
        saida = p.stdout.read().strip()
    finally:
        if p.poll() is None:
            with contextlib.suppress(OSError):
                os.killpg(p.pid, signal.SIGKILL)
            with contextlib.suppress(subprocess.TimeoutExpired):
                p.wait(timeout=5)
    if p.returncode == 4:
        raise Parar("O teste da placa de vídeo não abriu: " + (saida.splitlines() or ["?"])[-1])
    # A maior leitura que se repetiu: uma sozinha pode ser um pico.
    lidas.sort()
    lida = lidas[-2] if len(lidas) > 2 else lidas[-1] if lidas else 0
    return {0: "", 2: "conta"}.get(p.returncode, "travou"), lida, quente


def proporcao(pontos, mv):
    """A mesma curva, com outra tensão no último ponto."""
    topo = pontos[-1][1]
    if topo <= MV[0]:
        return [(f, mv if f == pontos[-1][0] else v) for f, v in pontos]
    return [(f, round(MV[0] + (v - MV[0]) * (mv - MV[0]) / (topo - MV[0]))) for f, v in pontos]


def recomendar(modo, pontos, medidas):
    """medidas: {MHz: (passou, lida)}. A tensão nunca cai quando a frequência sobe."""
    def melhor(f):
        passou, lida = medidas[f]
        # Leitura que não faz sentido não vira recomendação.
        return min(MV[1], max(passou, lida + FOLGA if abs(lida - passou) <= 100 else passou))
    if modo == "maximo":
        r = proporcao(pontos, melhor(pontos[-1][0]))
        r = [(f, max(v, medidas[f][0])) for f, v in r]
    else:
        r = [(f, melhor(f)) for f, _ in pontos]
    piso, l = MV[0], []
    for f, v in r:
        piso = max(piso, v)
        l.append((f, piso))
    return l


def testar(segundos, modo, pontos):
    termometro = sensor()
    if not termometro:
        raise Parar("Não achei o sensor de temperatura da GPU. Sem ele o teste não é seguro.")
    if (RAIZ / "run/cronos/jogo.json").exists():
        raise Parar("Há um jogo aberto. Feche-o antes de testar a tensão.")
    pedidos, atual = dict(pontos), list(pontos)
    tempo = lambda i: segundos * (3 if i == len(pontos) - 1 else 1)          # o último é o mais difícil
    total = sum(tempo(i) for i in range(len(pontos)))
    medidas, quedas, feito, quente = {}, 0, 0, 0
    anotar(f"INICIO {cpu.boot()} {modo} " + " ".join(f"{f}:{v}" for f, v in pontos))
    dizer(f"Testando {len(pontos)} pontos, até {pontos[-1][0]} MHz. Se o PC travar, desligue e ligue: nada fica salvo.")
    with cpu.exclusivo():
        placa = Placa()
        try:
            for i, (mhz, _) in enumerate(pontos):
                while True:
                    mv = atual[i][1]
                    anotar(f"TESTANDO {mhz} {mv}")
                    dizer(f"  {mhz} MHz com {mv} mV ... ", "")
                    motivo, lida, graus = ocupar(placa, termometro, mhz, mv, tempo(i), feito, total)
                    quente = max(quente, graus)
                    if not motivo:
                        break
                    if motivo == "calor":
                        dizer(f"parei: {graus} graus.")
                        raise Parar(f"A GPU chegou a {graus} graus em {mhz} MHz. Melhore a refrigeração ou baixe a frequência máxima. Nada mudou.")
                    quedas += motivo == "travou"
                    dizer("a placa travou." if motivo == "travou" else "saiu errado (artefato).")
                    anotar(f"FALHOU {motivo} {mhz} {mv}")
                    if quedas >= QUEDAS:
                        raise Parar(f"A placa travou {quedas} vezes, a última em {mhz} MHz com {mv} mV. Escolha uma tensão maior ou uma frequência menor. Nada mudou.")
                    if mv >= MV[1]:
                        raise Parar(f"{mhz} MHz falhou até com {MV[1]} mV, que é o limite. Escolha uma frequência máxima menor. Nada mudou.")
                    if motivo == "travou":
                        time.sleep(0 if TESTE else 4)          # o driver está religando a placa
                        placa.mhz = 0
                    novo = min(MV[1], mv + PASSO)
                    if modo == "maximo":
                        # Sobe a do topo até este ponto também subir.
                        topo = atual[-1][1]
                        while topo < MV[1] and proporcao(pontos, topo)[i][1] < novo:
                            topo += 1
                        atual = proporcao(pontos, topo)
                        atual = [(f, max(v, novo) if n >= i else v) for n, (f, v) in enumerate(atual)]
                    else:
                        atual = [(f, max(v, novo) if n >= i else v) for n, (f, v) in enumerate(atual)]
                medidas[mhz] = (mv, lida)
                feito += tempo(i)
                anotar(f"PASSOU {mhz} {mv} {lida} {graus}")
                dizer(f"passou. Lida: {lida} mV, {graus} graus.")
        finally:
            placa.soltar()
    r = dict(recomendar(modo, pontos, medidas))
    sinal(salvo={"graus": quente, "pontos": [{"mhz": f, "pedida": pedidos[f], "passou": medidas[f][0], "lida": medidas[f][1], "recomendada": r[f]} for f, _ in pontos]})
    encerrar("Teste terminado.")
    return 0


def ler_pontos(l):
    p = []
    for x in l:
        f, _, v = x.partition(":")
        if not (f.isdigit() and v.isdigit()):
            raise Parar("Ponto inválido.")
        p.append((int(f), int(v)))
    bom = 2 <= len(p) <= 24 and all(MHZ[0] <= f <= MHZ[1] and MV[0] <= v <= MV[1] for f, v in p) and all(a[0] < b[0] and a[1] <= b[1] for a, b in zip(p, p[1:]))
    if not bom:
        raise Parar("A tabela de tensão não é válida.")
    return p


def main(a):
    if os.geteuid() != 0:
        raise Parar("Precisa de administrador.")
    if not cpu.eh_bc250():
        raise Parar("Este computador não é uma BC-250. Nada foi mudado.")
    if len(a) >= 5 and a[0] == "testar" and a[1].isdigit() and 1 <= int(a[1]) <= 300 and a[2] in ("pontos", "maximo"):
        return testar(int(a[1]), a[2], ler_pontos(a[3:]))
    print(__doc__)
    return 2


if __name__ == "__main__":
    for s in cpu.SINAIS:
        signal.signal(s, cpu._sinal)
    try:
        sys.exit(main(sys.argv[1:]))
    except Parar as e:
        anotar(f"ERRO {e}")
        encerrar(str(e))
        sys.exit(1)
    except KeyboardInterrupt:
        anotar("FIM cancelado")
        encerrar("Cancelado. A tensão da GPU voltou ao que era.")
        sys.exit(130)
    except Exception as e:
        anotar(f"ERRO {type(e).__name__}: {e}")
        encerrar(f"Erro inesperado: {type(e).__name__}: {e}")
        sys.exit(1)
