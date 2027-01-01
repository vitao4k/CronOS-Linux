import QtQuick

Rectangle {
    id: raiz
    property string texto
    property bool marcado: false
    property bool focado: false
    signal acionado()
    implicitWidth: t.implicitWidth + 40
    height: 46
    radius: Tema.curva(23)
    color: marcado ? (Tema.claro ? Tema.tecla2 : Qt.darker(Tema.destaque, 2.1)) : Tema.superficie
    border.width: 2
    border.color: marcado ? Tema.destaque : Tema.borda
    Contorno { raio: raiz.radius; ativo: raiz.focado }
    Text {
        id: t
        anchors.centerIn: parent
        text: raiz.texto
        color: raiz.marcado ? Tema.texto : Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 20; weight: Font.Medium }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
