#!/usr/bin/env bash
# Roda dentro do contêiner, como o usuário comum: abre a ISO em uma máquina virtual. Nada do que for feito nela fica, a não ser com "disco".
set -u
o=(-name CronOS -machine q35,accel=kvm -cpu host -smp "$VM_CPUS" -m "$VM_MEM"
   -device virtio-vga-gl,xres=1920,yres=1080 -display gtk,gl=on,zoom-to-fit=on,show-menubar=off
   -device qemu-xhci -device usb-tablet -device usb-kbd
   -audiodev "$QEMU_SOM,id=som" -device ich9-intel-hda -device hda-output,audiodev=som
   -nic user,model=virtio-net-pci -device virtio-rng-pci
   -device virtio-serial-pci -chardev file,id=registro,path=/projeto/relatorio-vm.txt -device virtserialport,chardev=registro,name=cronos.registro
   -drive file=/projeto/CronOS-1.0.iso,if=none,id=iso,media=cdrom,readonly=on -device ide-cd,drive=iso,bootindex=1)
if [ -n "${VM_DISCO:-}" ]; then
    # Fica nesta pasta de uma vez para a outra: depois de instalar, a máquina virtual liga por ele.
    [ -e /projeto/disco-vm.qcow2 ] || qemu-img create -q -f qcow2 /projeto/disco-vm.qcow2 60G
    o+=(-drive file=/projeto/disco-vm.qcow2,if=none,id=disco,discard=unmap -device nvme,drive=disco,serial=cronos-vm,bootindex=0)
fi
controle=()
[ -n "${VM_CONTROLE:-}" ] && controle=(-device "virtio-input-host-pci,evdev=$VM_CONTROLE")
[ -n "${VM_USB:-}" ] && controle=(-device "usb-host,hostbus=${VM_USB% *},hostport=${VM_USB#* }")
if [ "$VM_MODO" = uefi ]; then
    for c in /usr/share/edk2/x64/OVMF_CODE.4m.fd /usr/share/edk2-ovmf/x64/OVMF_CODE.4m.fd; do
        [ -f "$c" ] || continue
        cp "${c/CODE/VARS}" /tmp/vars.fd
        o+=(-drive "if=pflash,format=raw,readonly=on,file=$c" -drive if=pflash,format=raw,file=/tmp/vars.fd)
        break
    done
fi
if [ ${#controle[@]} -gt 0 ]; then
    qemu-system-x86_64 "${o[@]}" "${controle[@]}" && exit 0
    echo "Tentando de novo, sem o controle. Se a Steam ou o launcher estiver aberto no Bazzite, feche: um deles pode estar segurando o controle..."
fi
qemu-system-x86_64 "${o[@]}" && exit 0
echo "Tentando de novo, sem aceleração de vídeo..."
o=("${o[@]/virtio-vga-gl/virtio-vga}")
o=("${o[@]/gl=on/gl=off}")
qemu-system-x86_64 "${o[@]}" && exit 0
echo "Tentando de novo, sem som..."
exec qemu-system-x86_64 "${o[@]/$QEMU_SOM,id=som/none,id=som}"
