#!/usr/bin/env bash
# Baixa o Legendary (Epic) e o gogdl (GOG) nas versões testadas. Uso: ferramentas-lojas.sh PASTA
# A soma confere que cada arquivo é exatamente aquele.
set -euo pipefail
P="$1"
mkdir -p "$P"
loja() {
  [ -s "$P/$3" ] || curl -fL -o "$P/$3" "https://github.com/$1/releases/download/$2"
  echo "$4  $P/$3" | sha256sum -c --quiet || { rm -f "$P/$3"; echo "ERRO: $3 veio alterado ou corrompido" >&2; exit 1; }
  chmod 755 "$P/$3"
}
loja legendary-gl/legendary 0.21.1/legendary_linux_x64 legendary dbed33bbe96031e65858233e4badf0a1d401bb6cb0cc995d1237cf3a0c826a45
loja Heroic-Games-Launcher/heroic-gogdl v1.4.1/gogdl_linux_x86_64 gogdl 685d550ee0ccc509e368da375822a44226206ffe39c5ed1bb8967014aab3dd2c
