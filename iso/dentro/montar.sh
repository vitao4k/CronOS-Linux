#!/usr/bin/env bash
# Roda dentro do contêiner do CachyOS, como administrador DELE. Não mexe no computador: só vê /trabalho e /projeto.
set -euo pipefail
umask 022
etapa() { printf '\n\033[1;36m==> %s\033[0m\n' "$*"; }
parar() { printf '\n\033[1;31mPAREI: %s\033[0m\n' "$*" >&2; exit 1; }
trap 'printf "\n\033[1;31mDeu erro na etapa acima (linha %s de montar.sh).\033[0m\n" "$LINENO" >&2' ERR

T=/trabalho P=/projeto R=/trabalho/repo

# Servidores de download caem, ou ficam pela metade durante uma atualização. Antes de desistir, tenta de novo começando por outro.
# O que já chegou fica guardado. Isto só muda as listas de dentro do contêiner.
G='https://geo.mirror.pkgbuild.com/$repo/os/$arch'
[ ! -f /etc/pacman.d/mirrorlist ] || grep -qxF "Server = $G" /etc/pacman.d/mirrorlist || sed -i "1i Server = $G" /etc/pacman.d/mirrorlist
trocar_servidor() {
    local f s
    for f in /etc/pacman.d/*mirrorlist; do
        s=$(grep -m1 '^Server' "$f") || continue
        grep -vxF "$s" "$f" > /tmp/lista-nova || true
        echo "$s" >> /tmp/lista-nova
        cat /tmp/lista-nova > "$f"
    done
}
insistir() {
    local n
    for n in 1 2 3 4 5 6; do
        "$@" && return 0
        [ "$n" = 6 ] && break
        printf '\n\033[1;33m  Um servidor de download falhou. Tentando com outro (%s de 5)...\033[0m\n' "$n"
        rm -f /var/cache/pacman/pkg/*.part $T/bd/db.lck /var/lib/pacman/db.lck
        trocar_servidor
        sleep $((n * 3))
    done
    parar "$SEM_SERVIDOR"
}
# Todos os programas da ISO. O pacman abandona um servidor depois de três erros e nem tenta o resto: aí busca só o que falta, um por um.
baixar_programas() {
    local pac=(pacman --config "$L/pacman.conf" --dbpath $T/bd) lista rodada n f faltam
    lista=$(grep -v '^#' "$L/packages.x86_64")
    "${pac[@]}" -Syyw --noconfirm $lista && return 0
    for rodada in 1 2 3 4 5; do
        printf '\n\033[1;33m  Um servidor de download falhou. Buscando em outro o que falta (%s de 5)...\033[0m\n' "$rodada"
        rm -f /var/cache/pacman/pkg/*.part $T/bd/db.lck
        trocar_servidor
        sleep $((rodada * 2))
        "${pac[@]}" -Syy >/dev/null 2>&1 || continue
        faltam=()
        while read -r n f; do [ -z "$f" ] || [ -e "/var/cache/pacman/pkg/$f" ] || faltam+=("$n"); done < <("${pac[@]}" -Sp --print-format '%r/%n %f' $lista 2>/dev/null)
        echo "  faltam ${#faltam[@]}"
        for n in "${faltam[@]}"; do "${pac[@]}" -Swdd --noconfirm "$n" >/dev/null 2>&1 || true; done
        "${pac[@]}" -Sw --noconfirm $lista && return 0
    done
    parar "$SEM_SERVIDOR"
}
SEM_SERVIDOR="os servidores de download não responderam direito. Confira a internet e rode de novo daqui a pouco: o que já foi baixado está guardado."
mkdir -p $T/{cache/bc250,cache/fontes,cache/pacotes,repo,saida}
# O que for baixado fica guardado para a próxima montagem. Os nossos pacotes, não: podem ter mudado sem mudar de versão.
rm -f $T/cache/pacotes/{cronos-,cyan-skillfish}*
rm -rf /var/cache/pacman/pkg && ln -s $T/cache/pacotes /var/cache/pacman/pkg

etapa "1 de 6: preparando as ferramentas"
insistir pacman -Syyu --needed --noconfirm archiso base-devel git cmake rust python zstd curl \
    qt6-base qt6-declarative qt6-svg qt6-imageformats sdl2-compat libxcb xcb-util xcb-util-keysyms libvterm libarchive libglvnd mesa libdrm

# O SSD pode estar em um sistema de arquivos sem permissões do Linux (exFAT, NTFS): a cópia daqui tem as certas.
rm -rf $T/fonte && mkdir -p $T/fonte
cp -r $P/pacotes $P/perfil $T/fonte/
find $T/fonte -type d -exec chmod 755 {} + ; find $T/fonte -type f -exec chmod 644 {} +

etapa "2 de 6: kernel e Mesa da BC-250"
rm -rf $R && mkdir -p $R
python3 -I $P/dentro/bc250.py $T/cache/bc250 $P/versoes-bc250.txt $R ${CRONOS_ATUALIZAR:+atualizar}

# O atualizador do CronOS confere pelas mesmas versões que estão nesta ISO.
cp $P/versoes-bc250.txt $T/fonte/pacotes/cronos-launcher/versoes.txt

etapa "3 de 6: compilando o launcher e o governador da GPU"
id montador >/dev/null 2>&1 || useradd -m montador
chown -R montador: $T/fonte/pacotes $T/cache/fontes
for p in cyan-skillfish-governor-smu cronos-launcher cronos-sistema; do
    cd $T/fonte/pacotes/$p
    # Só recompila o que mudou.
    marca=$T/cache/pronto-$p-$(find . -type f -exec sha256sum {} + | sort | sha256sum | cut -c1-16)
    if [ ! -d "$marca" ]; then
        rm -rf $T/cache/pronto-$p-*
        sudo -u montador env HOME=/home/montador SRCDEST=$T/cache/fontes PKGEXT=.pkg.tar.zst MAKEFLAGS="-j$(nproc)" makepkg -df --noconfirm
        mkdir -p "$marca.novo" && cp ./*.pkg.tar.zst "$marca.novo/" && mv "$marca.novo" "$marca"
    else echo "  $p: sem mudanças"; fi
    cp "$marca"/*.pkg.tar.zst $R/
done
repo-add -q $R/cronos.db.tar.gz $R/*.pkg.tar.zst

etapa "4 de 6: conferindo se todos os programas existem"
L=$T/fonte/perfil
sed -i "s|@REPO@|$R|" $L/pacman.conf
mkdir -p $T/bd
insistir pacman --config $L/pacman.conf --dbpath $T/bd -Syy >/dev/null
grep -v '^#' $L/packages.x86_64 | grep . > $T/lista
if ! pacman --config $L/pacman.conf --dbpath $T/bd -Sp --print-format %n $(cat $T/lista) >$T/erro 2>&1; then
    faltam=()
    while read -r n; do
        pacman --config $L/pacman.conf --dbpath $T/bd -Spdd "$n" >/dev/null 2>&1 && continue
        if grep -qx "$n" $L/opcionais.txt; then echo "  sem $n: não existe mais, e a ISO segue sem ele"; sed -i "/^$n\$/d" $L/packages.x86_64
        else faltam+=("$n"); fi
    done < $T/lista
    [ ${#faltam[@]} = 0 ] || parar "estes programas mudaram de nome ou saíram do CachyOS: ${faltam[*]}. Me mande esta mensagem."
    pacman --config $L/pacman.conf --dbpath $T/bd -Sp --print-format %n $(grep -v '^#' $L/packages.x86_64) >$T/erro 2>&1 || { tail -n 30 $T/erro; parar "há programas que não combinam entre si. Me mande as linhas acima."; }
fi
rm $L/opcionais.txt
echo "Baixando os programas..."
baixar_programas
# As versões que uma atualização comum não pode trocar.
awk '!/^#/{print $1}' $P/versoes-bc250.txt > $L/airootfs/root/fixos
curl -fsSL -o $L/airootfs/root/flathub.flatpakrepo https://dl.flathub.org/repo/flathub.flatpakrepo || echo "  sem o Flathub desta vez"

etapa "5 de 6: montando o sistema (a parte mais demorada)"
mkiso() { rm -rf $T/iso-trabalho $T/saida/*; mkarchiso -v -w $T/iso-trabalho -o $T/saida $L 2>&1 | tee $T/mkarchiso.log; }
# Só repete se o problema foi baixar: qualquer outro erro seria o mesmo de novo.
if ! mkiso; then
    grep -q "failed to retrieve\|failed to synchronize" $T/mkarchiso.log || parar "a montagem falhou."
    trocar_servidor
    baixar_programas
    mkiso || parar "a montagem falhou."
fi
# O mkarchiso segue em frente mesmo quando a imagem de boot sai quebrada, e a ISO não ligaria.
! grep -q "errors were encountered during the build\|No modules were added" $T/mkarchiso.log || parar "a imagem de boot saiu incompleta."
rm -rf $T/iso-trabalho

etapa "6 de 6: guardando a ISO"
iso=$(ls $T/saida/*.iso)
cp "$iso" $P/CronOS-1.0.iso.parte && mv $P/CronOS-1.0.iso.parte $P/CronOS-1.0.iso
rm "$iso"
(cd $P && sha256sum CronOS-1.0.iso > CronOS-1.0.sha256)
echo "Pronto: CronOS-1.0.iso, $(du -h $P/CronOS-1.0.iso | cut -f1)"
