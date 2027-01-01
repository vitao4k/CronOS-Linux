#!/usr/bin/env python3
"""Desenha a animação de inicialização: dados/servico/abertura-*.xz, um para cada altura de tela. Quem a mostra é o abertura.py.
Rode de novo só se mudar o desenho. Precisa do Pillow. São DESENHO quadros do logo se formando e VOLTA_N da luz dando a volta.
"""
import lzma
import math
import pathlib
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

AQUI = pathlib.Path(__file__).resolve().parent.parent
DESENHO, VOLTA_N = 26, 40                    # 25 por segundo
L, Z = 360, 3                                # tamanho final, e quantas vezes maior se desenha
COR, FUNDO = (79, 203, 226), (5, 10, 18)
U = L * Z / 34                               # a marca tem 24 de largura, e sobra espaço para o brilho
A0 = math.degrees(math.atan2(5.9, 6.7))      # as pontas do anel, na abertura da direita
VOLTA = 360 - 2 * A0


def ponto(x, y):
    return (L * Z / 2 + (x - 12) * U, L * Z / 2 + (y - 12) * U)


def no_anel(t):
    """t de 0 a 1, da ponta de cima até a de baixo, pela esquerda."""
    a = math.radians(-A0 - VOLTA * t)
    return ponto(12 + 9 * math.cos(a), 12 + 9 * math.sin(a))


def bola(d, c, r, cor):
    d.ellipse((c[0] - r, c[1] - r, c[0] + r, c[1] + r), fill=cor)


def suave(t):
    t = min(1, max(0, t))
    return 1 - (1 - t) ** 3


def quadro(anel, seta, olho, luz=None, brilho=0.0):
    forma = Image.new("L", (L * Z, L * Z), 0)
    d = ImageDraw.Draw(forma)
    if anel > 0:
        for i in range(int(700 * anel) + 1):
            bola(d, no_anel(i / 700), 1.35 * U, 255)
    if seta > 0:
        c = ponto(12.3, 12)
        p = [(c[0] + (x - c[0]) * seta, c[1] + (y - c[1]) * seta) for x, y in (ponto(10, 8.2), ponto(10, 15.8), ponto(16.3, 12))]
        d.polygon(p, fill=255)
        for i in range(3):
            d.line((p[i], p[(i + 1) % 3]), fill=255, width=max(1, int(1.2 * U * seta)))
            bola(d, p[i], 0.6 * U * seta, 255)
    if olho > 0:
        bola(d, ponto(20.9, 12), 1.45 * U * olho, 255)
    claro = Image.new("L", forma.size, 0)
    if luz is not None:
        dl = ImageDraw.Draw(claro)
        for i in range(60):                  # a cauda, da mais fraca para a mais forte
            t = luz - 0.20 * (1 - i / 59)
            if 0 <= t <= 1:
                bola(dl, no_anel(t), 1.35 * U, int(255 * (i / 59) ** 1.6))
        claro = claro.filter(ImageFilter.GaussianBlur(0.35 * U))
        claro = Image.composite(claro, Image.new("L", forma.size, 0), forma)
    halo = forma.filter(ImageFilter.GaussianBlur(1.6 * U)).point(lambda v: int(v * (0.30 + 0.25 * brilho)))
    img = Image.new("RGB", forma.size, FUNDO)
    img.paste(COR, mask=halo)
    img.paste(COR, mask=forma)
    img.paste((236, 252, 255), mask=claro)
    return img.resize((L, L), Image.LANCZOS)


def main():
    """Cada tamanho de tela em um arquivo: cabeçalho, paleta e os quadros, um byte por ponto. Juntos, comprimem muito bem."""
    global L, U
    for altura, L in ((720, 240), (1080, 360), (1440, 480), (2160, 720)):
        U = L * Z / 34
        alto = L * 210 // 180                     # o logo e, embaixo, o nome
        f = ImageFont.truetype(str(AQUI / "dados/fontes/Inter-Bold.otf"), L * Z * 44 // 360)

        def tela(logo, nome):
            t = Image.new("RGB", (L, alto), FUNDO)
            t.paste(logo, (0, 0))
            if nome > 0:
                m = Image.new("L", (L * Z, 64 * L * Z // 360), 0)
                ImageDraw.Draw(m).text((m.width / 2, m.height / 2), "CronOS", font=f, fill=int(255 * nome), anchor="mm")
                m = m.resize((L, 64 * L // 360), Image.LANCZOS)
                t.paste((238, 246, 250), (0, L - L // 18), m)
            return t
        quadros = []
        for i in range(DESENHO):
            t = i / (DESENHO - 1)
            pulo = suave((t - 0.55) / 0.35)
            quadros.append(tela(quadro(suave(t / 0.7), pulo * (1 + 0.12 * math.sin(math.pi * min(1, pulo))), suave((t - 0.8) / 0.2)), suave((t - 0.5) / 0.5)))
        for i in range(VOLTA_N):
            t = i / VOLTA_N
            quadros.append(tela(quadro(1, 1, 1, luz=-0.02 + 1.24 * t, brilho=0.5 - 0.5 * math.cos(2 * math.pi * t)), 1))
        # Uma paleta só, tirada de quadros de todas as partes. A cor 0 é o fundo, exata: sem ela aparece um quadrado em volta.
        juntos = Image.new("RGB", (L * 4, alto))
        for k, q in enumerate((DESENHO // 2, DESENHO - 1, DESENHO + 10, DESENHO + 24)):
            juntos.paste(quadros[q], (L * k, 0))
        base = juntos.quantize(255, dither=Image.Dither.NONE).getpalette()[:765]
        paleta = Image.new("P", (1, 1))
        paleta.putpalette([*FUNDO, *base])
        dados = b"".join(q.quantize(palette=paleta, dither=Image.Dither.NONE).tobytes() for q in quadros)
        cab = struct.pack("<4s5H", b"CAB1", altura, L, alto, DESENHO, VOLTA_N)
        (AQUI / f"dados/servico/abertura-{altura}.xz").write_bytes(lzma.compress(cab + bytes([*FUNDO, *base]) + dados, preset=9))
    return 0


if __name__ == "__main__":
    sys.exit(main())
