import QtQuick
import "Teclas.js" as T

// Menu lateral genérico; também serve para confirmações.
FocusScope {
    id: raiz
    property string titulo
    property string texto
    property var opcoes: []       // [{ nome, glifo, perigo, acao }]
    property int indice: 0
    property bool aberto: false
    property string desinstalando     // o texto muda quando o tamanho da pasta termina de ser medido
    readonly property var dicas: [{ b: "a", t: qsTr("Selecionar") }, { b: "b", t: qsTr("Voltar") }]
    signal fechar()
    anchors.fill: parent
    opacity: aberto ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    function preparar(t, d, o, inicial) { desinstalando = ""; titulo = t; texto = d || ""; opcoes = o; indice = inicial || 0 }
    function escolher(n) { const o = opcoes[n]; fechar(); if (o && o.acao) o.acao() }

    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Up) indice = T.limitar(indice - 1, 0, opcoes.length - 1)
        else if (e.key === Qt.Key_Down) indice = T.limitar(indice + 1, 0, opcoes.length - 1)
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) escolher(indice) }
        else if (T.volta(e.key) || T.menu(e.key)) fechar()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.veu }
    MouseArea { anchors.fill: parent; onClicked: raiz.fechar() }
    Rectangle {
        anchors.centerIn: parent
        width: 720
        height: corpo.implicitHeight + 72
        radius: Tema.curva(28)
        color: Tema.painel
        border { width: 2; color: Tema.borda }
        MouseArea { anchors.fill: parent }
        Column {
            id: corpo
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 36 }
            spacing: 12
            Text {
                width: parent.width; text: raiz.titulo; color: Tema.texto; wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font { family: Tema.fonte; pixelSize: 32; weight: Font.Bold }
            }
            Text {
                visible: raiz.texto; width: parent.width; text: raiz.texto; color: Tema.textoMedio; wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                lineHeight: 1.2; bottomPadding: 6
                font { family: Tema.fonte; pixelSize: 22 }
            }
            Item { width: 1; height: 6 }
            ListView {
                id: lista
                width: parent.width
                height: Math.min(contentHeight, 580)
                model: raiz.opcoes
                spacing: 12
                currentIndex: raiz.indice
                highlightMoveDuration: 120
                highlightMoveVelocity: -1
                clip: contentHeight > height
                interactive: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    id: linha
                    required property int index
                    required property var modelData
                    readonly property color cor: modelData.perigo ? Tema.perigo : Tema.texto
                    width: lista.width - (lista.clip ? 16 : 0); x: lista.clip ? 8 : 0
                    height: 70; radius: Tema.curva(18)
                    color: index === raiz.indice ? Tema.tecla2 : Tema.linha
                    Contorno { raio: Tema.curva(18); ativo: linha.index === raiz.indice }
                    Glifo { x: 24; anchors.verticalCenter: parent.verticalCenter; nome: linha.modelData.glifo; cor: linha.cor; tamanho: 28 }
                    Text {
                        x: 72; width: parent.width - 92; elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter
                        text: linha.modelData.nome; textFormat: Text.PlainText; color: linha.cor
                        font { family: Tema.fonte; pixelSize: 23; weight: Font.Medium }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.escolher(linha.index) }
                }
            }
        }
    }
}
