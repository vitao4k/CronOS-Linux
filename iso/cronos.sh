#!/usr/bin/env bash
# CronOS: monta a ISO e abre em uma máquina virtual. Feito para o Bazzite; serve em qualquer Linux com podman.
#
#   ./cronos.sh              monta a ISO (se ainda não existir) e abre a máquina virtual
#   ./cronos.sh montar       monta de novo, aproveitando o que já foi baixado
#   ./cronos.sh vm           só abre a máquina virtual, com o controle que estiver ligado
#   ./cronos.sh vm usb       o mesmo, mas entrega a porta USB inteira: testa também o driver do controle no CronOS
#   ./cronos.sh vm disco     o mesmo, com um disco vazio de mentira: serve para ensaiar a instalação
#   ./cronos.sh instalar     abre o CronOS neste PC sem pendrive, para testar e, se quiser, instalar. Não formata esta pasta
#   ./cronos.sh desfazer     tira o CronOS das opções de boot
#   ./cronos.sh atualizar    aceita versões novas do kernel e do Mesa da BC-250 e monta de novo
#   ./cronos.sh limpar       apaga os arquivos de trabalho (a ISO fica)
#
# Nada é instalado no computador. Todo o trabalho fica em um arquivo só, nesta pasta: trabalho.img
set -uo pipefail
AQUI=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
cd "$AQUI" || exit 1
IMG="$AQUI/trabalho.img" M=/run/cronos-iso ISO="$AQUI/CronOS-1.1.iso"
TAMANHO_GB=30 BASE=docker.io/cachyos/cachyos-v3:latest
azul() { printf '\033[1;36m%s\033[0m\n' "$*"; }
parar() { printf '\n\033[1;31mPAREI: %s\033[0m\n' "$*" >&2; exit 1; }

[ "$(id -u)" != 0 ] || parar "rode sem sudo. Eu peço a senha só quando precisar."
command -v podman >/dev/null || parar "falta o podman."

# As imagens do contêiner também ficam dentro do trabalho.img, para não ocupar o disco do sistema.
pod() { sudo podman --root "$M/podman" --runroot /run/cronos-iso-podman "$@"; }

montado() { mountpoint -q "$M"; }
desmontar() {
    montado || return 0
    sync
    pod unmount --all >/dev/null 2>&1
    sudo umount "$M" 2>/dev/null || { sleep 2; sudo umount "$M" 2>/dev/null; } || { sudo umount -l "$M"; }
}

preparar() {
    local fs livre
    fs=$(stat -f -c %T "$AQUI")
    [ "$fs" != msdos ] || parar "este disco é FAT32, que não guarda arquivos maiores que 4 GB. Use o SSD com exFAT, NTFS, ext4 ou btrfs."
    if [ ! -e "$IMG" ]; then
        livre=$(df --output=avail -BG "$AQUI" | tail -1 | tr -dc 0-9)
        [ "$livre" -ge $((TAMANHO_GB + 6)) ] || parar "são necessários $((TAMANHO_GB + 6)) GB livres neste disco, e há $livre GB."
        azul "Criando o espaço de trabalho neste disco (até $TAMANHO_GB GB, que você pode apagar depois)..."
        : > "$IMG.novo" || parar "não consigo escrever nesta pasta."
        chattr +C "$IMG.novo" 2>/dev/null
        truncate -s "${TAMANHO_GB}G" "$IMG.novo" || { rm -f "$IMG.novo"; parar "não consegui criar o arquivo de trabalho."; }
        mkfs.ext4 -q -F -m 0 "$IMG.novo" || { rm -f "$IMG.novo"; parar "não consegui preparar o arquivo de trabalho."; }
        mv "$IMG.novo" "$IMG"
    fi
    montado && return 0
    azul "A senha de administrador é para abrir o espaço de trabalho e o contêiner:"
    sudo -v || parar "sem a senha não dá para continuar."
    sudo mkdir -p "$M"
    sudo mount -o loop,noatime "$IMG" "$M" || parar "não consegui abrir o trabalho.img. Se o PC desligou no meio, rode: ./cronos.sh limpar"
    sudo mkdir -p "$M/trabalho" "$M/podman"
}

# Dentro do contêiner, o pacman pode recusar os passos finais da instalação (usuários, serviços), e a ISO sairia pela metade.
completa() { ! grep -qs "refusing to run" "$AQUI/montagem.log"; }

montar() {
    preparar
    pod image exists "$BASE" || { azul "Baixando o CachyOS que vai montar a ISO..."; pod pull "$BASE" || parar "não consegui baixar. Confira a internet e rode de novo."; }
    # Mantém o sudo acordado: a montagem demora mais que o prazo dele.
    ( while sleep 60; do sudo -n true 2>/dev/null || exit; done ) & local acordado=$!
    local antes=$SECONDS
    pod run --rm --privileged --network host --name cronos-montagem \
        -e CRONOS_ATUALIZAR="${1:-}" -v "$M/trabalho:/trabalho" -v "$AQUI:/projeto" \
        "$BASE" bash /projeto/dentro/montar.sh 2>&1 | tee "$AQUI/montagem.log"
    local saida=${PIPESTATUS[0]}
    kill "$acordado" 2>/dev/null
    sudo chown "$(id -u):$(id -g)" "$ISO" "$AQUI/versoes-bc250.txt" "$AQUI/CronOS-1.1.sha256" 2>/dev/null
    [ "$saida" = 0 ] && [ -s "$ISO" ] || parar "a montagem não terminou. Me mande o arquivo montagem.log. O que já foi baixado será aproveitado."
    completa || parar "a ISO saiu incompleta. Me mande o arquivo montagem.log."
    azul "ISO pronta em $(((SECONDS - antes) / 60)) min: $ISO"
}

# O primeiro controle ligado: "/dev/input/eventN nome". Os inventados pela Steam não contam.
controle() {
    local e s
    for e in /sys/class/input/event*; do
        s=$(readlink -f "$e")
        case $s in /sys/devices/virtual/input/*) continue ;; esac
        udevadm info -q property -p "$s" 2>/dev/null | grep -q '^ID_INPUT_JOYSTICK=1' || continue
        echo "/dev/input/${e##*/} $(cat "$e/device/name" 2>/dev/null)"
        return 0
    done
    return 1
}
# A porta USB em que um controle está: "barramento porta". Vazio no Bluetooth.
porta_usb() {
    local d
    d=$(readlink -f "/sys/class/input/${1##*/}")
    while [ "$d" != / ] && [ -n "$d" ]; do
        [ -e "$d/busnum" ] && [ -e "$d/devpath" ] && { echo "$(cat "$d/busnum") $(cat "$d/devpath")"; return 0; }
        d=${d%/*}
    done
    return 1
}

vm() {
    [ -s "$ISO" ] || parar "a ISO ainda não existe. Rode: ./cronos.sh montar"
    completa || { azul "A ISO anterior saiu incompleta. Montando de novo, sem baixar tudo outra vez..."; montar; }
    [ -e /dev/kvm ] || parar "a virtualização está desligada. Ligue o SVM na BIOS."
    preparar
    local nome=localhost/cronos-vm:2
    pod rmi -f localhost/cronos-vm:latest >/dev/null 2>&1
    pod image exists "$nome" || {
        pod image exists "$BASE" || pod pull "$BASE" || parar "não consegui baixar o CachyOS."
        azul "Preparando o programa da máquina virtual (só na primeira vez)..."
        printf 'FROM %s\nRUN sed -i "/^.options.$/a DisableSandboxNetwork" /etc/pacman.conf && { p="pacman -Syyu --noconfirm --needed qemu-desktop edk2-ovmf mesa vulkan-radeon ttf-liberation"; $p || { sleep 5; $p; } || { sleep 15; $p; }; } && rm -rf /var/cache/pacman/pkg/*\n' "$BASE" |
            pod build --security-opt label=disable --network host -t "$nome" - || parar "não consegui preparar a máquina virtual."
    }
    [ -n "${WAYLAND_DISPLAY:-}${DISPLAY:-}" ] || parar "abra este comando no Konsole do modo desktop."
    local mem cpus grupos=() g d tela=() som=(-e QEMU_SOM=none) u=(--user "$(id -u):$(id -g)")
    mem=$(($(awk '/MemAvailable/{print $2}' /proc/meminfo) * 6 / 10 / 1024)); [ "$mem" -gt 8192 ] && mem=8192
    [ "$mem" -ge 3072 ] || parar "há pouca memória livre. Feche a Steam, o navegador e os jogos, e tente de novo."
    cpus=$(($(nproc) / 2)); [ "$cpus" -ge 2 ] || cpus=2; [ "$cpus" -gt 8 ] && cpus=8
    for d in /dev/kvm /dev/dri/render* /dev/dri/card*; do [ -e "$d" ] && { g=$(stat -c %g "$d"); grupos+=(--group-add "$g"); }; done
    if [ -n "${WAYLAND_DISPLAY:-}" ] && [ -S "${XDG_RUNTIME_DIR:-/x}/$WAYLAND_DISPLAY" ]; then
        tela=(-e GDK_BACKEND=wayland -e WAYLAND_DISPLAY=wayland-0 -v "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY:/tmp/janela/wayland-0")
    else
        [ -n "${DISPLAY:-}" ] || parar "não encontrei a tela. Abra este comando no Konsole do modo desktop."
        tela=(-e GDK_BACKEND=x11 -e DISPLAY="$DISPLAY" -v /tmp/.X11-unix:/tmp/.X11-unix)
        [ -r "${XAUTHORITY:-}" ] && tela+=(-e XAUTHORITY=/tmp/janela/xauth -v "$XAUTHORITY:/tmp/janela/xauth:ro")
    fi
    [ -S "${XDG_RUNTIME_DIR:-/x}/pulse/native" ] && som=(-e QEMU_SOM=pa,server=unix:/tmp/som -v "$XDG_RUNTIME_DIR/pulse/native:/tmp/som")
    local c ev p controles=() modo=uefi
    local disco=
    for c in "$@"; do case $c in bios) modo=bios ;; usb) p=1 ;; disco) disco=1 ;; esac; done
    if c=$(controle); then
        ev=${c%% *}
        if [ -n "${p:-}" ] && p=$(porta_usb "$ev"); then
            # A porta inteira: se o adaptador trocar de identidade ao ligar o controle, a máquina virtual acompanha. Precisa ser o root do contêiner.
            u=(--user 0:0)
            controles=(-e VM_USB="$p" -v /dev/bus/usb:/dev/bus/usb -v /run/udev:/run/udev:ro --device-cgroup-rule 'c 189:* rmw')
            azul "Controle na máquina virtual, pela porta USB: ${c#* }"
        else
            [ -z "${p:-}" ] || azul "Este controle não está em uma porta USB. Vou entregar só ele."
            sudo setfacl -m "u:$(id -u):rw" "$ev" 2>/dev/null
            grupos+=(--group-add "$(stat -c %g "$ev")")
            controles=(-e VM_CONTROLE="$ev" --device "$ev")
            azul "Controle na máquina virtual: ${c#* }. Se ele desligar, feche a máquina virtual e abra de novo."
        fi
        echo "  Até ela fechar, o controle não responde no Bazzite."
    else
        azul "Nenhum controle ligado. Para usar um, ligue o controle antes e abra de novo: bash cronos.sh vm"
    fi
    : > "$AQUI/relatorio-vm.txt"
    azul "Abrindo a máquina virtual (${mem} MB de memória, $cpus processadores). Ctrl+Alt+G solta o mouse; Ctrl+Alt+F é a tela cheia."
    pod run --rm --security-opt label=disable --name cronos-vm "${u[@]}" "${grupos[@]}" --device /dev/kvm --device /dev/dri \
        --network host -e HOME=/tmp -e XDG_RUNTIME_DIR=/tmp/janela -e VM_MEM="$mem" -e VM_CPUS="$cpus" -e VM_MODO="$modo" -e VM_DISCO="$disco" "${controles[@]}" \
        --tmpfs /tmp/janela:mode=1777 --tmpfs /tmp:mode=1777 "${tela[@]}" "${som[@]}" -v "$AQUI:/projeto" \
        "$nome" bash /projeto/dentro/vm.sh || parar "a máquina virtual fechou com erro. Me mande as linhas acima."
    azul "Máquina virtual fechada. O relatório do teste está em relatorio-vm.txt"
}

case ${1:-} in
    '') trap desmontar EXIT; [ -s "$ISO" ] || montar; vm ;;
    montar) trap desmontar EXIT; montar ;;
    atualizar) trap desmontar EXIT; montar 1 ;;
    vm) trap desmontar EXIT; shift; vm "$@" ;;
    instalar) [ -s "$ISO" ] || { trap desmontar EXIT; montar; desmontar; trap - EXIT; }
        completa || parar "a ISO saiu incompleta. Rode: bash cronos.sh montar"
        exec bash "$AQUI/dentro/ssd.sh" preparar "$AQUI" "$ISO" ;;
    desfazer) exec bash "$AQUI/dentro/ssd.sh" desfazer "$AQUI" ;;
    limpar) desmontar; rm -f "$IMG" "$IMG.novo" CronOS-1.1.iso.parte && azul "Pronto. A ISO continua aqui." ;;
    *) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
