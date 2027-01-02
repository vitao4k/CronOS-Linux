# CronOS Launcher: versão 1.6.1

Modo de jogo do CronOS em C++ e Qt 6/QML. Abre jogos nativos, jogos de Windows pelo Proton, a
biblioteca da Steam, instala jogos da Epic e da GOG, e agora tem Configurações, Terminal e o
ajuste de frequência da BC-250.

## Jeito mais fácil: AppImage

No CachyOS, instale antes o que o launcher usa:

    sudo pacman -S --needed gamescope umu-launcher proton-cachyos-slr steam \
      python qt6-webengine

- `umu-launcher` e `proton-cachyos-slr`: jogos de Windows. Na primeira vez, o umu baixa o runtime da Steam.
- `steam`: jogos da Steam. O login é um só, no programa dela: Loja > Steam > Abrir a Steam.
- `python`: Legendary (Epic) e gogdl (GOG), que já vêm dentro do AppImage.
- `qt6-webengine`: a janela de login da Epic e da GOG.

No Bazzite, `gamescope`, `umu-launcher`, `steam` e `python` já costumam vir no sistema. Falta o navegador do login:

    rpm-ostree install qt6-qtwebengine
    systemctl reboot        # sem reiniciar, os pacotes não passam a valer

No Fedora comum: `sudo dnf install gamescope steam qt6-qtwebengine`.

Depois:

    chmod +x CronOS-Launcher-x86_64.AppImage
    ./CronOS-Launcher-x86_64.AppImage --gamescope   # como em um console (recomendado)
    ./CronOS-Launcher-x86_64.AppImage --janela      # em janela, no desktop

Exige glibc 2.38 ou mais nova. Se o FUSE não estiver disponível, acrescente
`--appimage-extract-and-run`.

## Steam

Com o programa da Steam instalado e a sua conta aberta nele, a biblioteca aparece sozinha em Loja > Steam:
jogos instalados e os que faltam instalar. Não é preciso entrar em nada.

- **De onde vem a lista:** dos arquivos que a Steam deixa no computador, só para leitura. Nomes e capas vêm da
  API pública da loja. A Steam nem sempre registra tudo ali. Se faltar algum jogo: X (ou F2) > Ler a lista completa.
- **Lista completa:** abre a página oficial da Steam para você entrar. A janela lê só os números dos seus jogos e
  se apaga ao fechar. Senha, cookies e códigos de acesso não chegam ao launcher. O que fica salvo é
  `~/.local/share/cronos/lojas/steam-conta.json`, com números de jogos.
- **Instalar:** a Steam abre, você confirma o disco na janela dela, e o andamento aparece no launcher: na barra de cima, na Loja e em
  Downloads. A Steam só anota o andamento de vez em quando; no meio, ele é estimado pelo que ela grava no disco.
- **Jogar:** direto pelo launcher. A Steam abre escondida, porque a proteção da maioria dos jogos exige que ela esteja aberta.
- **Fechar a Steam depois do jogo** (Configurações > Jogos e downloads, desligado de fábrica): libera memória. Só vale
  quando foi o launcher que a abriu, espera o envio dos saves e não fecha se houver download.

### GameMode e MangoHud nos jogos da Steam

Quem abre esses jogos é a Steam, então o launcher põe uma chamada curta nas "Opções de inicialização" de cada um. Ela lê os
ajustes na hora em que o jogo abre: ligar ou desligar o MangoHud depois não pede mais nada à Steam.

- O que você já tinha escrito continua, e vale mais que o ajuste do launcher.
- Só escreve com a Steam fechada. Se ela estiver aberta e faltar a chamada, é reiniciada uma vez ao clicar em Jogar, nunca com
  um download ou outro jogo em andamento.
- O arquivo original fica em `localconfig.vdf.antes-do-cronos`. Se o CronOS for apagado, os jogos abrem normalmente.
- Se você apagar a chamada na Steam, ela não volta sozinha. Para tirar de todos: Configurações > Sistema.
- A chamada também vale quando o jogo é aberto por dentro da Steam. Na Steam em Flatpak ela não tem efeito.

### Memória da Steam

A Steam que o launcher abre começa sem janela, sem a lista de amigos e sem usar a placa de vídeo nas páginas dela. Enquanto ela fica em segundo
plano, o que não está usando vai para a swap, e volta sozinho quando for preciso. O jogo roda em um grupo separado e não é tocado.
Configurações > Desempenho mostra a última medição.

- Precisa de swap ligada, de preferência a memória compactada, e do systemd com cgroup v2 (padrão no Bazzite, no Fedora e no Arch).
- Se a Steam tiver sido aberta junto com outros programas, começa a valer quando ela for aberta de novo.

## Steam e sites: janelas que se fecham sozinhas

Tudo que o launcher abre na Steam ou na internet é temporário: **B no controle ou Esc no teclado fecha**.

- **Sites** abrem em uma janela do próprio launcher. Fechar encerra tudo, sem navegador em segundo plano.
  LB volta a página. Sem o módulo `qtwebengine`, abre o navegador do sistema, que também fecha com B.
- Sites, Steam e programas abrem em uma janela no meio da tela. No modo de jogo, o fundo em volta fica preto.
- **Epic e GOG** abrem já conectadas, com a sessão do login feito no launcher.
- **Logins em outros sites** se apagam ao fechar. Para continuar conectado: Configurações > Contas.
  Os dados ficam em `~/.local/share/cronos/sites/`, só para o seu usuário. Desligar a opção apaga tudo.
- **A Steam** é encerrada por completo. Na tela de instalar, voltar sem confirmar também fecha. Se estiver baixando ou com um jogo aberto, só sai da tela, e fecha
  sozinha depois que o download ou o jogo termina e os saves são enviados.
- Programas abertos pela aba Apps não são temporários: continuam abertos. Neles, um toque em B é o Esc e **segurar B fecha o
  programa**, como no X da janela: se houver algo por salvar, ele pergunta.
- **A Steam abre sempre em janela**, e não em Big Picture, para entrar na conta e instalar jogos.
- **Menu > Fechar tudo** fecha o jogo, os programas, os sites e a Steam de uma vez. O launcher continua.

## Controle como mouse e teclado na tela

Valem na Steam, nos sites e nos programas da aba Apps:

| Controle | Faz |
|---|---|
| Analógico esquerdo / direito | move o ponteiro / rola a página |
| A / X | clique / clique direito |
| Y | abre o teclado (nos sites, ele aparece ao clicar em um campo) |
| Start | Enter |
| LT, segurado | ponteiro mais lento, para alvos pequenos |
| B | fecha a janela, ou o teclado se ele estiver aberto |

A velocidade do ponteiro fica em Configurações > Controles.

O teclado também está no Painel Rápido (botão central), em qualquer programa. `@` e `_` ficam na primeira página. Na tecla de
maiúsculas, um toque vale para uma letra e dois travam.
Para um programa que já entende controle: aba Apps > X > Controle como mouse.

## Fechar programas com mouse e teclado

No modo jogo não há barra de título. Mexa o mouse e um X aparece no canto superior direito do programa aberto. Alt+F4 também fecha.
No controle, segure B.

## Sons

Um som ao se mover e outro ao selecionar. Liga, desliga e volume em Configurações > Som. Não tocam durante um
jogo nem enquanto você digita no Terminal. Para trocar, substitua `dados/sons/mover.wav` e
`dados/sons/selecionar.wav` (WAV, 48 kHz, estéreo, 16 bits) e compile.

## Epic e GOG

**Entrar:** aba Loja > Epic Games ou GOG > Abrir a página de login. O controle vira mouse. Clicar em
um campo com A, ou apertar Y, abre o teclado na tela: o direcional escolhe a letra, A digita, X apaga, RB vai ao próximo campo, Menu é o
Enter e B fecha. Ele só abre e fecha quando você manda, e a página não muda de tamanho.

**Como a conta é protegida:**

- A senha é digitada na página oficial da loja, em um programa separado. O launcher não a vê nem guarda.
- A barra do topo mostra o endereço da página. Certificado inválido é recusado.
- Ficam salvos o código de acesso e a sessão do site da loja, em `~/.local/share/cronos/contas/`, que apenas o seu usuário lê.
  Quem tiver acesso ao seu usuário ou ao disco sem criptografia consegue lê-lo.
- Códigos são escondidos dos registros de erro.
- **Sair da conta** (X ou F2 na tela da loja) apaga os dois. Os jogos instalados ficam.

**Downloads:** formam uma fila, com pausa, retomada e prioridade. Eles pausam enquanto um jogo está
aberto e continuam depois, inclusive se o launcher for fechado.

**Saves na nuvem:** sincronizam ao abrir e ao fechar o jogo, quando a loja oferece. Se os dois lados
mudaram, o launcher pergunta qual usar. Antes de trocar os saves deste computador, guarda uma cópia
em `~/.local/share/cronos/copias-de-saves/` (as cinco mais novas de cada jogo).

## Configurações

Imagem (resolução de saída, limite de FPS, FSR, MangoHud), som, conexões (internet e Bluetooth), controles, desempenho, jogos e
downloads, contas, energia e sistema. Usa o que o sistema já tem: NetworkManager, BlueZ, PipeWire e logind.

- Limite de FPS e FSR valem na hora, mas só no modo de jogo (Gamescope).
- A senha do Wi-Fi vai direto ao NetworkManager. Não aparece em registros nem na lista de processos.

## Medidor de desempenho

Configurações > Imagem > Desempenho na tela. Mostra por cima do jogo FPS, uso e frequência da GPU e da CPU, memória, swap e consumo, nas
cores do tema. Cada dado pode ser ligado ou desligado. O FPS vem do Gamescope, então só aparece no modo de jogo. Na BC-250, "Memória" é o
sistema e o vídeo somados, sem a swap, e "Consumo" é o da placa inteira.

- **Uso da GPU (BC-250):** média do último segundo inteiro, com 200 leituras. O governador e o driver olham só um pedaço do segundo, e o
  número pulava de 0 a 100%.
- **Frequência da CPU:** média dos núcleos que estão trabalhando. O uso é a média de todas as threads: um jogo que ocupa 5 de 16 mostra
  uns 30%, com o clock no máximo. "Thread mais ocupada" diz se é o processador que segura o jogo.

 O MangoHud continua como opção, na mesma página.

Com o jogo na tela, o launcher vai para a memória compactada (só com zRAM ligada). Ficam o controle e o medidor.

## Desinstalar jogos adicionados pelo executável

Opções do jogo > Desinstalar. O launcher acha a pasta do jogo sozinho, mesmo com o executável em uma subpasta, mostra o caminho e o
tamanho, e só apaga depois da confirmação. Nunca apaga pastas do sistema, da Steam ou das lojas, pastas com mais de um jogo ou com
documentos, nem quando não dá para ter certeza: aí diz o motivo.

## Desempenho: como os ajustes são aplicados

Clock, tensão, unidades da GPU e swap mudam partes do sistema que só o administrador alcança. Na primeira vez, o launcher
pede a senha e instala um pequeno serviço. Depois disso, os botões "Aplicar" funcionam direto: o andamento aparece embaixo,
e no fim uma mensagem diz se deu certo.

- **O que o serviço aceita:** uma lista fechada de ajustes, cada um com limite mínimo e máximo. Ele não roda comandos, não abre
  arquivos indicados de fora e recusa qualquer campo que não conheça.
- **Quem pode pedir:** só os usuários de `/etc/cronos/permitidos`, conferidos pelo kernel. Um programa aberto por esse usuário
  também consegue pedir esses mesmos ajustes, dentro dos mesmos limites.
- **A senha** vai direto para o `sudo`. Não é guardada, não aparece em registros nem na lista de processos.
- **O que você salva** fica em `/etc/cronos/desempenho.json`. A tela compara com o que está valendo e, se algo voltou atrás, diz o
  motivo e oferece "Aplicar de novo".
- **Desligamento repentino:** um overclock salvo não é apagado. Ele só espera você aplicar de novo.
- **Ver o que foi feito:** `journalctl -u 'cronos-ajudante@*'`.
- **Remover:** Configurações > Sistema > Remover a autorização dos ajustes. O que já foi aplicado continua.

O serviço fica em `/usr/local/libexec/cronos` e só roda enquanto atende um pedido. Precisa de systemd e Python 3.

## BC-250: frequência e tensão

Precisa do `cyan-skillfish-governor-smu`. Se faltar, a própria tela instala no Bazzite e no Fedora. No Arch ele vem do AUR, pelo Terminal.

**Perfis:** Silencioso (1500 MHz), Padrão, Desempenho (2000 MHz) e Manual. O launcher só muda a faixa de frequência e o limite de
temperatura; a tensão é escolhida pelo governador, que esquece o perfil ao reiniciar. Por isso o `cronos-gpu.service` o aplica de novo.

**Tensão:** a tela lê os safe points do `config.toml` do governador. Falta de tensão é a causa mais comum de artefatos.

- **Só a máxima:** você escolhe a tensão da frequência máxima, e as outras acompanham a curva padrão. **Ponto a ponto:** cada uma separada.
- **O teste** para o governador, prende a GPU em cada frequência, com carga, e confere contas e desenhos. Se um ponto falhar, sobe de
  5 em 5 mV até passar. Para com 92 graus, ou se a placa travar três vezes.
- **Recomendada:** a tensão lida durante a carga mais 5 mV, e nunca menos do que a que passou. Sob carga, a lida costuma ficar abaixo
  da pedida: só "lida + 5" poderia virar falta de tensão.
- A tabela nova roda primeiro em um lugar que some ao reiniciar, por até 60 minutos. Só é salva se você confirmar, com cópia da antiga em
  `/etc/cyan-skillfish-governor-smu/config.toml.antes-do-cronos`.
- Passar no teste não garante todos os jogos. Se aparecer artefato, aumente. "Voltar à tensão padrão" traz a tabela do governador.

**Proteções:**

- Subir a frequência pede confirmação em 20 segundos; sem resposta, volta sozinha.
- Se a GPU chegar a 90 graus, volta ao perfil padrão.
- Se o PC desligar de repente com mais de 2000 MHz, esse clock não é aplicado na próxima vez até você pedir.
- Limites fixos: 2230 MHz, 1125 mV e 85 graus. Acima de 1085 mV a tela avisa: o chip se desgasta mais depressa.

Overclock e mudanças de tensão podem travar o PC e causar perda do que não foi salvo. As proteções reduzem o risco,
mas não o eliminam. As memórias não são alteradas.

**Clock da GPU errado (2 MHz, 5600 MHz):** com os 8 núcleos ligados, a tabela de medidas da placa muda de lugar e
o driver lê o campo errado. O launcher percebe, não mostra o valor falso e oferece ligar a opção `fix-freq` do governador. Ela
corrige o arquivo `freq1_input`, que o MangoHud também lê. Programas que leem o clock por outro caminho continuam errados.

## BC-250: unidades da GPU (CUs)

Configurações > Desempenho > Unidades da GPU. A placa vem com 24 CUs ligadas e pode ter até 40.

- **Desbloquear unidades da GPU:** mede a velocidade só com as 24, liga a quantidade escolhida de uma vez e ocupa a placa com contas de resultado conhecido. Uma unidade com
  defeito erra a conta ou trava a placa.
- **Se falhar,** o launcher testa cada par sozinho, marca os ruins e deixa ligados só os bons.
- **Se o PC travar,** desligue e ligue. Nada foi salvo, e "Continuar o teste interrompido" segue de onde parou.
- **Ganho:** no fim, mostra quantas vezes a placa ficou mais rápida em cálculo puro. Com 40, o máximo possível é 1,67. Se elas ligaram
  e a placa não acelerou, o launcher avisa. Nos jogos o ganho é menor.
- **Usar sempre** só aparece para o que passou no teste.
- **LACT mostrando 24:** o driver conta as unidades uma vez, ao ligar o PC. No CronOS, o que foi aprovado vai para uma opção do kernel
  (`amdgpu.bc250_cc_wgp_mask`), e depois de reiniciar o driver, o LACT e o Vulkan contam todas. O kernel reserva do menu de início
  continua com as 24. Nas outras distros, um serviço liga as unidades depois, e o LACT segue em 24.
- O teste para em 95 graus. Calor não conta como defeito.
- **Escolher 24 e aplicar** desfaz tudo, agora e ao ligar o PC.

O BC250 Control Center não é necessário. No primeiro desbloqueio, o launcher baixa o `bc250-cu-live-manager` (WinnieLV) do GitHub
do autor, sempre na mesma versão e conferido: ele não vem junto porque não tem uma licença clara. O programa `umr` também não é
necessário: `registros.py` faz as duas operações que ele faria, só na BC-250 e só nos três registradores das unidades
(`CC_GC_SHADER_ARRAY_CONFIG`, `SPI_PG_ENABLE_STATIC_WGP_MASK` e `RLC_PG_ALWAYS_ON_WGP_MASK`). Um teste curto não garante tudo: jogue algo pesado antes de deixar fixo.

## Durante o jogo

Configurações > Jogos e downloads > Durante o jogo.

- **Fechar os outros programas ao abrir um jogo:** como ao clicar no X. Quem tem algo por salvar pergunta, e não é derrubado. Os que ficam só
  na bandeja são encerrados depois de 4 segundos. A Steam fica para os jogos dela. Para manter um programa: Apps > opções dele.
- **Pausar o sistema durante o jogo:** o serviço de ajustes (`dados/servico/jogo.py`) para os temporizadores do sistema, congela o que está em
  segundo plano (cgroup v2) e passa a memória desses programas para a zram. Só com o jogo na tela: ao sair dele, tudo volta a andar na hora.
- Tudo volta quando o jogo termina, e também se o launcher ou o próprio serviço cair. O que mudou fica anotado em `/run/cronos/jogo.json`.
- Nunca toca em segurança, VPN, rede, som, controles, vídeo e temperatura (`PROTEGIDO`, no começo do arquivo). Na dúvida, o programa continua.

## Wine/Proton

Configurações > Sistema > Wine/Proton: os instalados (seus, da Steam e do sistema) e as fontes do ProtonPlus, com todas as versões.

- **Padrão:** a versão usada pelos jogos em Automático. Você pode escolher outra, e a padrão não pode ser removida.
- **Remover:** vale para as suas e as da Steam. Se a Steam estiver aberta, a confirmação é nela. A do sistema fica.
- **EasyAntiCheat:** usa o componente da Valve ("Proton EasyAntiCheat Runtime"). Se a Steam já o instalou, é o dela; senão, o launcher o
  baixa do catálogo do Lutris, como o Heroic faz, quando acha um jogo que precisa. Só funciona nos jogos em que o estúdio liberou o
  Linux, e a tela mostra quais, pela lista do AreWeAntiCheatYet. O launcher não altera o jogo nem o anti-cheat.
- **Fortnite e o EasyAntiCheat para Linux v2:** ele exige Secure Boot, TPM 2.0, IOMMU, lockdown e um kernel com assinatura conhecida. O
  CronOS usa um kernel próprio para a BC-250, com o IOMMU desligado, então não atende. O launcher avisa antes de abrir o jogo.
- Cada pacote vem do endereço de quem o publica. A soma é conferida quando existe; sem ela, a tela avisa antes.
- Ficam em `compatibilitytools.d`, na pasta da Steam: valem no launcher e na Steam (que precisa ser reiniciada para vê-los).
- O download continua de onde parou, e pausa durante um jogo. Sem conta, o GitHub aceita 60 consultas por hora; a lista fica guardada por uma hora.
- Fora da lista: Wine puro, porque o launcher abre os jogos pelo umu, que precisa de um Proton; e a Rosemary, que é para jogos de macOS.

## Memória swap

Configurações > Desempenho > Memória swap. Mostra o que existe e deixa mudar:

- **Memória compactada (zram):** de 25% a 100% da RAM. Usa o `zram-generator`; se ele não existir
  ou estiver bloqueado (`systemd.zram=0`), usa um serviço próprio, `cronos-zram.service`. Com ela ligada, o zswap fica desligado.
- **Tipo de compactação:** LZ4 devolve a memória mais rápido; Zstd guarda mais. A troca é na hora e não acontece com um jogo aberto. Fica em
  `/etc/systemd/zram-generator.conf.d/90-cronos.conf`.
- **Arquivo no disco:** de 4 a 32 GB, em `/var/swap/cronos`. Funciona em btrfs, ext4 e xfs. Partições de swap que já
  existiam aparecem na lista, mas não são alteradas.
- **Quando usar:** o `vm.swappiness` do sistema, em `/etc/sysctl.d/zz-cronos-memoria.conf` e no `cronos-swappiness.service`,
  para valer mesmo se outro programa ou guia escolher outro valor.

Se algo salvo não estiver valendo, a tela mostra o que você salvou, o que está em uso e por quê.

As configurações antigas ganham uma cópia `.antes-do-cronos`. A swap só é desligada se o que está nela couber na RAM livre.

## Personalização

Configurações > Sistema > Personalização: tema, cor de destaque, tamanho dos jogos, arte de fundo, cor e foto do perfil.

Cinco temas são inspirados nos consoles de uma época, com cores, fundo, formas e sons próprios: Cinza (1994), Cristal (2000),
Núcleo (2001), Lâminas (2005) e Onda (2006). Tudo neles foi desenhado e sintetizado para o CronOS (`src/fundos.cpp` e
`empacotar/sons.py`): não há logo, imagem ou som de console. O fundo em movimento para durante os jogos e após dois minutos sem uso.
O nome é o da sua conta no computador.

## RecompLauncher

- **Para instalar:** Loja > RecompLauncher > **Baixar e instalar**. Vem do GitHub de quem o faz, com a soma conferida, e fica em
  `~/Applications`. Se você já tem o AppImage, o launcher o acha e pede só para ativar, ou use **Escolher o arquivo**, em qualquer pasta.
- **Loja > RecompLauncher** mostra o catálogo dele. A busca da Loja também acha esses jogos.
- **Instalar** abre o RecompLauncher na pergunta dele. Muitos jogos pedem o arquivo do jogo original. B fecha a janela, e
  ele mesmo avisa se houver algo baixando.
- **Jogos instalados** aparecem na Biblioteca e abrem direto, sem a janela dele.
- **Nome e capa** vêm do que você escolheu lá, do catálogo dele ou, se o jogo não estiver no catálogo, da página do jogo no site.
- **X > Mudar nome e capa** muda só o que aparece aqui.

A conta, os saves na nuvem e as atualizações continuam com ele. O launcher lê só a lista de jogos e o seu nome de
usuário. Ele procura o programa instalado ou o AppImage em Downloads, na Área de Trabalho, em `~/Applications` e em
`~/AppImages`, também uma pasta para dentro.

## Visual C++

Antes de abrir um jogo de Windows da Epic, da GOG ou adicionado por executável, o launcher lê os arquivos dele, vê qual Visual C++ ele
usa e se já está no Windows daquele jogo. Se faltar, oferece **Instalar e jogar**.

- Ele usa o primeiro que servir: o que já baixou, o que veio na pasta do jogo, um `VC_redist.x64.exe` em Downloads, ou o da Microsoft,
  por mais de um endereço. O mais usado é baixado com antecedência, quando não há jogo aberto.
- Roda no Proton do próprio jogo. Os outros jogos e o sistema não mudam. Depois de instalado, o jogo usa o da Microsoft, e não o do Wine.
- Se não conseguir, a mensagem diz o que chegou, e `~/.cache/cronos/visualc/registro-download.txt` guarda cada tentativa.
- O Proton já traz um substituto, que serve para muitos jogos. **Abrir mesmo assim** não pergunta de novo.
- Para instalar depois: X no cartão do jogo > Visual C++.

## FSR 4.1

Configurações > Imagem lista os jogos de Windows que já têm DLSS, FSR 2, FSR 3 ou XeSS. Ligar um deles baixa o
[OptiScaler](https://github.com/optiscaler/OptiScaler) 0.9.5 (GPL-3.0) do endereço oficial, confere a soma do arquivo e
o coloca no jogo. Desligar traz os arquivos originais de volta.

- Jogos com anti-cheat ficam bloqueados: trocar arquivos deles pode dar banimento. Evite também em jogos com partida online.
- Precisa de um Proton recente. No jogo, escolha DLSS, XeSS ou FSR, conforme o cartão indicar.
- Na BC-250, o ganho depende do driver de vídeo. "Mostrar a marca do FSR 4 na tela" confirma se ele está ativo.

## BC-250: clock e tensão da CPU

Você escolhe clock (3500 a 4200 MHz), tensão (950 a 1300 mV) e temperatura (70 a 90 graus) máximos. "Aplicar clock da CPU" testa antes:

1. Para o governador da GPU, porque só um programa pode conversar com a placa por vez, e o liga de novo no fim.
2. Sobe de 100 em 100 MHz, com 10 segundos de carga máxima em cada passo, e baixa a curva de tensão para caber no limite.
   Depois da subida, mantém todos os núcleos no clock final, em carga máxima, por 1, 5, 15 ou 30 minutos. Cada processador tem uma
   conta presa nele, e o clock de cada núcleo é conferido o tempo todo: se um deles não acompanhar, o teste para e diz qual.
   **Carga normal:** a mesma conta do `stress`, que o BC-250 Control Center usa, mas com o resultado conferido. **Carga máxima:** contas
   vetoriais (AVX2 e FMA), como as do Prime95, que esquentam bem mais do que qualquer jogo. Até a 1.5.0 a carga era leve demais: se o seu
   clock foi aprovado por ela, o launcher pede para refazer o teste.
3. Para no clock escolhido, ou se: a tensão não couber, a temperatura chegar ao limite, o clock cair sozinho ou o processador errar uma conta.
4. Aplica o último passo que passou, em experiência por até 60 minutos: use sempre, jogue antes de decidir, ou volte ao que era. Fechar o launcher desfaz.

- O ajuste fica em `/etc/bc250-smu-oc.conf`, o mesmo arquivo do BC-250 Control Center e do `bc250-apply`. Um ajuste feito lá aparece aqui
  e continua valendo até um teste novo ser aprovado; a cópia dele fica em `bc250-smu-oc.conf.antes-do-cronos`.
- Se o serviço que aplica o ajuste for de outro programa, ele é mantido. Se for o do CronOS, depois de um desligamento repentino
  a CPU liga no padrão, e o clock salvo espera você aplicar de novo.
- Subir o clock sem limitar a tensão já queimou uma placa de um dos autores da ferramenta. Por isso não há como fazer isso aqui.
- Precisa de Python 3. A biblioteca `bc250_smu` vai junto (MIT, bc250-collective).

## Armazenamento

- **Mover jogos** (Epic e GOG): copia, confere, avisa a loja e só então apaga o original. Os da Steam são movidos pela própria Steam.
- **Limpar cache:** mostra o tamanho de cada item antes. Nunca apaga jogos nem saves.
- **Limpar sozinho** (vem desligado): abaixo do limite de espaço livre, apaga só shaders de jogos removidos e miniaturas.
- Discos USB podem ser abertos e removidos com segurança (UDisks2).
- "Sistema" é o que sobra no disco do sistema depois de descontar jogos, Proton e a sua pasta pessoal.

## Terminal

Roda o shell do seu usuário. Pelo teclado: Enter entra no terminal e F12 sai. Pelo controle: A escreve,
X traz comandos prontos e as setas para programas de tela cheia. A sessão continua com um jogo aberto.

## Outros computadores

O launcher funciona em qualquer PC com Linux. O monitor lê placas AMD e Intel pelo sistema e NVIDIA pelo driver
oficial dela. Overclock é só para a BC-250.

**Quem usa o processador:** Configurações > Desempenho mostra os programas que mais usam a CPU no momento.

**Unidades da GPU na BC-250:** o driver sempre informa as 24 de fábrica. As liberadas depois são lidas do
que o BC250 Control Center publica. Se ele ainda não foi aberto desde que o PC ligou, vale o
desbloqueio salvo no serviço dele.

## Capas

Na Loja, cada jogo tem várias opções de capa. Se uma não existe ou falha, a próxima entra no lugar.

Ao adicionar um executável, o launcher procura sozinho a capa em pé e a deitada. Sem configurar nada,
usa as artes públicas da Steam. Com o SteamGridDB há muito mais opções:

1. Entre em steamgriddb.com e abra Preferences > API para gerar uma chave grátis.
2. No launcher: Opções do jogo > Editar > Capa vertical ou horizontal > X (ou F2) para conectar o SteamGridDB.

Nessa mesma tela dá para escolher outra arte ou um arquivo seu.

## Resolução de saída

Configurações > Imagem reconhece o monitor, a resolução e a proporção dele, e lista só o que ele aceita. "Automática" usa a
resolução do próprio monitor.

- **No KDE e no X11:** troca na hora e pergunta se quer manter. Sem resposta em 15 segundos, volta à anterior, mesmo que o
  launcher feche nesse meio tempo.
- **Na sessão "CronOS (Modo de Jogo)":** a escolha fica em `~/.config/cronos/resolucao` e vale quando a sessão abrir de novo.
- **Em outros ambientes** (GNOME, ou o modo de jogo de outra distro) mostra o monitor, mas a troca é nas configurações do sistema.

## Tela cheia e programas por cima

No KDE, o launcher ocupa a tela toda e fica acima da barra de tarefas até ser fechado. Os programas que você abre ficam à
frente dele até serem minimizados ou fechados, e X no cartão de um programa aberto mostra **Minimizar** ou **Aumentar**. Jogos
em tela cheia ficam acima de tudo. "Início", no Painel Rápido, minimiza os programas para mostrar o launcher; eles continuam
abertos. Ao fechar o launcher, as janelas voltam às regras normais do KDE.

## Apps

A aba mostra todos os programas instalados no sistema, com busca. AppImages e scripts entram por
"Adicionar App". Vários aplicativos podem ficar abertos ao mesmo tempo, e o launcher continua aberto atrás
deles. Só os jogos tomam a tela, um por vez.

Em aplicativos, o controle funciona como mouse: analógico esquerdo move, direito rola, A clica, X é o
botão direito. Se o aplicativo já entende controle, desligue isso nas opções dele (X ou F2, na aba Apps).

## Proteção de temperatura

Configurações > Sistema. Um serviço pequeno (`dados/servico/temperatura.py`, cerca de 15 MB de RAM) lê os sensores da CPU e da GPU a cada
2 segundos, mesmo com o launcher fechado. Com o limite em 85 graus:

1. **10 segundos** no limite: aparece um aviso.
2. **2 minutos** com média no limite: o clock da GPU e da CPU é reduzido, e começa a contagem para desligar.
3. **Mais 2 minutos** sem esfriar: o PC é desligado. Ao ligar, o launcher conta o que aconteceu.

Se esfriar em qualquer etapa, a contagem para. O clock volta depois de um minuto 3 graus abaixo do limite. O limite vai de 80 a 95, e a proteção
pode ser desligada. As proteções da própria placa continuam em qualquer caso.

## No CronOS instalado: atualizar, voltar e proteções da CPU

Só aparecem no sistema CronOS.

- **Sistema:** guarda o sistema atual (cópia do btrfs, que ocupa só o que mudar) e o kernel, e então atualiza. O kernel e o Mesa da BC-250 só vão para
  as versões de `dados/servico/versoes-bc250.txt`, com a soma conferida antes. O que quebraria esse Mesa fica para depois.
- **Launcher:** um AppImage em Downloads é testado e copiado para `~/.local/share/cronos/launcher`. Se ele não abrir, a sessão volta ao anterior.
- **Voltar à versão anterior:** troca o sistema, não os seus arquivos. Vale ao reiniciar.
- **Proteções da CPU** (`mitigations`): ligadas de fábrica. Desligar pede a senha de administrador.
- **Instalar o CronOS** aparece quando o sistema foi aberto pela ISO.

## Controles

| Ação | Xbox | PlayStation | Teclado |
|---|---|---|---|
| Navegar | Direcional ou analógico esquerdo | igual | Setas |
| Confirmar | A | ✕ | Enter |
| Voltar | B | ○ | Esc |
| Opções | X | □ | F2 |
| Buscar | Y | △ | F3 |
| Trocar aba | LB / RB | L1 / R1 | Page Up / Page Down |
| Menu e downloads | Menu | Options | F10 |
| **Desligar, reiniciar, desktop e desligar controle** | Segurar o botão Xbox no launcher | Segurar o botão PS no launcher | F10 |
| **Painel Rápido, com jogo ou aplicativo aberto** | Segurar o botão Xbox | Segurar o botão PS | Ctrl+Alt+Home |

Com a Steam fechada, um toque no botão central já abre o painel. Com ela aberta é preciso segurar,
porque o toque rápido é da Steam. O painel também traz as opções de energia. "Desligar controle" só aparece no Bluetooth. Controle sem botão central: segure Select e Start juntos.

## Argumentos dos jogos

O campo Argumentos aceita o mesmo formato da Steam:

    -windowed
    RADV_DEBUG=nocompute mangohud %command% -dx11

## Onde ficam as coisas

- Biblioteca: `~/.local/share/cronos/biblioteca.json`
- Jogos da Epic e da GOG: `~/Jogos`, ou outro disco, à sua escolha
- "Windows" de cada jogo, com os saves: `~/.local/share/cronos/prefixos/`.
  Remover ou desinstalar um jogo não apaga esta pasta.
- Ajustes de desempenho salvos: `/etc/cronos/desempenho.json`. O que se sabe da placa: `/var/lib/cronos/`
- Registros de erro: `~/.local/state/cronos/registros/`
- A biblioteca da Steam é só lida. O único arquivo dela que muda é o das opções de inicialização.
- Ajustes para os jogos da Steam: `~/.local/share/cronos/steam/`

## Sessão de login

`cmake --install` instala também `cronos-sessao` e a opção "CronOS (Modo de Jogo)" na tela de login.
Se o launcher cair, ele volta sozinho e continua acompanhando o jogo aberto.
Opções extras do Gamescope vão na variável `CRONOS_GAMESCOPE`, ex.: `--adaptive-sync`.
Em máquina virtual, ou se o Gamescope não abrir, a sessão usa o KWin sozinho. `CRONOS_COMPOSITOR=gamescope` ou `kwin` força um deles.
No sistema CronOS, "Fechar o launcher" vira "Ir para o modo desktop".

## Atualizações

- **Dos jogos:** ao abrir e a cada 3 horas, nunca durante um jogo. Quem tem versão nova ganha um selo na capa e o botão Atualizar.
  Epic e GOG são atualizadas aqui. Nos jogos da Steam e do RecompLauncher, o botão abre a página do jogo no programa deles.
  A Steam só sabe de uma versão nova depois de ter sido aberta.
- **Do launcher (no CronOS instalado):** uma vez por dia, nas Releases do GitHub do projeto. O arquivo é conferido pela soma que o GitHub publica
  antes de ser usado, e se o novo não abrir, o anterior volta.

## Animação de inicialização

`dados/servico/abertura.py` desenha o logo direto em `/dev/fb0` durante o boot, até o modo de jogo começar. Nada espera por ele, e a imagem
de boot não muda. Os quadros são gerados por `empacotar/animacao.py`. Para desligar: Configurações > Sistema.

## Limites conhecidos

- A busca da Loja mostra até 50 jogos da Steam, 40 da Epic e 48 da GOG por pesquisa. Compras são sempre
  no site da loja. Se a Epic recusar a consulta, aparece um atalho para o site dela.
- Jogos da Epic que dependem do aplicativo da EA ou da Ubisoft aparecem como não disponíveis.
- Jogos com anti-cheat que não aceitam Linux não funcionam, em nenhum launcher.
- A versão Linux de um jogo da GOG não avisa quando há atualização.
- Enquanto o Painel Rápido está aberto, o jogo para de receber o controle. Jogos que leem o controle
  direto por hidraw (alguns com DualSense) podem escapar disso.
- No desktop com Wayland, o mouse e o teclado do controle precisam de acesso a `/dev/uinput`, que o pacote `steam-devices`
  libera. Configurações > Controles avisa se faltar. Letras que o seu teclado não consegue escrever saem sem acento.
- No Wayland fora do KDE, o launcher não sabe qual programa está na frente: vale o último que ele abriu.
- Fora do KDE, a barra de tarefas pode aparecer por um instante quando um programa abre: as regras acima dependem do KWin.
- Se uma versão nova do launcher trouxer um serviço de ajustes novo, a senha é pedida mais uma vez.
- A janela de sites não baixa arquivos.
- Redes Wi-Fi com usuário e senha (empresa, universidade) precisam ser configuradas no modo desktop.
- Aparelhos Bluetooth que pedem um código para parear ainda não são aceitos.

## Compilar

Arch / CachyOS:

    sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-svg qt6-imageformats \
      sdl2-compat libxcb xcb-util xcb-util-keysyms libvterm libarchive

Ubuntu 24.04 ou mais novo:

    sudo apt install build-essential cmake pkg-config qt6-base-dev qt6-declarative-dev libqt6svg6-dev \
      libsdl2-dev libxcb-util-dev libxcb-keysyms1-dev libxcb-xtest0-dev libvterm-dev libarchive-dev libgl1-mesa-dev libegl-dev libgles-dev \
      qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml-workerscript \
      qml6-module-qtqml-models qt6-image-formats-plugins

Depois: `./compilar.sh --janela`. Ele baixa o Legendary e o gogdl nas versões testadas e confere a
integridade dos dois. Para gerar o AppImage: `./empacotar/appimage.sh`.

Testes: `cmake -S . -B build -DTESTES=ON && cmake --build build --parallel "$(nproc)" && ./build/testes-cronos`

## Onde mexer no código

- `src/executor.cpp`: abre, acompanha e fecha jogos
- `src/aplicativos.cpp`: programas instalados e aplicativos abertos
- `src/loja.cpp`, `src/epic.cpp`, `src/gog.cpp`: contas, listas, instalação e saves
- `src/entrada.cpp`, `src/entrar.cpp` e `dados/entrar.qml`: janela de login
- `src/instalar.cpp`: comando de instalação mostrado em cada distro
- `src/downloads.cpp`: fila de downloads
- `src/vitrine.cpp`: busca da Loja
- `src/contasteam.cpp` e `src/steam.cpp`: biblioteca da Steam
- `src/opcoessteam.cpp` e `dados/steam/jogo`: ajustes do launcher nos jogos da Steam
- `src/steamleve.cpp`: memória da Steam na swap
- `src/visualc.cpp`: Visual C++
- `src/efeitos.cpp`: sons da interface
- `src/cursor.cpp`: esconde o cursor quando o controle é usado
- `src/site.cpp` e `dados/site.qml`: janela de sites
- `src/despedida.cpp`: quando fechar a Steam
- `qml/TecladoFlutuante.qml` e `src/ponteiro.cpp`: teclado e mouse por cima de outros programas
- `src/janelas.cpp` e `qml/BotaoFechar.qml`: janelas no Gamescope, o X de fechar e a escrita do teclado na tela
- `src/kwin.cpp` e `src/teclas.cpp`: janelas do KDE no Wayland e teclas para escrever nelas
- `src/lojarecomp.cpp`: catálogo do RecompLauncher na Loja
- `src/telas.cpp` e `dados/cronos-sessao`: resolução de saída
- `src/volta.cpp`: desfaz nos jogos o que as versões até a 0.11 mudaram (V-Sync e configurações recomendadas)
- `src/ampliador.cpp`: FSR 4.1 pelo OptiScaler
- `src/consumo.cpp`: quem usa o processador
- `dados/gpu/tensao.py` e `src/overclock.cpp`: tensão da GPU e o teste dela
- `src/anticheat.cpp`: EasyAntiCheat pelo Proton
- `dados/cu/cu.py`, `src/unidades.cpp` e `src/cargagpu.cpp`: CUs da GPU e o teste delas
- `dados/servico/ajudante.py`, `dados/servico/instalar.sh` e `src/ajudante.cpp`: serviço que aplica os ajustes. `testes/servico.py` o testa
  com um PC de mentira (precisa de administrador, mas não muda o sistema)
- `dados/servico/temperatura.py` e `src/temperatura.cpp`: proteção de temperatura
- `dados/servico/sistema.py`, `src/atualizador.cpp` e `qml/PainelInstalar.qml`: instalar, atualizar e voltar
- `dados/swap/swap.sh` e `src/memoria.cpp`: swap
- `src/recomp.cpp`: jogos do RecompLauncher
- `src/overclock.cpp`, `src/hardware.cpp` e `src/nvidia.cpp`: BC-250 e sensores
- `dados/cpu/cpu.py`, `src/processador.cpp` e `src/carga.cpp`: teste de clock da CPU
- `src/armazenamento.cpp`: discos, mudança de jogos e limpeza
- `src/conexoes.cpp` e `src/som.cpp`: internet, Bluetooth, energia e som
- `src/terminal.cpp`: terminal
- `qml/PaginaAjustes.qml`: Configurações
- `src/capas.cpp`: busca de capas
- `src/janelas.cpp` e `qml/Main.qml`: quem fica na frente (launcher, jogo, aplicativo ou painel)
- `qml/Tema.qml`: temas, cores e tamanhos. `NOME_SISTEMA`, no `CMakeLists.txt`: nome do sistema

Licença: GPL-3.0 (ver `LICENSE`). Legendary e gogdl também são GPL-3.0.
Sons do tema padrão (`dados/sons/mover.wav` e `selecionar.wav`): "ui tuping" (soundreality) e "interface click" (universfield), do Pixabay,
sob a Pixabay Content License, e não a GPL: servem como parte do programa, e não para serem distribuídos sozinhos. Os outros sons são daqui.
Logos das lojas: Simple Icons (CC0); as marcas são dos seus donos.
