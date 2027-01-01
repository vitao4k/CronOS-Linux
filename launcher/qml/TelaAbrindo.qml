import QtQuick
import QtQuick.Window
import CronOS.Nucleo
import "Teclas.js" as T

// Aparece do clique em "Jogar" até o jogo ocupar a tela.
FocusScope {
    id: raiz
    property bool aberto: false
    readonly property var item: Executor.atual
    readonly property bool fechando: Executor.estado === "fechando"
    readonly property var dicas: fechando ? [] : [{ b: "b", t: qsTr("Opções") }]
    signal voltar()
    anchors.fill: parent
    opacity: aberto ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Tema.suave } }
    // Guarda os dados para a animação de saída, quando Executor.atual já foi limpo.
    property string nome
    property string arte
    onItemChanged: if (item.nome) { nome = item.nome; arte = item.arte || "" }
    Component.onCompleted: if (item.nome) { nome = item.nome; arte = item.arte || "" }

    Keys.onPressed: (e) => {
        if (!fechando && !e.isAutoRepeat && (T.volta(e.key) || T.menu(e.key))) voltar()
        e.accepted = true
    }

    property int espera: 0
    onAbertoChanged: espera = 0
    Timer { interval: 1000; repeat: true; running: raiz.aberto; onTriggered: raiz.espera++ }

    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Image {
        anchors.fill: parent
        visible: raiz.arte
        opacity: 0.55
        asynchronous: true
        sourceSize: Tema.nitido(width, height)
        source: raiz.visible && raiz.arte ? "image://arte/heroi/" + raiz.arte + "/0" : ""
    }
    Column {
        x: Tema.margem; width: 1100
        anchors.verticalCenter: parent.verticalCenter
        spacing: 26
        Item {   // indicador girando
            width: 76; height: 76
            Girando { anchors.fill: parent; tamanho: 76; ativo: raiz.aberto && raiz.Window.active }
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
            text: raiz.nome; textFormat: Text.PlainText; color: Tema.texto
            font { family: Tema.fonte; pixelSize: 64; weight: Font.Bold; letterSpacing: -1 }
        }
        Text {
            text: raiz.fechando ? qsTr("Fechando...") : qsTr("Abrindo..."); color: Tema.textoMedio
            font { family: Tema.fonte; pixelSize: 30; weight: Font.Medium }
        }
        Text {
            width: parent.width; wrapMode: Text.WrapAtWordBoundaryOrAnywhere; maximumLineCount: 2; elide: Text.ElideRight
            visible: text && !raiz.fechando; textFormat: Text.PlainText
            text: Executor.preparo; color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 22 }
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap
            visible: raiz.espera >= 12 && !raiz.fechando && raiz.item.execucao === "proton"
            text: qsTr("Na primeira vez, o Proton baixa e prepara alguns componentes. Isso pode levar alguns minutos.")
            color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 22 }
        }
    }
    Text {
        x: Tema.margem
        anchors { bottom: parent.bottom; bottomMargin: Tema.alturaRodape + 30 }
        visible: !raiz.fechando
        text: Controle.conectado ? qsTr("Durante o jogo, segure o botão central do controle para abrir o Painel Rápido.")
                                 : qsTr("Durante o jogo, aperte Ctrl+Alt+Home para abrir o Painel Rápido.")
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
}
