import QtQuick

// Indicador de espera. Anda em passos, como um relógio: girar liso obrigaria a tela inteira a ser
// redesenhada até 144 vezes por segundo, justo quando o jogo precisa da placa de vídeo.
Glifo {
    id: raiz
    property bool ativo: true
    nome: "girando"
    cor: Tema.destaque
    Timer { interval: 100; repeat: true; running: raiz.ativo && raiz.visible; onTriggered: raiz.rotation = (raiz.rotation + 30) % 360 }
}
