#!/usr/bin/env python3
"""Cria os sons dos temas de época (dados/sons/<tema>-*.wav). São sintetizados aqui: nada foi gravado de um console.
Uso: python3 empacotar/sons.py"""
import math
import pathlib
import random
import struct
import wave

HZ, DEST = 48000, pathlib.Path(__file__).resolve().parent.parent / "dados/sons"


def nota(dur, f, corpo=((1, 1.0),), queda=12.0, ataque=0.003, desliza=0.0, chiado=0.0, atraso=0.0, lado=0.0):
    """Uma voz: frequência, harmônicos, quanto tempo leva para sumir, quanto a altura escorrega."""
    r, n, fase, ant, saida = random.Random(5), int(HZ * dur), 0.0, 0.0, []
    for i in range(n):
        t = i / HZ - atraso
        if t < 0:
            saida.append((0.0, 0.0)); continue
        fase += 2 * math.pi * f * (1 + desliza * math.exp(-t * 30)) / HZ
        env = min(1, t / ataque) * math.exp(-t * queda) * min(1, (n - i) / (HZ * 0.01))
        ant += 0.25 * (r.uniform(-1, 1) - ant)
        v = env * (sum(a * math.sin(fase * h) for h, a in corpo) + chiado * ant * math.exp(-t * 60))
        saida.append((v * (1 - max(0, lado)), v * (1 + min(0, lado))))
    return saida


def gravar(nome, vozes, pico):
    n = max(len(v) for v in vozes)
    s = [(sum(v[i][0] for v in vozes if i < len(v)), sum(v[i][1] for v in vozes if i < len(v))) for i in range(n)]
    k = pico * 32767 / max(max(abs(a), abs(b)) for a, b in s)
    with wave.open(str(DEST / f"{nome}.wav"), "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(HZ)
        w.writeframes(b"".join(struct.pack("<hh", int(a * k), int(b * k)) for a, b in s))


SINO = ((1, 1.0), (2.76, 0.35), (5.4, 0.12))
# Núcleo: grave e metálico, como uma máquina acordando
gravar("nucleo-mover", [nota(.16, 150, ((1, 1), (2, .5), (3.02, .3)), 26, desliza=.5, chiado=1.2)], .5)
gravar("nucleo-selecionar", [nota(.5, 98, ((1, 1), (2, .6), (3.01, .35), (4.98, .15)), 8, desliza=1.2, chiado=1.5), nota(.5, 392, SINO, 9, atraso=.05)], .6)
# Lâminas: um deslize macio e um toque limpo
gravar("laminas-mover", [nota(.13, 620, ((1, .5), (2, .1)), 40, desliza=-.25, chiado=2.2)], .42)
gravar("laminas-selecionar", [nota(.4, 660, ((1, 1), (2, .2)), 13, chiado=.8), nota(.4, 990, ((1, .8), (2, .15)), 11, atraso=.06)], .5)
# Cinza: ondas simples, de chip antigo
QUADRADA = ((1, 1), (3, .33), (5, .2), (7, .14))
gravar("cinza-mover", [nota(.07, 880, QUADRADA, 34, .001)], .28)
gravar("cinza-selecionar", [nota(.3, 659, QUADRADA, 22, .001), nota(.3, 1319, QUADRADA, 14, .001, atraso=.07)], .32)
# Cristal: vidro
gravar("cristal-mover", [nota(.22, 1568, SINO, 24, lado=-.4), nota(.22, 1576, SINO, 26, lado=.4)], .36)
gravar("cristal-selecionar", [nota(.9, 1047, SINO, 7, lado=-.5), nota(.9, 1568, SINO, 6, atraso=.07, lado=.5), nota(.9, 2093, SINO, 7, atraso=.14)], .45)
# Onda: discreto e abafado
gravar("onda-mover", [nota(.1, 330, ((1, 1), (2, .12)), 45, .004, chiado=.5)], .4)
gravar("onda-selecionar", [nota(.45, 392, ((1, 1), (2, .15)), 12, .006), nota(.45, 587, ((1, .7), (2, .1)), 10, .01, atraso=.05)], .48)
