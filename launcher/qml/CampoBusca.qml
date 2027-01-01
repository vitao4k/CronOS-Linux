import QtQuick

// Campo de busca usado na Biblioteca, em Apps e na Loja.
Rectangle {
    id: raiz
    property string texto
    property string dica
    signal acionado()
    width: 480; height: 60; radius: Tema.curva(30)
    color: Tema.superficieForte
    border { width: 2; color: texto ? Tema.destaque : Tema.borda }
    Glifo { x: 22; anchors.verticalCenter: parent.verticalCenter; nome: "busca"; tamanho: 26; cor: Tema.textoFraco }
    Text {
        x: 62; width: parent.width - 62 - 90
        anchors.verticalCenter: parent.verticalCenter
        text: raiz.texto || raiz.dica
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: raiz.texto ? Tema.texto : Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 22 }
    }
    Tecla { botao: "y"; anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter } }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
