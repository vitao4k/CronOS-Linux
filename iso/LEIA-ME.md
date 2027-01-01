# CronOS 1.1

Liga direto no CronOS Launcher, com o KDE Plasma a um botão de distância. Feito para a AMD BC-250, sobre o CachyOS.
Dá para testar sem instalar, na máquina virtual ou no PC de verdade, e depois instalar no disco interno, tudo sem pendrive.

## 1. Montar a ISO no Bazzite

1. Extraia esta pasta no SSD que tem espaço (36 GB livres). Serve exFAT, NTFS, ext4 ou btrfs.
2. Abra o Konsole nessa pasta, no modo desktop, e rode:

       bash cronos.sh

Ele pede a senha de administrador, baixa o CachyOS, monta a ISO e abre a máquina virtual. Nada é instalado no Bazzite: tudo
fica em `trabalho.img`, nesta pasta, e `bash cronos.sh limpar` apaga.

| Comando | O que faz |
|---|---|
| `bash cronos.sh instalar` | prepara o PC para ligar no CronOS pela ISO do SSD (parte 2) |
| `bash cronos.sh desfazer` | tira o CronOS das opções de boot do Bazzite |
| `bash cronos.sh vm disco` | máquina virtual com um disco vazio: dá para ensaiar a instalação inteira |
| `bash cronos.sh vm` | só abre a máquina virtual, com o controle que estiver ligado |
| `bash cronos.sh vm usb` | o mesmo, mas entrega a porta USB inteira: testa também o driver do controle no CronOS |
| `bash cronos.sh vm bios` | o mesmo, sem UEFI, se a tela não aparecer |
| `bash cronos.sh montar` | monta de novo, sem baixar o que já tem |
| `bash cronos.sh atualizar` | aceita versões novas do kernel e do Mesa da BC-250 |

## 2. Ligar o PC no CronOS, sem pendrive e sem formatar o SSD

A pasta precisa estar no SSD externo, e não no disco do Bazzite. O Secure Boot precisa estar desligado na BIOS.

1. Feche a Steam e o launcher, e rode `bash cronos.sh instalar`. Ele:
   - pergunta o que copiar do disco interno para `copia/`, no SSD: só o essencial, um por um, tudo ou nada. O que já está no SSD não entra: não sai
     do lugar. Mesmo com os jogos no SSD, costumam ficar no disco interno os saves da Epic e da GOG e os mundos do Minecraft;
   - põe o CronOS na partição de boot, **só para a próxima vez** que o PC ligar. O Bazzite continua inteiro.
2. Reinicie. O PC abre o CronOS pela ISO do SSD. Teste vídeo, som, controle, rede e um jogo. Nada foi apagado ainda.
3. Se travar ou a tela ficar preta, desligue e ligue: volta o Bazzite. Para tentar o kernel reserva, rode `bash cronos.sh instalar` de novo e
   escolha essa opção no menu que aparece ao ligar.

O SSD não é formatado nem reparticionado em nenhum momento. O instalador nem deixa escolhê-lo.

## 3. Instalar

**Apaga o disco escolhido inteiro, com o Bazzite.** Antes, tenha à mão um pendrive de 8 GB ou outro PC: se a instalação parar no meio, é por
eles que se conserta o que a recuperação não alcançar. Copie também para outro lugar o que não pode perder de jeito nenhum.

Com o PC ligado na ISO: **Início > Instalar o CronOS**. São cinco perguntas: idioma e teclado, disco, usuário, senha e, se houver cópia, se ela volta.

- A cópia é conferida de novo antes de apagar. Se tiver defeito, a instalação não começa.
- A primeira coisa gravada no disco é a **Recuperação**: se faltar luz no meio, o PC ainda abre a ISO do SSD.
- O SSD dos jogos fica no mesmo endereço de antes (`/run/media/system/...`), e a Steam e o launcher continuam achando os jogos.
- Não voltam, de propósito: os logins da Steam, da Epic, da GOG e do RecompLauncher. Entre de novo em cada um.
- Os seus arquivos continuam em `copia/` depois. Apague a pasta quando tiver certeza de que está tudo certo.
- Não apague `cronos-iso` do SSD: a Recuperação usa a ISO que está nela.

## 4. Depois de instalado

- **Atualizar o sistema:** Configurações > Sistema > Atualizações. Mostra o que há de novo, guarda o sistema atual e atualiza. O kernel e o Mesa da
  BC-250 só mudam para versões conferidas, que chegam junto com o launcher. Não rode `pacman -Syu` por fora: funciona, mas não guarda a volta.
- **Atualizar o launcher:** baixe o AppImage novo para a pasta Downloads. A mesma tela o encontra, testa e troca. Se a versão nova não abrir, a
  anterior volta sozinha.
- **Mouse ou controle mudo na primeira ISO 1.0:** era a opção `iommu=off`, que desligava as portas USB 2.0. O launcher 1.3.2 corrige sozinho: ao
  abrir, ele pede a senha e depois para reiniciar.
- **Voltar à versão anterior:** na mesma tela. Se o sistema nem abrir, escolha "CronOS, antes da última atualização" no menu ao ligar.
  Jogos e arquivos não voltam no tempo, só o sistema.
- **Temperatura:** a proteção vem ligada em 85 graus. Avisa após 10 segundos, reduz o clock após 2 minutos e desliga após mais 2, se não esfriar.
  Configurações > Sistema muda o limite (80 a 95) ou desliga.
- **Proteções da CPU:** vêm ligadas. Desligar pode dar algum desempenho e enfraquece a segurança. Pede a senha e vale depois de reiniciar.
- **Menu ao ligar:** aparece por 3 segundos. Segure a barra de espaço para ele não sumir.
- **Se algo der errado:** rode `cronos-relatorio` no Terminal e mande o arquivo que ele criar.

## Na máquina virtual

- O controle funciona se estiver ligado **antes** de abrir a máquina virtual. Até ela fechar, ele não responde no Bazzite.
- O teclado também controla o launcher: setas, Enter, Esc, F2 (opções), F10 (menu), PgUp e PgDn (abas).
- **Menu > Ir para o modo desktop** abre o KDE. O ícone **Modo de Jogo**, na área de trabalho, traz de volta.
- Clock, CUs, sensores e desempenho em jogos não funcionam ali: dependem da placa de verdade.
- Com `vm disco`, a instalação é a de verdade, em um disco de mentira (`disco-vm.qcow2`). Só a cópia dos seus dados não aparece ali.
- `relatorio-vm.txt` é escrito sozinho durante o teste. Se algo der errado, é ele que ajuda, junto com `montagem.log`.

## O que vai na ISO

- Kernel 7.4.0 e Mesa 26.3.3 com os patches da BC-250, de [linux-cachyos-bc250](https://github.com/MastaG/linux-cachyos-bc250).
  As versões e as somas estão em `versoes-bc250.txt`: um arquivo diferente faz a montagem parar.
- Kernel LTS do CachyOS, como reserva, no menu que aparece ao ligar.
- CronOS Launcher, Gamescope, Steam, Proton-CachyOS, umu, GameMode, MangoHud e o governador da GPU.
- KDE Plasma, Firefox, Discover com Flathub, Dolphin, Konsole, Kate, Ark e Spectacle.
- Ao abrir um jogo, os outros programas fecham, e o serviço do CronOS para temporizadores, índices e o que mais estiver rodando à toa. Tudo volta
  quando o jogo termina, mesmo se ele ou o launcher cair. Segurança, rede, som, controles e temperatura nunca são tocados. A lista está em
  `dados/servico/jogo.py`, no código do launcher.
- Memória, para evitar engasgos (`pacotes/cronos-sistema/arquivos/systemd`):
  - durante um jogo, 60% da RAM é dele por preferência: se faltar, o Linux tira primeiro dos outros. Som e tela têm a parte deles;
  - o Linux junta memória livre mais cedo, antes de o jogo precisar;
  - a memória compactada (zram) usa lz4, mais rápido para devolver. Dá para trocar por zstd em Configurações > Desempenho;
  - até 10 GB de shaders prontos no disco. A Steam cuida dos dela à parte;
  - desligada a proteção do CachyOS que podia fechar um jogo com memória livre.
- O adaptador USB do GameSir Nova Lite ganha um tempo a mais ao ligar (`usbcore.quirks=045e:028e:g`), correção da comunidade para ele não
  entrar no modo errado.
- Os Protons do sistema funcionam na versão nova da Steam, que os procura em um endereço errado.
- As 40 CUs começam desligadas. O serviço de ajustes do launcher já vem autorizado.

## Onde mexer

- `perfil/packages.x86_64`: programas da ISO
- `perfil/airootfs/root/customize_airootfs.sh`: usuário, serviços e idioma
- `pacotes/cronos-sistema`: sessões, troca de modo e padrões do KDE
- `pacotes/cronos-launcher`: o launcher (o código está em `codigo.tar.gz`)
- `dentro/`: o que roda no contêiner
