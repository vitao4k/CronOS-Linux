import QtQuick
import CronOS.Nucleo

// Borda de foco com brilho suave em volta.
Item {
    id: raiz
    property int raio: Tema.raio
    property bool ativo: false
    // A borda apareceu aqui: a pessoa se moveu.
    onAtivoChanged: if (ativo) Efeitos.focou()
    Component.onCompleted: if (ativo) Efeitos.focou()
    anchors.fill: parent
    opacity: ativo ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    Repeater {
        model: Tema.brilho > 0 ? 6 : 0
        Rectangle {
            required property int index
            anchors.fill: parent
            anchors.margins: -(4 + index * 3)
            radius: raiz.raio + 4 + index * 3
            color: "transparent"
            border.width: 3
            border.color: Tema.destaque
            opacity: Math.min(1, 0.30 * Tema.brilho) * Math.pow(0.62, index)
        }
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -4
        radius: raiz.raio + 4
        color: "transparent"
        border.width: 4
        border.color: Tema.destaque
    }
}
