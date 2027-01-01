import QtQuick
import CronOS.Nucleo

Item {
    id: raiz
    property var dado: ({})
    property bool focado: false
    readonly property bool jogo: dado.acao === "item"
    signal acionado()
    width: 220; height: 220
    scale: focado ? 1.13 : 1
    transformOrigin: Item.Center
    z: focado ? 2 : 1
    Behavior on scale { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }

    Contorno { ativo: raiz.focado; raio: Tema.raio }
    Rectangle {
        anchors.fill: parent
        radius: Tema.raio
        color: Tema.superficieForte
        border.width: 2
        border.color: Tema.borda
    }
    Image {
        anchors.fill: parent
        visible: raiz.jogo
        sourceSize: Tema.nitido(width * 1.13, height * 1.13)
        source: raiz.jogo ? "image://arte/capa/" + raiz.dado.arte + "/" + Math.round(1000 * Tema.raio / width) : ""
    }
    // Sombras para o texto ficar legível sobre qualquer capa
    Rectangle {
        anchors.fill: parent
        visible: raiz.jogo
        radius: Tema.raio
        gradient: Gradient {
            GradientStop { position: 0; color: raiz.dado.temCapa ? "#00050a12" : "#b8050a12" }
            GradientStop { position: 0.55; color: "#14050a12" }
            GradientStop { position: 1; color: "#a0050a12" }
        }
    }
    Text {
        visible: raiz.jogo && !raiz.dado.temCapa   // a capa de verdade já traz o título
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
        height: 84
        text: raiz.jogo ? raiz.dado.nome.toLocaleUpperCase() : ""
        color: Tema.sobreArte
        wrapMode: Text.WordWrap
        elide: Text.ElideRight
        maximumLineCount: 3
        lineHeight: 0.95
        fontSizeMode: Text.Fit
        minimumPixelSize: 17
        font { family: Tema.fonte; pixelSize: 26; weight: Font.Black }
    }
    Rectangle {
        visible: raiz.jogo
        anchors { left: parent.left; bottom: parent.bottom; margins: 14 }
        width: et.implicitWidth + 24; height: 32; radius: Tema.curva(16)
        color: et.aberto ? "#e01f7a4c" : "#d90d1720"
        border { width: 1; color: "#40ffffff" }
        Text {
            id: et
            readonly property bool aberto: raiz.jogo && Executor.atualId === raiz.dado.id
            anchors.centerIn: parent
            text: aberto ? qsTr("Aberto") : raiz.jogo ? (raiz.dado.execucao === "proton" ? "Proton" : qsTr("Nativo")) : ""
            color: Tema.sobreArte
            font { family: Tema.fonte; pixelSize: 17; weight: Font.Medium }
        }
    }
    SeloNovo { visible: raiz.jogo && !!raiz.dado.atualizar; anchors { right: parent.right; top: parent.top; margins: 10 } }
    Column {
        visible: !raiz.jogo
        anchors.centerIn: parent
        spacing: 14
        width: parent.width - 28
        Glifo { nome: raiz.jogo ? "" : raiz.dado.glifo; tamanho: 72; cor: Tema.glifo; anchors.horizontalCenter: parent.horizontalCenter }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: raiz.jogo ? "" : raiz.dado.nome
            color: Tema.texto
            font { family: Tema.fonte; pixelSize: 21; weight: Font.DemiBold }
        }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
