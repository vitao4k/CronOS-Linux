#!/usr/bin/env bash
# shellcheck disable=SC2034
iso_name="CronOS"
iso_label="CRONOS_10"
iso_publisher="CronOS"
iso_application="CronOS para AMD BC-250"
iso_version="1.1"
install_dir="cronos"
bootmodes=('bios.syslinux' 'uefi.systemd-boot')
arch="x86_64"
pacman_conf="pacman.conf"
airootfs_image_type="squashfs"
airootfs_image_tool_options=('-comp' 'zstd' '-Xcompression-level' '15' '-b' '1M')
file_permissions=(
  ["/root"]="0:0:750"
)
