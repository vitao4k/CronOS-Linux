import QtQuick

Rectangle {
    id: raiz
    property bool erro: false
    function mostrar(t, comErro) {
        txt.text = t
        erro = !!comErro
        opacity = 1
        tempo.interval = Math.min(9000, 2600 + t.length * 45)
        tempo.restart()
    }
    width: Math.min(1200, txt.implicitWidth + 118)
    height: Math.max(70, txt.height + 36)
    radius: Tema.curva(20)
    color: Tema.opaco
    border { width: 2; color: erro ? Tema.perigo : Tema.destaque }
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 180 } }
    Timer { id: tempo; onTriggered: raiz.opacity = 0 }
    Glifo { id: g; x: 26; anchors.verticalCenter: parent.verticalCenter; nome: raiz.erro ? "alerta" : "info"; cor: raiz.erro ? Tema.perigo : Tema.destaque; tamanho: 30 }
    Text {
        id: txt
        x: 74
        width: Math.min(implicitWidth, 1200 - 118)
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        textFormat: Text.PlainText
        color: Tema.texto
        font { family: Tema.fonte; pixelSize: 22; weight: Font.Medium }
    }
}
