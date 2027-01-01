#!/usr/bin/env bash
# Prepara o PC para abrir o CronOS direto da ISO que está nesta pasta, sem pendrive e sem formatar nada. Chamado pelo cronos.sh.
#   ssd.sh preparar PASTA ISO     guarda uma cópia dos dados, põe o CronOS nas opções de boot e deixa a próxima ligada nele
#   ssd.sh desfazer PASTA         tira o CronOS das opções de boot. A ISO e a cópia continuam na pasta
# Não apaga, não formata e não redimensiona nada: só copia arquivos para a partição EFI e para esta pasta.
set -uo pipefail
azul() { printf '\033[1;36m%s\033[0m\n' "$*"; }
aviso() { printf '\033[1;33m%s\033[0m\n' "$*"; }
parar() { printf '\n\033[1;31mPAREI: %s\033[0m\n' "$*" >&2; exit 1; }
pergunta() { local r; [ -t 0 ] || { echo "$1 (sim)"; return 0; }; read -r -p "$1 [S/n] " r; case ${r,,} in n | nao | não) return 1 ;; esac; }
gb() { awk -v b="$1" 'BEGIN { if (b >= 1e9) printf "%.1f GB", b / 1e9; else if (b >= 1e6) printf "%d MB", b / 1e6 + 0.5; else printf "menos de 1 MB" }' | tr . ,; }
AQUI=$2
export LC_ALL=C.UTF-8

achar_efi() {
    local p
    for p in /boot/efi /efi /boot; do
        ls "$p" >/dev/null 2>&1               # em alguns sistemas, ela só é aberta quando alguém olha
        [ "$(findmnt -no FSTYPE "$p" 2>/dev/null | tail -1)" = vfat ] && { EFI=$p; return 0; }
    done
    return 1
}

desfazer() {
    achar_efi || parar "não achei a partição EFI."
    local n
    for n in $(sudo efibootmgr 2>/dev/null | sed -n 's/^Boot\([0-9A-Fa-f]\{4\}\)\*\{0,1\} CronOS (teste).*/\1/p'); do sudo efibootmgr -q -b "$n" -B; done
    sudo rm -rf "$EFI/EFI/cronos-teste" "$EFI/cronos-teste" "$EFI/loader/entries/cronos-teste.conf" "$EFI/loader/entries/cronos-teste-reserva.conf"
    sudo grep -q "CronOS (teste)" "$EFI/loader/loader.conf" 2>/dev/null && sudo rm -f "$EFI/loader/loader.conf"
    sudo grep -q "CronOS (teste)" /boot/grub2/custom.cfg 2>/dev/null && sudo rm -f /boot/grub2/custom.cfg
    sudo rmdir "$EFI/loader/entries" "$EFI/loader" 2>/dev/null
}
if [ "$1" = desfazer ]; then desfazer; azul "Pronto. O CronOS saiu das opções de boot. A ISO e a cópia dos seus dados continuam nesta pasta."; exit 0; fi

ISO=$3
# ---- 1. O que precisa estar certo ----
azul "1 de 4: conferindo o PC"
[ -d /sys/firmware/efi ] || parar "este PC ligou no modo antigo (BIOS). O CronOS precisa do modo UEFI."
command -v efibootmgr >/dev/null || parar "falta o efibootmgr neste sistema."
if command -v mokutil >/dev/null && mokutil --sb-state 2>/dev/null | grep -qi enabled; then parar "o Secure Boot está ligado. Desligue na BIOS: o kernel da BC-250 não é assinado."; fi
achar_efi || parar "não achei a partição EFI deste sistema."
read -r FONTE FS UUID MONTADO < <(findmnt -no SOURCE,FSTYPE,UUID,TARGET -T "$AQUI" | tail -1)
FONTE=${FONTE%%\[*}
[ -b "$FONTE" ] || parar "esta pasta não está em um disco comum ($FONTE)."
[ "$FS" = fuseblk ] && FS=$(lsblk -ndo FSTYPE "$FONTE")
case $FS in exfat | ext4 | btrfs | xfs | ntfs | ntfs3) ;; *) parar "o CronOS não consegue abrir a ISO de um disco no formato $FS." ;; esac
[ -n "$UUID" ] && [ "$UUID" != - ] || UUID=$(lsblk -ndo UUID "$FONTE")
[ -n "$UUID" ] || parar "não consegui identificar o disco desta pasta."
disco() { local d=$1 p; while p=$(lsblk -ndo PKNAME "$d" 2>/dev/null | head -1) && [ -n "$p" ]; do d=/dev/$p; done; echo "$d"; }
RAIZ=$(findmnt -no SOURCE /sysroot 2>/dev/null | head -1); [ -n "$RAIZ" ] || RAIZ=$(findmnt -no SOURCE / | head -1)
[ "$(disco "$FONTE")" != "$(disco "${RAIZ%%\[*}")" ] || parar "esta pasta está no mesmo disco do sistema, que será apagado na instalação. Passe a pasta inteira para o SSD externo e rode de novo."
# O endereço da ISO dentro do disco
CAMINHO=$(realpath --relative-to="$MONTADO" "$ISO")
[ "$FS" = btrfs ] && { r=$(findmnt -no FSROOT -T "$AQUI" | tail -1); CAMINHO="${r#/}/$CAMINHO"; CAMINHO=${CAMINHO#/}; }
case $CAMINHO in *[!A-Za-z0-9._/-]*) parar "o endereço desta pasta tem espaço ou acento ($CAMINHO). Mude o nome das pastas e rode de novo." ;; esac
echo "  ISO em $(lsblk -ndo MODEL "$(disco "$FONTE")" | xargs) ($FS). Ele não será formatado nem alterado."

# ---- 2. A cópia dos dados ----
azul "2 de 4: cópia dos seus dados"
C="$AQUI/copia"
fazer=1
if [ -s "$C/copia.json" ]; then
    echo "  Já existe uma cópia, de $(date -r "$C/copia.json" '+%d/%m/%Y às %H:%M')."
    pergunta "  Fazer outra, com o que mudou desde então?" || fazer=0
fi
modo=0
if [ $fazer = 1 ]; then
    echo "  Os jogos e arquivos que já estão no SSD não entram aqui: eles não saem do lugar."
    echo "  Isto é só para o que está no disco interno, que a instalação apaga. O que copiar?"
    echo "    1) Só o essencial: a biblioteca do launcher, os saves e os mundos do Minecraft"
    echo "    2) Escolher um por um"
    echo "    3) Tudo"
    echo "    4) Nada"
    while :; do
        read -r -p "  Número [1]: " modo || modo=1
        case ${modo:=1} in 1 | 2 | 3) break ;; 4)
            aviso "  Sem cópia, o que só existe no disco interno se perde ao instalar. Costumam ficar nele, mesmo com os jogos no SSD:"
            aviso "  saves da Epic e da GOG, mundos do Minecraft, documentos e a biblioteca do launcher."
            pergunta "  Continuar sem copiar nada?" && { fazer=0; [ -s "$C/copia.json" ] && echo "  A cópia antiga continua em copia/."; break; } ;;
        esac
    done
fi
[ $fazer = 0 ] || for p in steam cronos-launcher; do pgrep -x -u "$(id -u)" "$p" >/dev/null && parar "feche ${p/cronos-launcher/o CronOS Launcher} antes, para a cópia sair completa."; done
cd "$HOME" || parar "não achei a sua pasta."
existe() { local x; for x; do [ -e "$x" ] && printf '%s\0' "$x"; done; }
tamanho() { [ -s "$1" ] && du -sbc --files0-from="$1" "${FORA[@]}" 2>/dev/null | tail -1 | cut -f1 || echo 0; }
# O que nunca vai: refaz-se sozinho, é grande demais, ou é login (tokens não podem ficar em um disco que anda por aí).
FORA=(--exclude=Trash --exclude=shadercache --exclude=.cache --exclude=GPUCache --exclude="Code Cache" --exclude=copia/*.tar.zst
      --exclude=contas/*/user.json --exclude='contas/*auth*' --exclude='contas/*/*auth*' --exclude=contas/steamgriddb --exclude='contas/navegador-*' --exclude=cronos/sites
      --exclude=com.recomplauncher.app/account.json)
grupos=() L=$(mktemp -d); trap 'rm -rf "$L"' EXIT
ESSENCIAL=" launcher steam recomp saves "
# grupo NOME "o que é" volta(1 = o instalador devolve) caminhos...
grupo() {
    local n=$1 d=$2 v=$3 b; shift 3
    [ "$modo" != 1 ] || [[ $ESSENCIAL == *" $n "* ]] || return 0
    existe "$@" > "$L/$n"
    [ -s "$L/$n" ] || return 0
    b=$(tamanho "$L/$n")
    if [ "$b" -gt 3000000000 ] || [ "$modo" = 2 ]; then pergunta "  $d: $(gb "$b"). Copiar?" || return 0; else echo "  $d: $(gb "$b")"; fi
    grupos+=("$n|$d|$v|$b")
}
if [ $fazer = 1 ]; then
    S=.local/share/Steam
    pessoais=()
    for d in DESKTOP DOCUMENTS DOWNLOAD PICTURES MUSIC VIDEOS TEMPLATES PUBLICSHARE; do
        p=$(xdg-user-dir $d 2>/dev/null) || continue
        p=$(realpath -m "$p") h=$(realpath "$HOME")
        [ "$p" != "$h" ] && [ "${p#"$h"/}" != "$p" ] && pessoais+=("${p#"$h"/}")
    done
    grupo launcher "Biblioteca e ajustes do CronOS Launcher, com os saves dele" 1 .local/share/cronos .local/state/cronos .config/cronos
    grupo steam "Saves e o \"Windows\" dos jogos da Steam" 1 $S/userdata $S/steamapps/compatdata $S/steamapps/libraryfolders.vdf $S/config/libraryfolders.vdf Games/umu
    grupo recomp "RecompLauncher" 1 .local/share/com.recomplauncher.app
    grupo saves "Minecraft e saves de outros jogos e emuladores" 1 .config/unity3d .renpy .minecraft .factorio .local/share/PrismLauncher .var/app/org.prismlauncher.PrismLauncher \
        .local/share/godot .local/share/aspyr-media .local/share/feral-interactive ".local/share/Paradox Interactive" .config/retroarch .var/app/org.libretro.RetroArch \
        .config/rpcs3 .config/PCSX2 .config/dolphin-emu .local/share/dolphin-emu .config/Ryujinx .local/share/duckstation .local/share/Cemu .local/share/lutris .var/app/com.usebottles.bottles .config/heroic
    [ ${#pessoais[@]} = 0 ] || grupo pessoais "Documentos, imagens, downloads e a área de trabalho" 1 "${pessoais[@]}"
    n=0
    while IFS= read -r -u 3 -d '' p; do              # pelo 3: o teclado precisa continuar livre para as perguntas
        p=${p#./}; printf '%s\n' "${pessoais[@]}" Games/umu | grep -qxF "$p" && continue
        n=$((n + 1)); grupo "pasta-$(printf "\\$(printf %o $((96 + (n > 26 ? 26 : n))))")" "Pasta \"$p\"" 1 "$p"
        [ $n -lt 26 ] || break
    done 3< <(find . -mindepth 1 -maxdepth 1 -type d ! -name '.*' ! -name Games -print0)
    # O resto das configurações: vai na cópia, mas não volta sozinho, para não atrapalhar o sistema novo.
    find .config .var/app .ssh .bashrc .local/share -maxdepth 1 -mindepth 0 2>/dev/null | grep -vE '^(\.config|\.var/app|\.local/share)$|/(Steam|cronos|umu|flatpak|containers|Trash|baloo|com\.recomplauncher\.app|PrismLauncher|lutris)$|^\.ssh$' |
        head -400 | while IFS= read -r p; do printf '%s\0' "$p"; done > "$L/outros"
    if [ -s "$L/outros" ] && [ "$modo" != 1 ]; then
        b=$(tamanho "$L/outros")
        if [ "$b" -lt 3000000000 ] && [ "$modo" != 2 ]; then echo "  Outras configurações: $(gb "$b")"; grupos+=("outros|Outras configurações|0|$b")
        elif pergunta "  Outras configurações: $(gb "$b"). Copiar?"; then grupos+=("outros|Outras configurações|0|$b"); fi
    fi
    [ ${#grupos[@]} -gt 0 ] || { echo "  Nada para copiar."; fazer=0; }
fi
if [ $fazer = 1 ]; then

    soma=0; for g in "${grupos[@]}"; do soma=$((soma + ${g##*|})); done
    velho=0; [ -d "$C" ] && velho=$(du -sb "$C" 2>/dev/null | cut -f1)
    livre=$(($(df --output=avail -B1 "$AQUI" | tail -1) + velho))
    [ "$livre" -gt $((soma + 2000000000)) ] || parar "a cópia ocupa até $(gb "$soma") e há $(gb "$livre") livres no disco desta pasta. Libere espaço, ou rode de novo e responda não ao que for grande."
    echo "  Total: até $(gb "$soma"). Copiando..."
    rm -rf "$C.nova"; mkdir -p "$C.nova" || parar "não consigo escrever nesta pasta."
    : > "$L/lista"
    for g in "${grupos[@]}"; do
        IFS='|' read -r n d v b <<< "$g"
        echo "  - $d"
        s=$({ tar -cf - --sparse --ignore-failed-read --warning=no-file-changed --warning=no-file-removed "${FORA[@]}" --null --files-from="$L/$n" 2> "$L/erro"; echo $? > "$L/codigo"; } | zstd -q -3 -T0 | tee "$C.nova/$n.tar.zst" | sha256sum | cut -d' ' -f1)
        [ "$(cat "$L/codigo")" -lt 2 ] || { tail -n 3 "$L/erro"; parar "a cópia de \"$d\" falhou. Nada foi mudado no PC."; }
        printf '%s\t%s\t%s\t%s\n' "$n.tar.zst" "$d" "$v" "$s" >> "$L/lista"
    done
    sync
    echo "  Conferindo a cópia..."
    while IFS=$'\t' read -r a d v s; do
        # Lendo do disco, e não da memória.
        r=$(dd if="$C.nova/$a" bs=4M iflag=direct status=none 2>/dev/null | sha256sum | cut -d' ' -f1)
        [ "$r" = "$s" ] || r=$(sha256sum "$C.nova/$a" | cut -d' ' -f1)
        [ "$r" = "$s" ] || parar "a cópia de \"$d\" saiu diferente do original. O disco pode estar com defeito. Nada foi mudado no PC."
        zstd -tq "$C.nova/$a" || parar "a cópia de \"$d\" não abre. Nada foi mudado no PC."
    done < "$L/lista"
    python3 - "$L/lista" "$C.nova" "$(id -un)" "$UUID" "$FS" "$MONTADO" > "$L/copia.json" <<'P' || parar "não consegui anotar a cópia."
import json, os, sys, time
lista, pasta, usuario, uuid, fs, montado = sys.argv[1:]
itens = []
for l in open(lista):
    a, d, v, s = l.rstrip("\n").split("\t")
    itens.append({"arquivo": a, "nome": d, "volta": v == "1", "sha256": s, "bytes": os.path.getsize(os.path.join(pasta, a))})
print(json.dumps({"usuario": usuario, "quando": int(time.time()), "total": sum(i["bytes"] for i in itens), "ssd": {"uuid": uuid, "fs": fs, "pasta": montado}, "itens": itens}, ensure_ascii=False, indent=1))
P
    cp "$L/copia.json" "$C.nova/copia.json"
    printf 'Cópia feita pelo CronOS antes da instalação. O instalador a devolve sozinho.\nPara abrir um arquivo à mão: tar --zstd -xf NOME.tar.zst\nLogins de lojas não estão aqui. Mesmo assim, são os seus arquivos: não passe esta pasta para outra pessoa.\n' > "$C.nova/LEIA-ME.txt"
    rm -rf "$C" && mv "$C.nova" "$C" || parar "não consegui guardar a cópia."
    sync
    azul "  Cópia pronta e conferida: $(gb "$(du -sb "$C" | cut -f1)"), em $C"
fi

# Onde o SSD fica e quem usa: vai à parte, porque vale mesmo sem cópia. É o que mantém os jogos no mesmo endereço.
python3 - "$(id -un)" "$UUID" "$FS" "$MONTADO" > "$AQUI/ssd.json" <<'P' || parar "não consegui escrever nesta pasta."
import json, sys
print(json.dumps({"usuario": sys.argv[1], "ssd": dict(zip(("uuid", "fs", "pasta"), sys.argv[2:]))}, ensure_ascii=False))
P

# ---- 3. As opções de boot ----
azul "3 de 4: opção de boot (pede a senha de administrador)"
sudo -v || parar "sem a senha de administrador não dá para continuar."
m=$(mktemp -d); trap 'sudo umount "$m" 2>/dev/null; rmdir "$m" 2>/dev/null; rm -rf "$L"' EXIT
sudo mount -o loop,ro "$ISO" "$m" || parar "não consegui abrir a ISO. Monte de novo: bash cronos.sh montar"
B="$m/cronos/boot/x86_64"
[ -f "$m/EFI/BOOT/BOOTx64.EFI" ] && ls "$B"/vmlinuz-* >/dev/null 2>&1 || parar "a ISO está incompleta. Monte de novo: bash cronos.sh montar"
desfazer
precisa=$(du -cb "$B"/* "$m/EFI/BOOT/BOOTx64.EFI" | tail -1 | cut -f1) livre=$(df --output=avail -B1 "$EFI" | tail -1)
nomes=(linux-cachyos-bc250 linux-cachyos-lts)
if [ "$livre" -lt $((precisa + 20000000)) ]; then
    nomes=(linux-cachyos-bc250); precisa=$(du -cb "$B"/*bc250* | tail -1 | cut -f1)
    [ "$livre" -ge $((precisa + 20000000)) ] || parar "a partição EFI tem só $(gb "$livre") livres, e são necessários $(gb $((precisa + 20000000)))."
fi
sudo mkdir -p "$EFI/EFI/cronos-teste" "$EFI/cronos-teste" "$EFI/loader/entries"
# exFAT e NTFS não guardam donos: os arquivos ficam sendo do usuário.
flags=defaults; case $FS in exfat | ntfs | ntfs3) flags=uid=1000,gid=1000,umask=022 ;; esac
opcoes="archisobasedir=cronos copytoram=n cow_spacesize=60% img_dev=UUID=$UUID img_loop=/$CAMINHO img_flags=$flags$(case $FS in ntfs*) echo ' img_fs=ntfs3' ;; esac)"
colocar() { sudo cp "$1" "$2" && sudo cmp -s "$1" "$2" || { desfazer; parar "não consegui gravar na partição EFI. Tudo voltou ao que era."; }; }
colocar "$m/EFI/BOOT/BOOTx64.EFI" "$EFI/EFI/cronos-teste/BOOTX64.EFI"
for n in "${nomes[@]}"; do
    [ -f "$B/vmlinuz-$n" ] || continue
    colocar "$B/vmlinuz-$n" "$EFI/cronos-teste/vmlinuz-$n"
    colocar "$B/initramfs-$n.img" "$EFI/cronos-teste/initramfs-$n.img"
    case $n in
        *bc250) e=cronos-teste t="CronOS (testar e instalar)" k=1 o=$(sed -n 's/^options *//p' "$m/loader/entries/01-cronos.conf") ;;
        *) e=cronos-teste-reserva t="CronOS com o kernel reserva (se a tela ficar preta)" k=2 o=$(sed -n 's/^options *//p' "$m/loader/entries/02-reserva.conf") ;;
    esac
    o=$(tr ' ' '\n' <<< "$o" | grep -vE '^(archiso|cow_|copytoram)' | xargs)
    printf 'title    %s\nsort-key 0%s-cronos\nlinux    /cronos-teste/vmlinuz-%s\ninitrd   /cronos-teste/initramfs-%s.img\noptions  %s %s\n' "$t" $k "$n" "$n" "$opcoes" "$o" | sudo tee "$EFI/loader/entries/$e.conf" >/dev/null
done
sudo test -e "$EFI/loader/loader.conf" || printf '# CronOS (teste)\ntimeout 5\ndefault cronos-teste.conf\n' | sudo tee "$EFI/loader/loader.conf" >/dev/null
sudo umount "$m"
# Uma opção que vale só para a próxima vez: se algo travar, é só desligar e ligar, e o sistema de sempre volta.
F=$(findmnt -no SOURCE "$EFI" | tail -1) D=$(disco "$F") N=$(cat "/sys/class/block/${F##*/}/partition" 2>/dev/null)
sudo efibootmgr -q -C -d "$D" -p "$N" -L "CronOS (teste)" -l '\EFI\cronos-teste\BOOTX64.EFI' 2>/dev/null
id=$(sudo efibootmgr | sed -n 's/^Boot\([0-9A-Fa-f]\{4\}\)\*\{0,1\} CronOS (teste).*/\1/p' | head -1)
direto=0; [ -n "$id" ] && sudo efibootmgr -q -n "$id" && direto=1
# E, para os outros dias, uma linha no menu do sistema atual.
if sudo test -d /boot/grub2 && ! sudo test -e /boot/grub2/custom.cfg; then
    printf 'menuentry "CronOS (teste)" {\n    search --no-floppy --fs-uuid --set=root %s\n    chainloader /EFI/cronos-teste/BOOTX64.EFI\n}\n' "$(lsblk -ndo UUID "$F")" | sudo tee /boot/grub2/custom.cfg >/dev/null
fi
sync

azul "4 de 4: pronto"
echo "  Nada foi apagado. O sistema de agora continua sendo o que liga normalmente."
if [ $direto = 1 ]; then echo "  Na próxima vez, e só nela, o PC abre o CronOS. Se a tela travar, desligue no botão e ligue de novo: o sistema de agora volta."
else aviso "  A BIOS não aceitou a opção automática. Ao ligar, abra o menu de boot da BIOS, ou o do Bazzite, e escolha \"CronOS (teste)\"."; fi
echo "  Para abrir o CronOS em outro dia: bash cronos.sh instalar"
echo "  Para desistir: bash cronos.sh desfazer"
[ -t 0 ] && pergunta "Reiniciar agora no CronOS?" && systemctl reboot
exit 0
