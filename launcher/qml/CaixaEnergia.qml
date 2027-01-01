import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Aparece ao segurar o botão central do controle no launcher.
FocusScope {
    id: raiz
    property bool aberto: false
    readonly property var dicas: [{ b: "a", t: qsTr("Selecionar") }, { b: "b", t: qsTr("Voltar") }]
    signal fechar()
    signal escolhido(string acao)
    anchors.fill: parent
    opacity: aberto ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    function preparar() { linha.preparar() }

    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Left) linha.mover(-1)
        else if (e.key === Qt.Key_Right) linha.mover(1)
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) linha.escolher(linha.indice) }
        else if (T.volta(e.key) || T.menu(e.key)) fechar()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.veu }
    MouseArea { anchors.fill: parent; onClicked: raiz.fechar() }
    Rectangle {
        anchors.centerIn: parent
        width: Math.max(linha.width, 640) + 96
        height: col.height + 88
        radius: Tema.curva(28)
        color: Tema.painel
        border { width: 2; color: Tema.borda }
        MouseArea { anchors.fill: parent }
        Column {
            id: col
            anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 44 }
            spacing: 28
            OpcoesEnergia { id: linha; focado: raiz.activeFocus; anchors.horizontalCenter: parent.horizontalCenter; onEscolhido: (a) => { raiz.fechar(); raiz.escolhido(a) } }
            Text {
                visible: Controle.conectado && !linha.endereco
                width: Math.max(linha.width, 640); horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                text: qsTr("Este controle está no cabo ou em um adaptador USB. Para desligar, use o botão dele: por aqui, só no Bluetooth.")
                color: Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 20 }
            }
        }
    }
}
