import QtQuick
import CronOS.Nucleo

// Quais programas estão usando o processador.
Rectangle {
    id: raiz
    readonly property var l: Consumo.lista
    height: col.height + 36; radius: Tema.curva(18)
    color: Tema.superficie; border { width: 2; color: Tema.borda }
    Column {
        id: col
        x: 20; y: 16; width: parent.width - 40; spacing: 10
        Text {
            text: qsTr("Quem mais usa o processador"); color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 18; weight: Font.Medium }
        }
        Text {
            visible: raiz.l.length === 0
            text: Consumo.observando ? qsTr("Quase nada em uso agora.") : ""; color: Tema.texto
            font { family: Tema.fonte; pixelSize: 21 }
        }
        Repeater {
            model: raiz.l.length
            Item {
                id: linha
                required property int index
                readonly property var d: raiz.l[index] || ({})
                width: col.width; height: 28
                Text { width: 420; elide: Text.ElideRight; textFormat: Text.PlainText; text: linha.d.nome || ""; color: Tema.texto; font { family: Tema.fonte; pixelSize: 21; weight: Font.Medium } }
                Rectangle {
                    x: 440; width: parent.width - 440 - 110; height: 6; radius: 3; color: Tema.trilho; anchors.verticalCenter: parent.verticalCenter
                    Rectangle { width: parent.width * Math.min(1, (linha.d.uso || 0) / 100); height: 6; radius: 3; color: (linha.d.uso || 0) >= 50 ? Tema.aviso : Tema.destaque }
                }
                Text { anchors.right: parent.right; text: (linha.d.uso || 0).toFixed(linha.d.uso < 10 ? 1 : 0).replace(".", ",") + "%"; color: Tema.texto; font { family: Tema.fonte; pixelSize: 21; weight: Font.DemiBold } }
            }
        }
        Text {
            visible: Consumo.shaders
            width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.2
            text: qsTr("A Steam está preparando os shaders dos seus jogos. É normal depois de instalar ou atualizar, e acaba sozinho. Para ela não fazer isso em segundo plano: Steam > Configurações > Downloads.")
            color: Tema.aviso; font { family: Tema.fonte; pixelSize: 19 }
        }
    }
}
