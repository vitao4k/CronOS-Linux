import QtQuick
import QtQuick.Window
import CronOS.Nucleo

// O medidor por cima do jogo. Não recebe cliques nem o controle, e só é redesenhado quando um número muda.
Window {
    id: raiz
    readonly property string lugar: { Ajustes.revisao; return Ajustes.valor("medidorLugar", "esquerda") }
    readonly property real medida: { Ajustes.revisao; return Math.min(Tema.escala * Ajustes.valor("medidorTamanho", 100) / 100, (Screen.width - 2 * borda) / Math.max(1, medidor.width)) }
    readonly property int borda: Math.round(18 * Tema.escala)
    readonly property int larg: Math.ceil(medidor.width * medida)
    readonly property int alt: Math.ceil(medidor.height * medida)
    readonly property bool gs: Janelas.gamescope
    title: qsTr("Medidor de desempenho")
    color: "transparent"
    visible: false
    flags: (Janelas.semBorda ? Qt.Window : Qt.Tool) | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
    // O Gamescope põe a janela sempre no canto de cima, à esquerda: ela vai até onde o medidor precisa chegar, e não mais,
    // para não gastar memória de vídeo à toa.
    // Tamanho fixo: sem isto, o Gamescope a estica até ocupar a tela.
    readonly property size certo: Qt.size(!gs ? larg : lugar === "direita" ? Screen.width : lugar === "barra" ? Math.round((Screen.width + larg) / 2) : larg + borda,
                                          !gs ? alt : lugar === "embaixo" ? Screen.height : alt + borda)
    onCertoChanged: Janelas.tamanhoFixo(raiz, certo)
    Component.onCompleted: Janelas.tamanhoFixo(raiz, certo)
    x: gs ? 0 : Screen.virtualX + (lugar === "direita" ? Screen.width - larg - borda : lugar === "barra" ? Math.round((Screen.width - larg) / 2) : borda)
    y: gs ? 0 : Screen.virtualY + (lugar === "embaixo" ? Screen.height - alt - borda : borda)
    Medidor {
        id: medidor
        scale: raiz.medida; transformOrigin: Item.TopLeft
        x: !raiz.gs ? 0 : raiz.lugar === "direita" || raiz.lugar === "barra" ? raiz.certo.width - raiz.larg - (raiz.lugar === "direita" ? raiz.borda : 0) : raiz.borda
        y: !raiz.gs ? 0 : raiz.lugar === "embaixo" ? raiz.certo.height - raiz.alt - raiz.borda : raiz.borda
    }
}
