import QtQuick

Rectangle {
    id: raiz
    property string texto
    property string glifo
    property bool focado: false
    property bool principal: false
    property bool perigo: false
    signal acionado()
    readonly property color corTexto: principal ? Tema.botaoTexto : perigo ? Tema.perigo : Tema.texto
    implicitWidth: linha.implicitWidth + 48
    height: 58
    radius: Tema.curva(height / 2)
    color: principal ? Tema.botao : Tema.superficieForte
    border.width: principal ? 0 : 2
    border.color: Tema.borda
    scale: focado ? 1.04 : 1
    Behavior on scale { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }
    Contorno { raio: raiz.radius; ativo: raiz.focado }
    Row {
        id: linha
        anchors.centerIn: parent
        spacing: 12
        Glifo { visible: raiz.glifo; nome: raiz.glifo; cor: raiz.corTexto; tamanho: 24; anchors.verticalCenter: parent.verticalCenter }
        Text {
            text: raiz.texto
            color: raiz.corTexto
            anchors.verticalCenter: parent.verticalCenter
            font { family: Tema.fonte; pixelSize: 22; weight: Font.DemiBold }
        }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
