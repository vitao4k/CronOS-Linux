#!/usr/bin/env bash
# Deixa a pasta iso/ pronta para montar a ISO: põe nela o código do launcher. Depois: cd iso && bash cronos.sh
set -euo pipefail
cd "$(dirname "$0")"
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cp -r launcher "$t/cronos-launcher"
tar czf iso/pacotes/cronos-launcher/codigo.tar.gz --exclude='*.AppImage' --exclude='build*' --exclude=__pycache__ -C "$t" cronos-launcher
echo "Pronto. Agora: cd iso && bash cronos.sh"
