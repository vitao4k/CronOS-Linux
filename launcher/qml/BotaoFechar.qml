import QtQuick
import QtQuick.Window
import CronOS.Nucleo

// O X de fechar, no canto do programa que está na frente, para quem usa mouse e teclado. O Gamescope não desenha a moldura das janelas.
// Os cliques são vistos pelo launcher (Janelas.sobreX e cliqueNoX): esta janela só mostra o botão.
Window {
    id: raiz
    readonly property rect lugar: Janelas.lugarX
    title: qsTr("Fechar o programa")
    color: "transparent"
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
    onLugarChanged: ajustar()
    Component.onCompleted: ajustar()
    function ajustar() { if (lugar.width > 0) Janelas.tamanhoFixo(raiz, Qt.size(lugar.x + lugar.width + 2, lugar.y + lugar.height + 2)) }
    Rectangle {
        id: botao
        x: raiz.lugar.x; y: raiz.lugar.y; width: raiz.lugar.width; height: width
        visible: width > 0
        radius: Math.min(width / 2, Tema.curva(14) * Tema.escala)
        color: Janelas.sobreX ? "#d64545" : Tema.opaco
        border { width: 2; color: Janelas.sobreX ? "#ffffff" : Tema.borda2 }
        Repeater {
            model: [45, -45]
            Rectangle {
                required property int modelData
                anchors.centerIn: parent
                width: botao.width * 0.46; height: Math.max(2, botao.width * 0.07); radius: height / 2; rotation: modelData; antialiasing: true
                color: Janelas.sobreX ? "#ffffff" : Tema.texto
            }
        }
    }
}
