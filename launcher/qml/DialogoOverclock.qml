import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Depois de subir a frequência: sem confirmação, ela volta sozinha. Se a imagem sumir, basta esperar.
FocusScope {
    id: raiz
    property bool aberto: false
    property int botao: 0
    signal fechar()
    readonly property var dicas: [{ b: "a", t: qsTr("Selecionar") }, { b: "b", t: qsTr("Voltar ao que era") }]
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    onAbertoChanged: if (aberto) botao = 0
    function escolher(n) { if (n === 1) Overclock.confirmar(); else Overclock.desfazer() }
    Connections { target: Overclock; function onContagem() { if (raiz.aberto && Overclock.faltam <= 0) raiz.fechar() } }
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Left) botao = 0
        else if (e.key === Qt.Key_Right) botao = 1
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) escolher(botao) }
        else if (T.volta(e.key)) escolher(0)
        e.accepted = true
    }
    Rectangle { anchors.fill: parent; color: Tema.veu }
    MouseArea { anchors.fill: parent }
    Rectangle {
        anchors.centerIn: parent
        width: 860; height: corpo.implicitHeight + 88; radius: Tema.curva(28)
        color: Tema.painel
        border { width: 2; color: Tema.borda }
        Column {
            id: corpo
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 44 }
            spacing: 18
            Text { text: qsTr("Manter a GPU em até %1 MHz?").arg(Overclock.maximo); color: Tema.texto; font { family: Tema.fonte; pixelSize: 34; weight: Font.Bold } }
            Text {
                width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.2
                text: qsTr("Se a imagem estiver normal, pode manter. Sem resposta, volta ao que era em %1 s.").arg(Overclock.faltam) + "\n"
                    + qsTr("O teste de verdade é jogar: se o PC travar, ele não usa este clock na próxima vez que ligar.")
                color: Tema.textoMedio; font { family: Tema.fonte; pixelSize: 22 }
            }
            Rectangle {
                width: parent.width; height: 8; radius: 4; color: Tema.trilho
                Rectangle { height: 8; radius: 4; color: Tema.destaque; width: parent.width * Overclock.faltam / 20; Behavior on width { NumberAnimation { duration: 900 } } }
            }
            Row {
                spacing: 20; topPadding: 6
                Botao { texto: qsTr("Voltar ao que era"); glifo: "atualizar"; focado: raiz.botao === 0 && raiz.activeFocus; onAcionado: raiz.escolher(0) }
                Botao { texto: qsTr("Manter"); glifo: "certo"; principal: true; focado: raiz.botao === 1 && raiz.activeFocus; onAcionado: raiz.escolher(1) }
            }
        }
    }
}
