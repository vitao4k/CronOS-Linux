#!/usr/bin/env bash
# Roda dentro do sistema, durante a montagem da ISO.
set -euo pipefail
install -m644 /root/locale.gen /etc/locale.gen
locale-gen
install -Dm644 /root/greetd.toml /etc/greetd/config.toml
rm -f /root/locale.gen /root/greetd.toml
ln -sf /usr/share/zoneinfo/America/Sao_Paulo /etc/localtime

cat > /etc/os-release <<X
NAME="CronOS"
PRETTY_NAME="CronOS 1.1"
ID=cronos
ID_LIKE="cachyos arch"
VERSION_ID=1.1
BUILD_ID=rolling
ANSI_COLOR="38;2;34;211;238"
LOGO=cronos-launcher
X

# O usuário da ISO. Não tem senha: isto vale só para testar sem instalar. A senha de verdade é criada pelo instalador.
useradd -m -u 1000 -s /bin/bash -c "Jogador" jogador
for g in wheel input video render audio storage gamemode realtime; do getent group "$g" >/dev/null && usermod -aG "$g" jogador; done
passwd -d jogador >/dev/null
passwd -l root >/dev/null
echo '%wheel ALL=(ALL:ALL) NOPASSWD: ALL' > /etc/sudoers.d/cronos-ao-vivo
chmod 440 /etc/sudoers.d/cronos-ao-vivo
visudo -cq

# Quem pode mudar clock, tensão, CUs e swap pelos botões do launcher.
install -d -m755 /etc/cronos /var/lib/cronos
echo 1000 > /etc/cronos/permitidos
chmod 644 /etc/cronos/permitidos
echo '{"ligada": true, "limite": 85}' > /etc/cronos/temperatura.json

systemctl enable NetworkManager bluetooth greetd cronos-relatorio systemd-timesyncd cronos-sensores cronos-ajudante.socket cronos-gpu cronos-temperatura cronos-ssd
systemctl disable NetworkManager-wait-online >/dev/null 2>&1 || true
systemctl set-default graphical.target

# As lojas de aplicativos do modo desktop.
if command -v flatpak >/dev/null; then
    install -d /etc/flatpak/remotes.d
    [ -f /root/flathub.flatpakrepo ] && install -m644 /root/flathub.flatpakrepo /etc/flatpak/remotes.d/flathub.flatpakrepo
fi
rm -f /root/flathub.flatpakrepo

# A lista do Arch vem com todos os servidores desligados.
echo 'Server = https://geo.mirror.pkgbuild.com/$repo/os/$arch' > /etc/pacman.d/mirrorlist

# Os pacotes da BC-250 estão na ISO em versões conferidas. Uma atualização comum não pode trocá-los sem querer.
grep -qx mesa /root/fixos && sed -i "s/^\[options\]/[options]\nIgnorePkg = $(tr '\n' ' ' < /root/fixos)/" /etc/pacman.conf
rm -f /root/fixos
