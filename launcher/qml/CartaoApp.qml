import QtQuick
import CronOS.Nucleo

Item {
    id: raiz
    property var dado: ({})
    property bool focado: false
    readonly property bool adicionar: dado.acao === "adicionar"
    readonly property bool aberto: { Aplicativos.abertos; return !adicionar && Aplicativos.aberto(dado.id || "") }
    signal acionado()
    scale: focado ? 1.025 : 1
    z: focado ? 2 : 1
    Behavior on scale { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }

    Contorno { ativo: raiz.focado; raio: Tema.raio }
    Rectangle {
        anchors.fill: parent
        radius: Tema.raio
        color: raiz.adicionar ? Tema.superficie : Tema.superficieForte
        border { width: 2; color: raiz.adicionar ? Tema.borda2 : Tema.borda }
    }
    Column {
        anchors.centerIn: parent
        width: parent.width - 40
        spacing: 14
        opacity: raiz.dado.sumiu ? 0.6 : 1
        Item {
            width: 96; height: 96
            anchors.horizontalCenter: parent.horizontalCenter
            Image {
                anchors.fill: parent
                visible: !!raiz.dado.icone
                sourceSize: Tema.nitido(96, 96)
                fillMode: Image.PreserveAspectFit
                source: raiz.dado.icone ? "image://icone/" + encodeURIComponent(raiz.dado.icone) : ""
                asynchronous: false
            }
            Glifo { visible: !raiz.dado.icone; anchors.centerIn: parent; tamanho: 80; cor: Tema.glifo; nome: raiz.dado.glifo || "" }
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
            text: raiz.dado.nome || ""; color: Tema.texto; textFormat: Text.PlainText
            font { family: Tema.fonte; pixelSize: 25; weight: Font.DemiBold }
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
            textFormat: Text.PlainText
            text: raiz.dado.sumiu ? qsTr("Arquivo ausente") : raiz.aberto ? qsTr("Aberto agora") : raiz.dado.descricao || ""
            color: raiz.dado.sumiu ? Tema.perigo : raiz.aberto ? Tema.verde : Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 20 }
        }
    }
    Glifo { visible: !!raiz.dado.fixo; nome: "fixar"; tamanho: 26; cor: Tema.destaque; anchors { right: parent.right; top: parent.top; margins: 18 } }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
