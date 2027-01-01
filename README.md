# CronOS

Um Linux com cara de console, feito para a placa **AMD BC-250**: liga direto em um launcher próprio, usado só com o controle, com o KDE
Plasma a um botão de distância. A base é o CachyOS (Arch).

![Início e Biblioteca do CronOS Launcher, com jogos inventados](docs/telas.jpg)

## Baixar

**[Última versão do CronOS Launcher](../../releases/latest)**: o arquivo `CronOS-Launcher-x86_64.AppImage`.

- **No CronOS instalado:** não precisa baixar nada. O launcher avisa quando há uma versão nova e se atualiza sozinho, com um botão.
- **Em outra distro:** dê permissão de executar ao arquivo e abra. O que instalar antes está em [launcher/README.md](launcher/README.md).

## O que tem

- Biblioteca única: Steam, Epic Games, GOG, RecompLauncher e executáveis, com aviso e botão de atualização.
- Jogos de Windows pelo Proton, sem configurar nada.
- Tudo pelo controle, que também vira mouse e teclado em qualquer programa.
- Para a BC-250: clock e tensão da GPU e da CPU, desbloqueio e teste das unidades da GPU, proteção de temperatura.
- Durante o jogo, o sistema pausa o que não é necessário. Segurança, rede, som e controles não são tocados.
- Atualização do sistema com volta à versão anterior.

## Pastas

| Pasta | O que é |
|---|---|
| [`launcher/`](launcher/) | o CronOS Launcher, em C++ e Qt 6/QML |
| [`iso/`](iso/) | o que monta a ISO e o instalador do sistema |

Para montar a ISO: `./juntar.sh`, e depois o que está em [iso/LEIA-ME.md](iso/LEIA-ME.md).

## Cuidado

Overclock, undervolt e desbloqueio de unidades podem travar o PC e, em casos extremos, danificar a placa. Há testes e limites, mas o risco é de
quem usa. Instalar o CronOS apaga o disco escolhido.

O CronOS não é ligado à Valve, Epic Games, GOG, AMD ou a qualquer outra marca citada.

## Licença

GPL-3.0 (ver [LICENSE](LICENSE)). O que vem de outras pessoas e as licenças delas: fim de [launcher/README.md](launcher/README.md).
