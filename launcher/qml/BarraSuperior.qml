import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    property var abas: []
    property int atual: 0
    property var dicas: [{ b: "a", t: qsTr("Abrir") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]
    signal trocar(int n)
    signal descer()
    height: Tema.alturaBarra

    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Left) trocar(T.limitar(atual - 1, 0, abas.length - 1))
        else if (e.key === Qt.Key_Right) trocar(T.limitar(atual + 1, 0, abas.length - 1))
        else if (e.key === Qt.Key_Down || T.confirma(e.key) || T.volta(e.key)) descer()
        else return
        e.accepted = true
    }

    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 2; color: Tema.divisor }

    Row {
        id: esquerda
        x: Tema.margem
        anchors.verticalCenter: parent.verticalCenter
        spacing: 16
        Glifo { nome: "marca"; tamanho: 50; cor: Tema.destaque; anchors.verticalCenter: parent.verticalCenter }
        Text {
            text: Sistema.nome; color: Tema.texto
            anchors.verticalCenter: parent.verticalCenter
            font { family: Tema.fonte; pixelSize: 30; weight: Font.Bold }
        }
        Rectangle { width: 2; height: 44; color: Tema.divisor; anchors.verticalCenter: parent.verticalCenter }
        Avatar { tamanho: 46; anchors.verticalCenter: parent.verticalCenter }
        Text {
            text: Sistema.usuario; color: Tema.textoFraco
            width: Math.min(implicitWidth, 150); elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            font { family: Tema.fonte; pixelSize: 21; weight: Font.Medium }
        }
    }

    Rectangle {
        id: pilula
        anchors.centerIn: parent
        width: itens.implicitWidth + 12; height: 56; radius: Tema.curva(28)
        color: Tema.superficieForte
        border { width: 2; color: Tema.borda }
        Row {
            id: itens
            anchors.centerIn: parent
            Repeater {
                model: raiz.abas
                Rectangle {
                    id: aba
                    required property int index
                    required property var modelData
                    readonly property bool ativa: index === raiz.atual
                    width: ab.implicitWidth + 34; height: 44; radius: Tema.curva(22)
                    color: ativa ? Tema.botao : "transparent"
                    Contorno { raio: Tema.curva(22); ativo: aba.ativa && raiz.activeFocus }
                    Row {
                        id: ab
                        anchors.centerIn: parent
                        spacing: 9
                        Glifo { nome: aba.modelData.glifo; tamanho: 22; cor: aba.ativa ? Tema.botaoTexto : Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: aba.modelData.nome
                            color: aba.ativa ? Tema.botaoTexto : Tema.textoFraco
                            anchors.verticalCenter: parent.verticalCenter
                            font { family: Tema.fonte; pixelSize: 19; weight: Font.DemiBold }
                        }
                    }
                    Rectangle {
                        visible: aba.ativa
                        width: 8; height: 8; radius: 4; color: Tema.destaque
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.bottom; topMargin: 13 }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.trocar(aba.index) }
                }
            }
        }
    }

    Row {
        anchors { right: parent.right; rightMargin: Tema.margem; verticalCenter: parent.verticalCenter }
        spacing: 16
        Row {
            id: baixa
            readonly property bool falhou: Downloads.fila.some(d => d.estado === "erro")
            visible: Downloads.quantos > 0
            spacing: 8
            anchors.verticalCenter: parent.verticalCenter
            Glifo { nome: Downloads.ativo ? "baixar" : baixa.falhou ? "alerta" : "pausa"; tamanho: 26; cor: Downloads.ativo ? Tema.destaque : baixa.falhou ? Tema.aviso : Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter }
            Text {
                visible: Downloads.ativo
                text: Math.floor(Downloads.pct) + "%"; color: Tema.destaque; anchors.verticalCenter: parent.verticalCenter
                font { family: Tema.fonte; pixelSize: 18; weight: Font.DemiBold }
            }
        }
        Row {
            visible: Controle.conectado
            spacing: 6
            anchors.verticalCenter: parent.verticalCenter
            Glifo { nome: "controle"; tamanho: 30; cor: Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter }
            Rectangle {   // bateria do controle
                visible: Controle.bateria >= 0
                width: 32; height: 16; radius: 4; color: "transparent"
                border { width: 2; color: Tema.textoFraco }
                anchors.verticalCenter: parent.verticalCenter
                Rectangle {
                    x: 3; y: 3; height: 10; radius: 2
                    width: 26 * Math.max(0.12, Controle.bateria / 4)
                    color: Controle.bateria <= 1 ? Tema.perigo : Tema.texto
                }
            }
        }
        Glifo { nome: Sistema.rede || "semrede"; tamanho: 28; cor: Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter }
        Glifo { visible: Sistema.bluetooth; nome: "bluetooth"; tamanho: 26; cor: Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter }
        Glifo { visible: Sistema.disco && !(Downloads.quantos > 0); nome: "disco"; tamanho: 26; cor: Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter }
        Text {
            visible: text && !(Downloads.quantos > 0); text: Sistema.disco; color: Tema.textoFraco
            anchors.verticalCenter: parent.verticalCenter
            font { family: Tema.fonte; pixelSize: 18; weight: Font.Medium }
        }
        Text {
            text: Sistema.hora; color: Tema.texto
            anchors.verticalCenter: parent.verticalCenter
            font { family: Tema.fonte; pixelSize: 25; weight: Font.DemiBold }
        }
    }
}
