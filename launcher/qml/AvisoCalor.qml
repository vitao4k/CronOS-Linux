import QtQuick
import QtQuick.Window
import CronOS.Nucleo

// Caixa da proteção de temperatura, por cima do jogo ou do programa que estiver aberto. Não rouba o controle: só avisa.
Window {
    id: raiz
    property alias aliviou: caixa.aliviou
    title: qsTr("Aviso de temperatura")
    color: "transparent"
    visible: false
    flags: (Janelas.semBorda ? Qt.Window : Qt.Tool) | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
    width: Janelas.gamescope ? Screen.width : Math.round(caixa.width * Tema.escala)
    height: Janelas.gamescope ? Screen.height : Math.round(caixa.height * Tema.escala)
    x: Janelas.gamescope ? 0 : Screen.virtualX + Math.round((Screen.width - width) / 2)
    y: Janelas.gamescope ? 0 : Screen.virtualY + Math.round(48 * Tema.escala)
    Item {
        width: raiz.width / Tema.escala; height: raiz.height / Tema.escala
        scale: Tema.escala; transformOrigin: Item.TopLeft
        CaixaCalor { id: caixa; anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: Janelas.gamescope ? 48 : 0 } }
    }
}
