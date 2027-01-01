#!/bin/bash
# Memória swap do CronOS. Uso (como administrador), um ou mais pares:
#   swap.sh arquivo GB       arquivo de swap em /var/swap/cronos (0 = remover)
#   swap.sh zram PORCENTO    memória compactada, em % da RAM (0 = desligar)
#   swap.sh compressao lz4|zstd   como a memória compactada guarda: mais rápida ou mais apertada
#   swap.sh uso N            vm.swappiness: quanto maior, mais cedo o sistema usa a swap
# Só mexe no que é dele. O que já existia no sistema ganha uma cópia (.antes-do-cronos) antes de mudar.
set -u
R=${CRONOS_SWAP_RAIZ:-}                      # outra pasta no lugar de "/", nos testes
ARQ=/var/swap/cronos; UNI=/etc/systemd/system/var-swap-cronos.swap; ZCONF=/etc/systemd/zram-generator.conf; ZUNI=/etc/systemd/system/cronos-zram.service
ZALG=/etc/systemd/zram-generator.conf.d/90-cronos.conf
SCONF=/etc/sysctl.d/zz-cronos-memoria.conf; SVELHO=/etc/sysctl.d/99-cronos-memoria.conf; SUNI=/etc/systemd/system/cronos-swappiness.service
erro() { echo "Não deu certo: $*"; exit 1; }
[ "$(id -u)" = 0 ] || [ -n "$R" ] || erro "precisa de administrador (sudo)."
copia() { [ -e "$R$1" ] && [ ! -e "$R$1.antes-do-cronos" ] && cp -a "$R$1" "$R$1.antes-do-cronos"; return 0; }
livre_kb() { awk '/^MemAvailable:/ {print $2}' "$R/proc/meminfo"; }
usado_kb() { awk -v a="$1" '$1 == a {print $4}' "$R/proc/swaps"; }
# Desligar uma swap traz o que está nela de volta para a RAM: só com folga.
desligar() {
  local u; u=$(usado_kb "$1"); [ -n "$u" ] || return 0
  [ "$u" -lt $(($(livre_kb) * 8 / 10)) ] || erro "há $((u / 1024)) MB em uso na swap e não cabem na memória livre. Feche jogos e programas e tente de novo."
  echo "  Esvaziando $1..."; swapoff "$1" || erro "não consegui desligar $1."
}

arquivo() {
  local gb=$1 fs livre
  systemctl disable var-swap-cronos.swap >/dev/null 2>&1
  desligar "$ARQ"
  rm -f "$R$ARQ" "$R$UNI"
  systemctl daemon-reload
  if [ "$gb" = 0 ]; then echo "Arquivo de swap removido."; return; fi
  mkdir -p "$R/var"
  livre=$(($(stat -f -c '%a * %S' "$R/var") / 1073741824))
  [ "$livre" -ge $((gb + 10)) ] || erro "o disco tem só $livre GB livres. Para $gb GB de swap, deixe pelo menos $((gb + 10))."
  fs=${CRONOS_SWAP_FS:-$(stat -f -c %T "$R/var")}
  echo "  Criando $gb GB em $ARQ ($fs)..."
  case $fs in
    btrfs)
      # Em uma área própria, para não entrar nas cópias automáticas do sistema; e sem compactação, que a swap não aceita.
      [ -d "$R/var/swap" ] || btrfs subvolume create "$R/var/swap" >/dev/null || erro "não consegui criar a área da swap."
      btrfs filesystem mkswapfile --size "${gb}g" "$R$ARQ" >/dev/null 2>&1 || {
        rm -f "$R$ARQ"; : > "$R$ARQ" && chattr +C "$R$ARQ" && chmod 600 "$R$ARQ" && fallocate -l "${gb}G" "$R$ARQ" && mkswap "$R$ARQ" >/dev/null || { rm -f "$R$ARQ"; erro "não consegui criar o arquivo."; }; } ;;
    ext2/ext3 | xfs | ext4)
      mkdir -p "$R/var/swap"; : > "$R$ARQ" && chmod 600 "$R$ARQ" && fallocate -l "${gb}G" "$R$ARQ" && mkswap "$R$ARQ" >/dev/null || { rm -f "$R$ARQ"; erro "não consegui criar o arquivo."; } ;;
    *) erro "este formato de disco ($fs) não aceita arquivo de swap." ;;
  esac
  chmod 700 "$R/var/swap"; chmod 600 "$R$ARQ"
  command -v chcon >/dev/null && chcon -t swapfile_t "$R$ARQ" 2>/dev/null       # SELinux (Fedora, Bazzite)
  # Prioridade baixa: a memória compactada, muito mais rápida, é usada primeiro.
  printf '# gb %s\n[Unit]\nDescription=Arquivo de swap (CronOS)\n\n[Swap]\nWhat=%s\nPriority=10\n\n[Install]\nWantedBy=swap.target\n' "$gb" "$ARQ" > "$R$UNI" || erro "não consegui gravar o serviço."
  systemctl daemon-reload
  systemctl enable --now var-swap-cronos.swap >/dev/null 2>&1 || { systemctl disable var-swap-cronos.swap >/dev/null 2>&1; rm -f "$R$ARQ" "$R$UNI"; systemctl daemon-reload; erro "o sistema não aceitou o arquivo de swap. Nada ficou ligado."; }
  echo "Arquivo de swap de $gb GB ligado, agora e sempre que o PC ligar."
}

# ---- Memória compactada ----
# Pelo zram-generator, se ele existe e o sistema não o bloqueou. Senão, por um serviço nosso, que não depende dele.
bloqueado() { grep -qwE 'systemd\.zram=(0|no|false|off)' "$R/proc/cmdline" 2>/dev/null; }
gerador() { local d; for d in /usr/lib /etc /usr/local/lib; do [ -x "$R$d/systemd/system-generators/zram-generator" ] && return 0; done; return 1; }
ligada() { grep -q '^/dev/zram' "$R/proc/swaps"; }
zswap() { [ "$(cat "$R/sys/module/zswap/parameters/enabled" 2>/dev/null)" = "$1" ]; }

# A compactação escolhida na tela; sem escolha, a do sistema (no CronOS, lz4); senão, zstd.
escolhida() { local f; for f in "$R$ZALG" "$R/usr/lib/systemd/zram-generator.conf.d/50-cronos.conf"; do sed -n 's/^compression-algorithm = \([a-z0-9]*\)$/\1/p' "$f" 2>/dev/null; done | grep -m1 . || echo zstd; }
# "/sys/block/zram0/comp_algorithm" lista o que o kernel sabe fazer, com o que está em uso entre colchetes.
em_uso() { sed -n 's/.*\[\(.*\)\].*/\1/p' "$R/sys/block/${1#/dev/}/comp_algorithm" 2>/dev/null; }

compressao() {
  local alg=$1 d l tudo=1 antes='' nosso=0
  l=$(awk '/^\/dev\/zram/ {print $1}' "$R/proc/swaps")
  for d in $l; do
    grep -qw "$alg" "$R/sys/block/${d#/dev/}/comp_algorithm" || erro "este kernel não tem a compactação $alg."
    [ "$(em_uso "$d")" = "$alg" ] || tudo=0
  done
  [ -e "$R$ZUNI" ] && nosso=1
  if [ -n "$l" ] && [ $tudo = 0 ] && [ $nosso = 0 ] && ! gerador; then erro "a memória compactada deste sistema foi criada por outro programa. Escolha o tamanho dela aqui primeiro."; fi
  [ -e "$R$ZALG" ] && antes=$(cat "$R$ZALG")
  mkdir -p "$R${ZALG%/*}"
  gravar_alg() { printf '# Criado pelo CronOS\n[zram0]\ncompression-algorithm = %s\n' "$1" > "$R$ZALG"; [ $nosso = 0 ] || sed -i "s/--algorithm [a-z0-9]*/--algorithm $1/" "$R$ZUNI"; systemctl daemon-reload; }
  desligada=0
  if [ -n "$l" ] && [ $tudo = 0 ]; then for d in $l; do desligar "$d"; done; desligada=1; fi
  gravar_alg "$alg" || erro "não consegui gravar a configuração."
  if [ $desligada = 0 ]; then echo "Compactação da memória: $alg."; return; fi
  religar() {
    if [ $nosso = 1 ]; then
      # O swapoff já foi feito: aqui só se libera o dispositivo antigo.
      systemctl stop cronos-zram.service >/dev/null 2>&1
      for d in $l; do zramctl --reset "$d" >/dev/null 2>&1; done
      systemctl start cronos-zram.service >/dev/null 2>&1
    else
      for d in $l; do systemctl stop "systemd-zram-setup@${d#/dev/}.service" >/dev/null 2>&1; done
      for d in $l; do systemctl start "systemd-zram-setup@${d#/dev/}.service" "dev-${d#/dev/}.swap" >/dev/null 2>&1; done
    fi
  }
  religar
  if ligada; then echo "Compactação da memória: $alg, agora e sempre que o PC ligar."; return; fi
  if [ -n "$antes" ]; then printf '%s\n' "$antes" > "$R$ZALG"; else rm -f "$R$ZALG"; fi
  [ $nosso = 0 ] || sed -i "s/--algorithm [a-z0-9]*/--algorithm $(escolhida)/" "$R$ZUNI"
  systemctl daemon-reload; religar
  erro "o sistema não aceitou a compactação $alg. $(ligada && echo 'A anterior voltou.' || echo 'A memória compactada ficou desligada até reiniciar.')"
}

zram() {
  local p=$1 d kb estava=0
  for d in $(awk '/^\/dev\/zram/ {print $1}' "$R/proc/swaps"); do desligar "$d"; done
  systemctl disable --now cronos-zram.service >/dev/null 2>&1
  if grep -q '^# zswap estava ligada' "$R$ZUNI" 2>/dev/null; then estava=1; fi
  rm -f "$R$ZUNI"
  systemctl stop systemd-zram-setup@zram0.service >/dev/null 2>&1
  if gerador || [ -e "$R$ZCONF" ]; then copia "$ZCONF"; echo '# Desligado pelo CronOS' > "$R$ZCONF" || erro "não consegui gravar a configuração."; fi
  systemctl daemon-reload
  if [ "$p" = 0 ]; then
    [ $estava = 1 ] && echo Y > "$R/sys/module/zswap/parameters/enabled"
    echo "Memória compactada desligada."; return
  fi
  # As duas compactam a mesma memória: juntas, gastam processador à toa.
  if zswap Y; then estava=1; echo N > "$R/sys/module/zswap/parameters/enabled"; fi
  if gerador && ! bloqueado && [ $estava = 0 ]; then
    printf '# Criado pelo CronOS\n[zram0]\nzram-size = ram * %s / 100\ncompression-algorithm = %s\nswap-priority = 100\nfs-type = swap\n' "$p" "$(escolhida)" > "$R$ZCONF" || erro "não consegui gravar a configuração."
    systemctl daemon-reload
    systemctl start systemd-zram-setup@zram0.service dev-zram0.swap >/dev/null 2>&1
    if ligada; then echo "Memória compactada em $p% da RAM, agora e sempre que o PC ligar."; return; fi
    echo '# Desligado pelo CronOS' > "$R$ZCONF"; systemctl daemon-reload
  fi
  command -v zramctl >/dev/null || erro "falta o zramctl (pacote util-linux)."
  kb=$(($(awk '/^MemTotal:/ {print $2}' "$R/proc/meminfo") * p / 100))
  {
    printf '# Criado pelo CronOS\n# porcento %s\n' "$p"
    [ $estava = 1 ] && echo '# zswap estava ligada'
    printf '[Unit]\nDescription=Memória compactada (CronOS)\nAfter=systemd-modules-load.service\n\n[Service]\nType=oneshot\nRemainAfterExit=yes\n'
    [ $estava = 1 ] && echo "ExecStart=-/bin/sh -c 'echo N > /sys/module/zswap/parameters/enabled'"
    echo "ExecStart=/bin/sh -c 'modprobe zram; d=\$\$(zramctl --find --size ${kb}KiB --algorithm $(escolhida)) && mkswap \"\$\$d\" && swapon -p 100 \"\$\$d\" && echo \"\$\$d\" > /run/cronos-zram'"
    echo "ExecStop=/bin/sh -c 'd=\$\$(cat /run/cronos-zram) && swapoff \"\$\$d\" && zramctl --reset \"\$\$d\"'"
    printf '\n[Install]\nWantedBy=multi-user.target\n'
  } > "$R$ZUNI" || erro "não consegui gravar o serviço."
  systemctl daemon-reload
  systemctl enable --now cronos-zram.service >/dev/null 2>&1
  ligada || { systemctl disable --now cronos-zram.service >/dev/null 2>&1; rm -f "$R$ZUNI"; systemctl daemon-reload
    [ $estava = 1 ] && echo Y > "$R/sys/module/zswap/parameters/enabled"; erro "este kernel não aceitou a memória compactada."; }
  echo "Memória compactada em $p% da RAM, agora e sempre que o PC ligar."
  [ $estava = 1 ] && echo "  O zswap ficou desligado enquanto ela estiver em uso: os dois juntos compactariam duas vezes."
  return 0
}

# ---- Quando usar a swap ----
uso() {
  local v
  mkdir -p "$R/etc/sysctl.d" "$R/etc/systemd/system"
  # Vale o último arquivo em ordem alfabética: com "zz", o nosso ganha dos que outros guias e programas deixam lá.
  printf '# Criado pelo CronOS\nvm.swappiness = %s\n' "$1" > "$R$SCONF" || erro "não consegui gravar a configuração."
  rm -f "$R$SVELHO" "$R$SVELHO.antes-do-cronos"
  # Alguns programas mudam o valor depois que o PC liga. Este serviço roda por último e repõe o escolhido.
  printf '# Criado pelo CronOS\n[Unit]\nDescription=Uso da swap (CronOS)\nAfter=multi-user.target tuned.service\n\n[Service]\nType=simple\nExecStart=/bin/sh -c "sleep 5; sysctl -q -w vm.swappiness=%s"\n\n[Install]\nWantedBy=graphical.target\n' "$1" > "$R$SUNI" || erro "não consegui gravar o serviço."
  systemctl daemon-reload
  systemctl enable cronos-swappiness.service >/dev/null 2>&1
  sysctl -q -w "vm.swappiness=$1" || erro "o sistema recusou o valor."
  v=$(cat "$R/proc/sys/vm/swappiness")
  [ "$v" = "$1" ] || erro "o sistema manteve $v no lugar de $1."
  echo "Uso da swap ajustado para $1, agora e sempre que o PC ligar."
}

[ $# -ge 2 ] && [ $(($# % 2)) = 0 ] || erro "uso: arquivo GB | zram PORCENTO | compressao lz4 ou zstd | uso N"
for x in "$@"; do case $x in arquivo | zram | uso | compressao | lz4 | zstd) ;; *[!0-9]* | '') erro "valor inválido: $x" ;; *) [ "$x" -le 200 ] || erro "valor alto demais: $x" ;; esac; done
# Cada parte por si: se uma falhar, as outras ainda são aplicadas.
falhou=0
while [ $# -ge 2 ]; do
  (
    if [ "$1" = compressao ]; then case $2 in lz4 | zstd) compressao "$2"; exit 0 ;; *) erro "compactação desconhecida: $2" ;; esac; fi
    [[ $2 =~ ^[0-9]+$ ]] || erro "valor inválido: $2"
    case $1 in
      arquivo) [ "$2" -le 64 ] || erro "no máximo 64 GB."; arquivo "$2" ;;
      zram) zram "$2" ;;
      uso) uso "$2" ;;
      *) erro "opção desconhecida: $1" ;;
    esac
  ) || falhou=1
  shift 2
done
echo
if [ $falhou = 0 ]; then echo "Pronto. Volte às Configurações para conferir."; else echo "Uma parte não foi aplicada: veja o motivo acima."; fi
exit $falhou
