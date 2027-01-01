import QtQuick
import QtQuick.Window
import CronOS.Nucleo
import "Teclas.js" as T

// Fica atrás da janela de login e mostra o que está acontecendo.
FocusScope {
    id: raiz
    property bool aberto: false
    property var loja: null
    signal fechar()
    readonly property bool naJanela: Entrada.loja !== ""
    readonly property var dicas: naJanela ? [{ b: "b", t: qsTr("Cancelar") }] : []
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    Keys.onPressed: (e) => { if (T.volta(e.key) && naJanela) Entrada.cancelar(); e.accepted = true }
    Rectangle { anchors.fill: parent; color: Qt.alpha(Tema.fundo, 0.95) }
    MouseArea { anchors.fill: parent }
    Column {
        anchors.centerIn: parent
        width: 900; spacing: 26
        Item {
            width: 90; height: 90; anchors.horizontalCenter: parent.horizontalCenter
            Girando { anchors.fill: parent; tamanho: 90; ativo: raiz.aberto && raiz.Window.active }
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: raiz.naJanela ? qsTr("Entre na sua conta na janela que abriu") : qsTr("Conectando à %1...").arg(raiz.loja ? raiz.loja.nome : ""); color: Tema.texto
            font { family: Tema.fonte; pixelSize: 40; weight: Font.Bold }
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; lineHeight: 1.3
            text: raiz.naJanela ? qsTr("É a página oficial da loja. Sua senha não passa pelo launcher e não fica salva.\nNo controle: o analógico move o ponteiro, A clica e B fecha.") : qsTr("Só falta buscar a lista dos seus jogos.")
            color: Tema.textoMedio; font { family: Tema.fonte; pixelSize: 24 }
        }
    }
}
