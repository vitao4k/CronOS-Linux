import QtQuick

// Uma linha das Configurações. O tipo decide o que aparece à direita:
// titulo | texto | liga | lista | barra | acao
Item {
    id: raiz
    property var dado: ({})
    property bool focado: false
    readonly property string tipo: dado.tipo || "texto"
    signal acionado()
    signal mexido(int passo)
    signal arrastado(real parte)
    height: tipo === "titulo" ? 64 : dado.desc ? Math.max(92, textos.implicitHeight + 34) : 76

    Text {
        visible: raiz.tipo === "titulo"
        x: 6; anchors { bottom: parent.bottom; bottomMargin: 12 }
        text: raiz.dado.nome || ""; color: Tema.destaque
        font { family: Tema.fonte; pixelSize: 21; weight: Font.DemiBold }
    }
    Rectangle {
        id: caixa
        visible: raiz.tipo !== "titulo"
        anchors { fill: parent; topMargin: 4; bottomMargin: 4 }
        radius: Tema.curva(18)
        color: raiz.focado ? Tema.selecionado : Tema.superficie
        border { width: 2; color: Tema.borda }
        opacity: raiz.dado.inativo ? 0.5 : 1
        Contorno { raio: caixa.radius; ativo: raiz.focado }
        MouseArea { anchors.fill: parent; cursorShape: raiz.tipo === "texto" ? Qt.ArrowCursor : Qt.PointingHandCursor; onClicked: raiz.acionado() }
        Glifo {
            id: icone
            visible: !!raiz.dado.glifo
            x: 24; anchors.verticalCenter: parent.verticalCenter
            nome: raiz.dado.glifo || ""; tamanho: 30; cor: raiz.dado.perigo ? Tema.perigo : raiz.dado.corGlifo || Tema.glifo
        }
        Column {
            id: textos
            anchors { left: parent.left; leftMargin: raiz.dado.glifo ? 74 : 26; right: lado.left; rightMargin: 24; verticalCenter: parent.verticalCenter }
            spacing: 4
            Text {
                width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText
                text: raiz.dado.nome || ""; color: raiz.dado.perigo ? Tema.perigo : Tema.texto
                font { family: Tema.fonte; pixelSize: 24; weight: Font.DemiBold }
            }
            Text {
                visible: !!raiz.dado.desc; width: parent.width; wrapMode: Text.WordWrap; textFormat: Text.PlainText
                text: raiz.dado.desc || ""; color: raiz.dado.alerta ? Tema.aviso : Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 19 }
            }
        }
        Item {
            id: lado
            anchors { right: parent.right; rightMargin: 26; verticalCenter: parent.verticalCenter }
            height: parent.height
            width: raiz.tipo === "liga" ? 78 : raiz.tipo === "lista" ? Math.max(200, escolha.implicitWidth + 90) : raiz.tipo === "barra" ? 480 : Math.min(Math.ceil(medida.advanceWidth) + 2, caixa.width * 0.6)
            TextMetrics { id: medida; font: valor.font; text: valor.text }
            Text {
                id: valor
                visible: raiz.tipo === "texto" || raiz.tipo === "acao"
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: parent.width; elide: Text.ElideRight; horizontalAlignment: Text.AlignRight; textFormat: Text.PlainText
                text: raiz.dado.valor === undefined ? "" : "" + raiz.dado.valor; color: raiz.dado.bom ? Tema.verde : raiz.dado.alerta ? Tema.aviso : Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 21; weight: Font.Medium }
            }
            Rectangle {
                visible: raiz.tipo === "liga"
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: 74; height: 40; radius: Tema.curva(20)
                color: raiz.dado.valor ? Tema.destaque : Tema.trilho
                Behavior on color { ColorAnimation { duration: Tema.rapido } }
                Rectangle {
                    x: raiz.dado.valor ? 38 : 4; y: 4; width: 32; height: 32; radius: Tema.curva(16); color: "#ffffff"
                    Behavior on x { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }
                }
            }
            Row {
                visible: raiz.tipo === "lista"
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 16
                Glifo {
                    nome: "esquerda"; tamanho: 26; cor: Tema.textoFraco; opacity: raiz.dado.valor > 0 ? 1 : 0.25; anchors.verticalCenter: parent.verticalCenter
                    MouseArea { anchors { fill: parent; margins: -14 } onClicked: raiz.mexido(-1) }
                }
                Text {
                    id: escolha
                    text: raiz.tipo === "lista" ? raiz.dado.opcoes[raiz.dado.valor] || "" : ""; color: Tema.texto; textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    font { family: Tema.fonte; pixelSize: 22; weight: Font.DemiBold }
                }
                Glifo {
                    nome: "direita"; tamanho: 26; cor: Tema.textoFraco; opacity: raiz.tipo === "lista" && raiz.dado.valor < raiz.dado.opcoes.length - 1 ? 1 : 0.25; anchors.verticalCenter: parent.verticalCenter
                    MouseArea { anchors { fill: parent; margins: -14 } onClicked: raiz.mexido(1) }
                }
            }
            Item {
                visible: raiz.tipo === "barra"
                anchors.fill: parent
                readonly property real parte: raiz.tipo === "barra" ? (raiz.dado.valor - raiz.dado.min) / Math.max(1, raiz.dado.max - raiz.dado.min) : 0
                Rectangle {
                    id: trilho
                    anchors { left: parent.left; right: numero.left; rightMargin: 22; verticalCenter: parent.verticalCenter }
                    height: 10; radius: 5; color: Tema.trilho
                    Rectangle { width: parent.width * parent.parent.parte; height: parent.height; radius: 5; color: Tema.destaque }
                    Rectangle { x: parent.width * parent.parent.parte - 13; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26; radius: 13; color: "#ffffff" }
                    MouseArea {
                        anchors { fill: parent; margins: -16 }
                        onPressed: (m) => raiz.arrastado(Math.max(0, Math.min(1, (m.x - 16) / trilho.width)))
                        onPositionChanged: (m) => raiz.arrastado(Math.max(0, Math.min(1, (m.x - 16) / trilho.width)))
                    }
                }
                Text {
                    id: numero
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    width: 118; horizontalAlignment: Text.AlignRight
                    text: raiz.tipo === "barra" ? raiz.dado.valor + (raiz.dado.sufixo || "") : ""; color: Tema.texto
                    font { family: Tema.fonte; pixelSize: 22; weight: Font.DemiBold }
                }
            }
        }
    }
}
