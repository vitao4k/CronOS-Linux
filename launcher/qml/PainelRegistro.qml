import QtQuick
import "Teclas.js" as T

// Mostra o que o jogo escreveu ao abrir. É onde aparece o motivo de um erro.
FocusScope {
    id: raiz
    property bool aberto: false
    property string titulo
    property string texto
    readonly property var dicas: [{ b: "b", t: qsTr("Voltar") }, { b: "ombros", t: qsTr("Rolar rápido") }]
    signal fechar()
    anchors.fill: parent
    opacity: aberto ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    function preparar(t, conteudo) {
        titulo = t
        texto = conteudo || qsTr("O registro está vazio.")
        Qt.callLater(() => { rolagem.contentY = Math.max(0, rolagem.contentHeight - rolagem.height) })
    }
    function rolar(d) { rolagem.contentY = T.limitar(rolagem.contentY + d, 0, Math.max(0, rolagem.contentHeight - rolagem.height)) }
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Up) rolar(-90)
        else if (e.key === Qt.Key_Down) rolar(90)
        else if (e.key === Qt.Key_PageUp) rolar(-rolagem.height * 0.8)
        else if (e.key === Qt.Key_PageDown) rolar(rolagem.height * 0.8)
        else if (T.volta(e.key) || T.confirma(e.key)) fechar()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Text {
        x: Tema.margem; y: 44; width: parent.width - 2 * Tema.margem; elide: Text.ElideRight
        text: qsTr("Registro de %1").arg(raiz.titulo); textFormat: Text.PlainText; color: Tema.texto
        font { family: Tema.fonte; pixelSize: 42; weight: Font.Bold }
    }
    Rectangle {
        anchors { fill: parent; leftMargin: Tema.margem; rightMargin: Tema.margem; topMargin: 124; bottomMargin: Tema.alturaRodape + 24 }
        radius: Tema.curva(24); color: Tema.painel
        border { width: 2; color: Tema.borda }
        Flickable {
            id: rolagem
            anchors { fill: parent; margins: 28 }
            clip: true
            contentHeight: txt.height
            boundsBehavior: Flickable.StopAtBounds
            Text {
                id: txt
                width: rolagem.width
                text: raiz.visible ? raiz.texto : ""
                textFormat: Text.PlainText
                wrapMode: Text.WrapAnywhere
                color: Tema.textoMedio
                font { family: "monospace"; pixelSize: 20 }
            }
        }
    }
}
