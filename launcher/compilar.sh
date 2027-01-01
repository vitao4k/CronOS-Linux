#!/usr/bin/env bash
# Compila e abre o launcher, sem instalar nada no sistema. Use: ./compilar.sh [opções do launcher, ex.: --janela]
set -euo pipefail
cd "$(dirname "$0")"
# Epic e GOG: baixa o Legendary e o gogdl testados. Sem internet, o resto funciona.
F=""
if ./empacotar/ferramentas-lojas.sh build/ferramentas; then F="$PWD/build/ferramentas"; else echo "Sem Epic e GOG por enquanto." >&2; fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPASTA_FERRAMENTAS="$F"
cmake --build build --parallel "$(nproc)"
cmake --install build --prefix "$PWD/build/pronto" >/dev/null
exec ./build/pronto/bin/cronos-launcher "$@"
