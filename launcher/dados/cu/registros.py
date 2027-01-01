#!/usr/bin/python3 -IB
"""Lê e escreve os três registradores que ligam as unidades (CUs) da GPU da BC-250. Só eles, e só nesta placa.

O bc250-cu-live-manager pede isso ao programa umr, da AMD. Aqui estão só as duas funções que ele usa, com os mesmos
argumentos, pela mesma porta do kernel (amdgpu_regs2, no debugfs). Assim nada mais precisa ser instalado.

  registros.py conferir                                    a placa é a certa e responde?
  registros.py [-i N] -r ASIC.REGISTRADOR [-b SE SH INST]  lê
  registros.py [-i N] -w ASIC.REGISTRADOR VALOR [-b …]     escreve
"""
import fcntl
import glob
import os
import struct
import sys

PASTA = "/sys/kernel/debug/dri"
ASIC = "cyan_skillfish.gfx1013"
# Endereços: gc_10_1_0_offset.h e cyan_skillfish_ip_offset.h, do kernel. O segundo número é o maior valor aceito na escrita.
B0, B1 = 0x1260, 0xA000
REGISTRADORES = {
    "mmCC_GC_SHADER_ARRAY_CONFIG": (B0 + 0x100F, 0),
    "mmSPI_PG_ENABLE_STATIC_WGP_MASK": (B0 + 0x1277, 0x1F),
    "mmRLC_PG_ALWAYS_ON_WGP_MASK": (B1 + 0x4C53, 0x1F),
}
GB_ADDR_CONFIG = B0 + 0x13DE
ESTADO = 0xC0282000            # AMDGPU_DEBUGFS_REGS2_IOC_SET_STATE: _IOWR(0x20, 0, 10 números de 32 bits)
TODOS = 0xFFFFFFFF


class Erro(Exception):
    pass


def configuracao(pasta):
    """O que o driver sabe da placa: (modelo, GB_ADDR_CONFIG)."""
    with open(pasta + "/amdgpu_gca_config", "rb", buffering=0) as f:
        d = f.read(4 * 64)
    n = struct.unpack(f"<{len(d) // 4}I", d)
    if len(n) < 30 or n[0] < 3:
        raise Erro("o driver de vídeo não informou o modelo da placa.")
    return n[29], n[22]


def achar(numero=None):
    pastas = [f"{PASTA}/{numero}"] if numero is not None else sorted(glob.glob(PASTA + "/[0-9]*"))
    negado = False
    for p in pastas:
        try:
            modelo, ref = configuracao(p)
        except PermissionError:
            negado = True
            continue
        except (OSError, Erro):
            continue
        if modelo == 0x13FE:
            return p, ref
    if negado:
        raise Erro("o kernel bloqueou o acesso à placa. Isso acontece com o Secure Boot ligado na BIOS.")
    raise Erro("não achei a placa da BC-250 no driver de vídeo.")


class Porta:
    def __init__(self, numero=None):
        pasta, ref = achar(numero)
        try:
            self.f = os.open(pasta + "/amdgpu_regs2", os.O_RDWR)
        except PermissionError:
            raise Erro("o kernel bloqueou o acesso à placa. Isso acontece com o Secure Boot ligado na BIOS.") from None
        # Este registrador tem um valor que o próprio driver grava. Se não bater, os endereços não são os desta placa.
        if (self.ler(GB_ADDR_CONFIG) ^ ref) & 0xFF:
            raise Erro("a placa não respondeu como o esperado. Nada foi mudado.")

    def banco(self, b):
        se, sh, inst = b or (0, 0, 0)
        fcntl.ioctl(self.f, ESTADO, struct.pack("<10I", 0, int(b is not None), 0, se, sh, inst, 0, 0, 0, 0))

    def ler(self, reg, b=None):
        self.banco(b)
        d = os.pread(self.f, 4, reg * 4)
        if len(d) != 4:
            raise Erro("a placa não respondeu.")
        return struct.unpack("<I", d)[0]

    def escrever(self, reg, valor, b=None):
        self.banco(b)
        if os.pwrite(self.f, struct.pack("<I", valor), reg * 4) != 4:
            raise Erro("a placa não aceitou a mudança.")


def main(a):
    if a == ["conferir"]:
        p = Porta()
        for se in (0, 1):
            for sh in (0, 1):
                p.ler(REGISTRADORES["mmSPI_PG_ENABLE_STATIC_WGP_MASK"][0], (se, sh, TODOS))
        return
    numero = b = acao = valor = None
    a = list(a)
    try:
        while a:
            o = a.pop(0)
            if o == "-i":
                numero = int(a.pop(0))
            elif o in ("-r", "-w") and not acao:
                acao, caminho = o, a.pop(0)
                valor = int(a.pop(0), 0) if o == "-w" else None
            elif o == "-b":
                b = (int(a.pop(0), 0), int(a.pop(0), 0), int(a.pop(0), 0) if a and not a[0].startswith("-") else TODOS)
            else:
                raise ValueError
        asic, nome = caminho.rsplit(".", 1)
        reg, maior = REGISTRADORES[nome]
        if asic != ASIC or (numero is not None and numero < 0) or (b and (b[0] not in (0, 1) or b[1] not in (0, 1) or b[2] != TODOS)):
            raise ValueError
    except (ValueError, IndexError, KeyError, NameError):
        raise Erro("pedido que este programa não atende.") from None
    if acao == "-w" and not 0 <= valor <= maior:
        raise Erro("valor fora do permitido. Nada foi mudado.")
    p = Porta(numero)
    if acao == "-r":
        print(f"{caminho} => 0x{p.ler(reg, b):08x}")
    else:
        p.escrever(reg, valor, b)


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except (Erro, OSError) as e:
        print(f"[ERROR] {e}")
        sys.exit(1)
