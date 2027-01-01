#!/usr/bin/python3
"""A animação de inicialização do CronOS: o logo, do começo do boot até o modo de jogo abrir.

Desenha direto na tela do kernel (/dev/fb0). Nada espera por este programa e ele não mexe na imagem de boot: se não houver
tela, se ela for de um tipo desconhecido ou se algo der errado, ele só sai, e o PC liga como sempre.
"""
import contextlib
import fcntl
import lzma
import os
import pathlib
import signal
import struct
import sys
import time

AQUI = pathlib.Path(__file__).resolve().parent
TELA, TERMINAL = "/dev/fb0", "/dev/tty1"
ABRIU = "/sys/fs/cgroup/system.slice/greetd.service"     # o modo de jogo está abrindo
FBIOGET_VSCREENINFO, FBIOGET_FSCREENINFO, KDSETMODE, KD_TEXTO, KD_GRAFICO = 0x4600, 0x4602, 0x4B3A, 0, 1
PASSO, LIMITE = 1 / 25, 60


def esperar(caminho, segundos):
    fim = time.monotonic() + segundos
    while not os.path.exists(caminho):
        if time.monotonic() > fim or os.path.exists(ABRIU):
            return False
        time.sleep(0.05)
    return True


class Tela:
    def __init__(self, caminho=TELA):
        self.f = os.open(caminho, os.O_RDWR | os.O_CLOEXEC)
        v = struct.unpack_from("<17I", fcntl.ioctl(self.f, FBIOGET_VSCREENINFO, bytes(160)))
        self.larga, self.alta, self.ox, self.oy, bits, cores = v[0], v[1], v[4], v[5], v[6], v[8:17]
        self.linha = struct.unpack_from("<I", fcntl.ioctl(self.f, FBIOGET_FSCREENINFO, bytes(80)), 48)[0]
        # Vermelho, verde e azul: onde começa e quantos bits. Só o formato comum, de 8 bits cada.
        self.onde = [cores[i * 3] // 8 for i in range(3)]
        if bits != 32 or any(cores[i * 3 + 1] != 8 or cores[i * 3] % 8 for i in range(3)) or self.linha < self.larga * 4:
            raise OSError("formato de tela desconhecido")

    def por(self, x, y, largura, pontos):
        """pontos: já no formato da tela, uma linha depois da outra."""
        n = largura * 4
        for i in range(0, len(pontos), n):
            os.pwrite(self.f, pontos[i:i + n], (self.oy + y + i // n) * self.linha + (self.ox + x) * 4)


def carregar(alta, pasta=AQUI):
    tem = sorted(int(p.stem.split("-")[1]) for p in pasta.glob("abertura-*.xz"))
    melhor = max((a for a in tem if a <= alta * 1.05), default=tem[0])
    d = lzma.decompress((pasta / f"abertura-{melhor}.xz").read_bytes())
    marca, _, larga, alto, desenho, volta = struct.unpack_from("<4s5H", d)
    if marca != b"CAB1" or len(d) != 14 + 768 + larga * alto * (desenho + volta):
        raise OSError("animação estragada")
    return larga, alto, desenho, volta, d[14:782], memoryview(d)[782:]


def animar(tela, parar, limite=LIMITE):
    """Desenha até parar() responder sim. Devolve se foi por isso, e não pelo tempo."""
    larga, alto, desenho, volta, paleta, dados = carregar(tela.alta)
    if larga > tela.larga or alto > tela.alta:
        return False
    troca = [paleta[i::3] for i in range(3)]
    x, y = (tela.larga - larga) // 2, (tela.alta - larga) // 2 - larga // 12
    fundo = bytearray(4)
    for c in range(3):
        fundo[tela.onde[c]] = paleta[c]
    faixa = bytes(fundo) * tela.larga
    for l in range(tela.alta):
        tela.por(0, l, tela.larga, faixa)
    n, prontos, inicio = larga * alto, {}, time.monotonic()
    while time.monotonic() - inicio < limite:
        # O quadro é o da hora: em um boot pesado ela pula, mas não atrasa.
        k = int((time.monotonic() - inicio) / PASSO)
        q = k if k < desenho else desenho + (k - desenho) % volta
        feito = prontos.get(q)
        if feito is None:
            cru, ponto = bytes(dados[q * n:(q + 1) * n]), bytearray(n * 4)
            for c in range(3):
                ponto[tela.onde[c]::4] = cru.translate(troca[c])
            feito = bytes(ponto)
            if q >= desenho:
                prontos[q] = feito
        tela.por(x, y, larga, feito)
        if parar():
            return True
        time.sleep(max(0.002, inicio + (k + 1) * PASSO - time.monotonic()))
    return False


def main():
    if not esperar(TELA, 15):
        return 0
    tela, t, abriu = Tela(), None, False

    def sair(*_):
        raise KeyboardInterrupt
    for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(s, sair)
    try:
        with contextlib.suppress(OSError):
            t = os.open(TERMINAL, os.O_RDWR | os.O_NOCTTY | os.O_CLOEXEC)
            fcntl.ioctl(t, KDSETMODE, KD_GRAFICO)           # o cursor e os textos do kernel param de aparecer por cima
        # Quando o greetd começa, a tela e o terminal são dele: sai sem mexer em nada.
        abriu = animar(tela, lambda: os.path.exists(ABRIU))
    except KeyboardInterrupt:
        pass
    finally:
        if t is not None and not abriu:
            with contextlib.suppress(OSError):
                fcntl.ioctl(t, KDSETMODE, KD_TEXTO)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as e:
        print(f"Sem a animação: {e}", flush=True)
        sys.exit(0)
