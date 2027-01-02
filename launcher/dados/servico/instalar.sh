#!/bin/bash
# Instala o serviço de ajustes do CronOS (precisa de administrador). Roda da pasta onde estão os arquivos dele.
#   instalar.sh UID [ESTADO_DAS_CUS]    instala, ou atualiza, e autoriza esse usuário a pedir ajustes sem senha
#   instalar.sh remover                 tira o serviço. Os ajustes já aplicados continuam como estão.
set -eu
umask 022
export PATH=/usr/sbin:/usr/bin:/sbin:/bin LC_ALL=C.UTF-8
R=${CRONOS_AJUDANTE_RAIZ:-}                  # outra pasta no lugar de "/", nos testes
AQUI=$(cd "$(dirname "$0")" && pwd)
DEST=${CRONOS_AJUDANTE_DEST:-/usr/local/libexec/cronos}; UNI=${CRONOS_AJUDANTE_UNIDADES:-/etc/systemd/system}      # um pacote de distro usa /usr/lib
ETC=/etc/cronos; VAR=/var/lib/cronos
UNIDADES="cronos-ajudante.socket cronos-ajudante@.service cronos-gpu.service cronos-temperatura.service cronos-abertura.service"
ARQUIVOS="instalar.sh ajudante.py jogo.py temperatura.py sistema.py versoes-bc250.txt abertura.py abertura-720.xz abertura-1080.xz abertura-1440.xz abertura-2160.xz swap.sh cpu.py cu.py registros.py tensao.py carga-cpu carga-gpu"
VERSAO_SISTEMA=1.1                           # a do CronOS, e não a do launcher
erro() { echo "Não deu certo: $*"; exit 1; }
[ "$(id -u)" = 0 ] || erro "precisa de administrador."

if [ "${1:-}" = remover ]; then
  systemctl disable --now cronos-ajudante.socket >/dev/null 2>&1 || true
  systemctl disable --now cronos-gpu.service cronos-temperatura.service cronos-abertura.service >/dev/null 2>&1 || true
  for u in $UNIDADES; do rm -f "$R$UNI/$u"; done
  rm -rf "$R$DEST" "$R$ETC/permitidos"
  systemctl daemon-reload
  echo "Serviço removido. Os ajustes já aplicados continuam."
  exit 0
fi

case "${1:-}" in '' | *[!0-9]*) erro "falta o número do usuário." ;; esac
[ "$1" -gt 0 ] || erro "o usuário não pode ser o administrador."
command -v systemctl >/dev/null || erro "este sistema não usa o systemd."
[ -x /usr/bin/python3 ] || erro "falta o python3."
for a in $ARQUIVOS papel.jpg papel.js bc250_smu/__init__.py; do [ -f "$AQUI/$a" ] || erro "falta o arquivo $a. Baixe o launcher de novo."; done

# Primeiro ao lado, depois no lugar: uma instalação interrompida não deixa o serviço pela metade.
mkdir -p "$R$(dirname "$DEST")" || erro "não consegui criar a pasta $DEST."
rm -rf "$R$DEST.novo"
mkdir -p "$R$DEST.novo/bc250_smu"
for a in $ARQUIVOS; do install -m 755 "$AQUI/$a" "$R$DEST.novo/$a"; done
for a in "$AQUI"/bc250_smu/*; do [ -f "$a" ] && install -m 644 "$a" "$R$DEST.novo/bc250_smu/"; done
sed -n 's/^VERSAO = \([0-9]*\)$/\1/p' "$R$DEST.novo/ajudante.py" > "$R$DEST.novo/versao"
[ -n "$R" ] || chown -R root:root "$DEST.novo"
rm -rf "$R$DEST"
mv "$R$DEST.novo" "$R$DEST"

mkdir -p "$R$ETC" "$R$VAR" "$R$UNI"
grep -qx "$1" "$R$ETC/permitidos" 2>/dev/null || echo "$1" >> "$R$ETC/permitidos"
chmod 755 "$R$ETC" "$R$VAR"; chmod 644 "$R$ETC/permitidos"

cat > "$R$UNI/cronos-ajudante.socket" <<X
[Unit]
Description=Ajustes de desempenho do CronOS (pedidos do launcher)

[Socket]
ListenStream=/run/cronos/ajudante.sock
SocketMode=0666
Accept=yes
MaxConnections=8
RemoveOnStop=yes

[Install]
WantedBy=sockets.target
X
# Qualquer programa consegue abrir a conexão, mas quem pede é conferido pelo kernel, e só os usuários autorizados passam.
cat > "$R$UNI/cronos-ajudante@.service" <<X
[Unit]
Description=Ajustes de desempenho do CronOS
CollectMode=inactive-or-failed

[Service]
ExecStart=/usr/bin/python3 -I -B $DEST/ajudante.py atender
ExecStopPost=/usr/bin/python3 -I -B $DEST/ajudante.py jogo-desfazer
OOMScoreAdjust=-500
StandardInput=socket
StandardOutput=journal
StandardError=journal
ProtectHome=yes
PrivateTmp=yes
TimeoutStopSec=60
X
cat > "$R$UNI/cronos-gpu.service" <<X
[Unit]
Description=Clock da GPU salvo no CronOS
After=cyan-skillfish-governor-smu.service
PartOf=cyan-skillfish-governor-smu.service

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/bin/python3 -I -B $DEST/ajudante.py gpu-ligar
ExecStop=/usr/bin/python3 -I -B $DEST/ajudante.py gpu-desligar

[Install]
WantedBy=cyan-skillfish-governor-smu.service
X

cat > "$R$UNI/cronos-temperatura.service" <<X
[Unit]
Description=Proteção de temperatura do CronOS
ConditionPathExists=/etc/cronos/temperatura.json
ConditionVirtualization=no

[Service]
ExecStart=/usr/bin/python3 -I -B $DEST/temperatura.py
Restart=on-failure
RestartSec=10
OOMScoreAdjust=-500
ProtectHome=read-only
PrivateTmp=yes

[Install]
WantedBy=multi-user.target
X

# Nada depende dela e ela não depende de nada: uma falha aqui nunca segura o boot.
cat > "$R$UNI/cronos-abertura.service" <<X
[Unit]
Description=Animação de inicialização do CronOS
DefaultDependencies=no
Conflicts=shutdown.target
ConditionPathExists=!/sys/fs/cgroup/system.slice/greetd.service

[Service]
ExecStart=/usr/bin/python3 -I -B $DEST/abertura.py
TimeoutStopSec=2

[Install]
WantedBy=sysinit.target
X

# O que já se sabia das unidades da GPU, de testes feitos antes de o serviço existir. Só passa o que tem o formato certo.
if [ -n "${2:-}" ] && [ -f "$2" ] && [ ! -e "$R$VAR/cu.json" ]; then
  /usr/bin/python3 -I -B - "$2" "$R$VAR/cu.json" <<'P' || true
import json, os, re, sys
with open(sys.argv[1], "rb") as f:
    d = json.loads(f.read(65536))
pares = {k: v for k, v in d.get("pares", {}).items() if re.fullmatch(r"[01]\.[01]\.[0-4]", k) and v in ("bom", "ruim")}
ap = d.get("aprovadas") or []
ok = len(ap) == 4 and all(type(m) is int and 7 <= m <= 31 for m in ap)
with open(os.open(sys.argv[2], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o644), "w") as f:
    json.dump({"pares": pares, "aprovadas": ap if ok else [], "fase": "aprovado" if ok else "", "testando": ""}, f)
P
fi

# As versões até a 1.0 do CronOS ligavam com iommu=off, que também desliga o swiotlb: as portas USB 2.0 da BC-250 não respondiam.
# As outras opções do menu só mudam depois de a principal ter ligado assim: até lá, são por onde voltar.
if [ -f "$R$ETC/instalado" ]; then
  menu="$R/boot/loader/entries"; lista=cronos.conf
  grep -qw 'amd_iommu=off' "$R/proc/cmdline" 2>/dev/null && lista="cronos.conf cronos-reserva.conf cronos-anterior.conf recuperacao.conf"
  for a in $lista; do
    [ -f "$menu/$a" ] && grep -q ' iommu=off' "$menu/$a" || continue
    # A partição de boot é FAT: grava ao lado, confere e só então troca.
    sed 's/ iommu=off/ amd_iommu=off/' "$menu/$a" > "$menu/$a.novo" && grep -q '^options .* amd_iommu=off' "$menu/$a.novo" && sync && mv -f "$menu/$a.novo" "$menu/$a" || { rm -f "$menu/$a.novo"; erro "não consegui corrigir as opções de boot."; }
  done
  sync
fi

# CronOS 1.1: o papel de parede do modo desktop. Só no CronOS; nas outras distros, a pasta é da distro.
if [ -f "$R$ETC/instalado" ] || [ -n "${CRONOS_AJUDANTE_SO_ARQUIVOS:-}" ]; then
  P="$R/usr/share/wallpapers/CronOS"
  install -Dm644 "$AQUI/papel.jpg" "$P/contents/images/3840x2160.jpg"
  printf '{\n    "KPackageStructure": "Wallpaper/Images",\n    "KPlugin": {\n        "Id": "CronOS",\n        "Name": "CronOS"\n    }\n}\n' > "$P/metadata.json"
  chmod 644 "$P/metadata.json"
  install -Dm644 "$AQUI/papel.js" "$R/usr/share/plasma/shells/org.kde.plasma.desktop/contents/updates/cronos-papel.js"
fi
if [ -f "$R$ETC/instalado" ] && grep -qx 'ID=cronos' "$R/etc/os-release" 2>/dev/null; then
  era=$(sed -n 's/^VERSION_ID="\{0,1\}\([0-9.]*\)"\{0,1\}$/\1/p' "$R/etc/os-release")
  if [ "$era" != "$VERSAO_SISTEMA" ] && [ "$(printf '%s\n' "$era" "$VERSAO_SISTEMA" | sort -V | tail -1)" = "$VERSAO_SISTEMA" ]; then
    sed "s/^VERSION_ID=.*/VERSION_ID=$VERSAO_SISTEMA/; s/^PRETTY_NAME=.*/PRETTY_NAME=\"CronOS $VERSAO_SISTEMA\"/" "$R/etc/os-release" > "$R/etc/os-release.novo"
    chmod 644 "$R/etc/os-release.novo"; mv -f "$R/etc/os-release.novo" "$R/etc/os-release"
  fi
fi

# SELinux (Fedora, Bazzite): cada arquivo com o rótulo do lugar onde ficou.
if command -v restorecon >/dev/null 2>&1 && [ -z "$R" ]; then restorecon -RF "$DEST" "$UNI/cronos-ajudante.socket" "$UNI/cronos-ajudante@.service" "$UNI/cronos-gpu.service" "$UNI/cronos-temperatura.service" "$UNI/cronos-abertura.service" "$ETC" "$VAR" >/dev/null 2>&1 || true; fi
[ -z "${CRONOS_AJUDANTE_SO_ARQUIVOS:-}" ] || exit 0           # montando um pacote: quem liga o serviço é a distro
systemctl daemon-reload
systemctl enable cronos-gpu.service >/dev/null 2>&1 || true
systemctl enable cronos-temperatura.service >/dev/null 2>&1 || true       # só age se a pessoa ligar a proteção
# A animação é do CronOS: em outra distro, quem cuida da tela de boot é ela. Quem desligou continua sem.
if [ -f "$R$ETC/instalado" ] && ! grep -q '"animacao": false' "$R$ETC/desempenho.json" 2>/dev/null; then systemctl enable cronos-abertura.service >/dev/null 2>&1 || true; fi
systemctl try-restart cronos-temperatura.service >/dev/null 2>&1 || true
systemctl enable cronos-ajudante.socket >/dev/null 2>&1 || erro "não consegui ligar o serviço."
systemctl restart cronos-ajudante.socket || erro "o serviço não abriu."
echo "Autorizado: os ajustes agora são aplicados sem senha."
