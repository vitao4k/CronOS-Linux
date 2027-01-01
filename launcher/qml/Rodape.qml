import QtQuick
import CronOS.Nucleo

Item {
    id: raiz
    property var dicas: []
    height: Tema.alturaRodape
    Rectangle { width: parent.width; height: 2; color: Tema.divisor }
    Row {
        x: Tema.margem
        anchors.verticalCenter: parent.verticalCenter
        spacing: 34
        Repeater {
            model: raiz.dicas
            Row {
                id: dica
                required property var modelData
                spacing: 11
                Tecla { botao: dica.modelData.b || ""; texto: dica.modelData.tecla || ""; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    text: dica.modelData.t; color: Tema.dica
                    anchors.verticalCenter: parent.verticalCenter
                    font { family: Tema.fonte; pixelSize: 19 }
                }
            }
        }
    }
    Text {
        anchors { right: parent.right; rightMargin: Tema.margem; verticalCenter: parent.verticalCenter }
        text: "Kernel " + Sistema.kernel + "  //  " + Sistema.nome + " v" + Sistema.versao
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 18 }
    }
}
