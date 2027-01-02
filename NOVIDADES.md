## 1.6.1

- Aviso antes de abrir um jogo que o anti-cheat vai recusar, no lugar da janela de erro.
- Fortnite e outros com o EasyAntiCheat novo aparecem como "Exige Secure Boot e TPM", com o que falta no PC.
- A contagem de unidades feita pelo driver saiu da tela de Desempenho.

## 1.6.0

- Tensão da GPU por safe point, lida do config.toml: só a máxima, com as outras automáticas, ou ponto a ponto. O undervolt saiu.
- O teste de tensão procura artefatos em cada frequência, sobe a tensão se precisar, mostra a lida e recomenda a melhor.
- Medidor: o uso da GPU não pula mais entre 0 e 100%, e a frequência da CPU é a dos núcleos em uso. Novo dado: a thread mais ocupada.
- Suporte ao EasyAntiCheat do Proton, com a lista de quais jogos aceitam Linux.
- Dá para escolher o Proton padrão e remover os outros, também os da Steam.

## 1.5.1

- X para fechar programas no modo jogo: aparece ao mexer o mouse. Alt+F4 também fecha.
- Corrigido: o teclado na tela errava maiúsculas e símbolos, como o @, em alguns programas.
- Teste da CPU com carga de verdade, a mesma do BC-250 Control Center, e uma carga máxima opcional. Refaça o teste se o seu clock passou em uma versão anterior.
- Unidades da GPU: o teste mede a velocidade com 24 e com as outras, e mostra o ganho.
- No CronOS, as unidades passam a ligar pelo kernel. Depois de reiniciar, o LACT também mostra todas.

## 1.5.0

- Medidor de desempenho próprio, nas cores do tema: FPS, uso e frequência de GPU e CPU, memória, swap e consumo. Você escolhe o que aparece e onde.
- Corrigido: depois de fechar o Painel Rápido, o jogo deixava de receber o controle.
- Com o jogo na tela, o launcher vai para a memória compactada.
- Teste da CPU com todos os núcleos no clock máximo e duração de 1, 5, 15 ou 30 minutos. Se um núcleo não acompanhar, ele é apontado.
- Desinstalar jogos adicionados pelo executável, com a pasta achada sozinha e confirmada antes de apagar.
- CronOS 1.1: papel de parede novo no modo desktop. Chega junto com esta versão em quem já tem o CronOS instalado.

## 1.4.2

- Aviso e botão quando um jogo tem versão nova: Epic, GOG, Steam e RecompLauncher.
- O launcher busca as próprias versões novas aqui no GitHub e se atualiza com um botão.
- Animação de inicialização do CronOS.
- A dica dos botões do controle fica na tela enquanto o programa estiver aberto.
- No RecompLauncher e em outros programas, o controle age só como mouse, sem fazer duas coisas ao mesmo tempo.
- As unidades da GPU da BC-250 são desbloqueadas e testadas sem o BC-250 Control Center.
