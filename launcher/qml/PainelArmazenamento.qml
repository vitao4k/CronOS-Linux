import QtQuick
import CronOS.Nucleo

// Quanto espaço existe, o que ocupa e quais discos estão ligados.
Column {
    id: raiz
    readonly property var r: Armazenamento.resumo
    readonly property var discos: Armazenamento.discos
    readonly property bool medido: r.total > 0
    readonly property real total: discos.reduce((s, d) => s + (d.montado ? d.total : 0), 0)
    readonly property real livre: discos.reduce((s, d) => s + (d.montado ? d.livre : 0), 0)
    readonly property var partes: medido ? [{ nome: qsTr("Jogos"), v: r.jogos, cor: "" + Tema.destaque }, { nome: qsTr("Proton"), v: r.proton, cor: "" + Tema.azul },
                                            { nome: qsTr("Sistema"), v: r.sistema, cor: "#9b5cf0" }, { nome: qsTr("Outros"), v: r.outros, cor: "#ff9a1f" }]
                                         : [{ nome: qsTr("Em uso"), v: total - livre, cor: "#6f8494" }]
    function tam(b) { return b >= 999e9 ? (b / 1e12).toFixed(1).replace(".", ",").replace(",0", "") + " TB" : b >= 1e10 ? Math.round(b / 1e9) + " GB" : b >= 1e9 ? (b / 1e9).toFixed(1).replace(".", ",") + " GB" : Math.round(b / 1e6) + " MB" }
    spacing: 14

    Rectangle {
        width: raiz.width; height: 224; radius: Tema.curva(18)
        color: Tema.superficie; border { width: 2; color: Tema.borda }
        Text { x: 26; y: 20; text: qsTr("CAPACIDADE TOTAL"); color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 18; weight: Font.Medium; letterSpacing: 0.5 } }
        Text {
            anchors { right: parent.right; rightMargin: 26 } y: 20; visible: Armazenamento.medindo
            text: qsTr("Calculando..."); color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 18 }
        }
        Text { id: usado; x: 26; y: 48; text: raiz.tam(raiz.total - raiz.livre); color: Tema.texto; font { family: Tema.fonte; pixelSize: 44; weight: Font.Bold } }
        Text { anchors { left: usado.right; leftMargin: 12; baseline: usado.baseline } text: qsTr("usados de %1").arg(raiz.tam(raiz.total)); color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 22 } }
        Text { anchors { right: parent.right; rightMargin: 26; baseline: usado.baseline } text: qsTr("%1 livres").arg(raiz.tam(raiz.livre)); color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 22 } }
        Rectangle {
            id: trilho
            x: 26; y: 116; width: parent.width - 52; height: 40; radius: 10; color: Tema.trilho; clip: true
            Row {
                height: parent.height; spacing: 2
                Repeater {
                    model: raiz.partes
                    Rectangle {
                        required property var modelData
                        width: raiz.total > 0 ? Math.max(modelData.v > 0 ? 3 : 0, (trilho.width - 8) * modelData.v / raiz.total) : 0
                        height: trilho.height; color: modelData.cor
                    }
                }
            }
            Rectangle { anchors.fill: parent; radius: 10; color: "transparent"; border { width: 2; color: Tema.borda } }
        }
        Row {
            x: 26; y: 174; spacing: 34
            Repeater {
                model: raiz.partes.concat([{ nome: qsTr("Livre"), v: raiz.livre, cor: "#4a6072" }])
                Row {
                    required property var modelData
                    spacing: 10
                    Rectangle { width: 14; height: 14; radius: 7; color: modelData.cor; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: modelData.nome; color: Tema.texto; font { family: Tema.fonte; pixelSize: 19; weight: Font.Medium } }
                    Text { text: raiz.tam(modelData.v); color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 19 } }
                }
            }
        }
    }
    Grid {
        columns: raiz.discos.length > 1 ? 2 : 1; spacing: 14
        Repeater {
            model: raiz.discos
            Rectangle {
                id: d
                required property var modelData
                readonly property real uso: modelData.total > 0 && modelData.montado ? 1 - modelData.livre / modelData.total : 0
                width: raiz.discos.length > 1 ? (raiz.width - 14) / 2 : raiz.width; height: 158; radius: Tema.curva(18)
                color: Tema.superficie; border { width: 2; color: Tema.borda }
                Glifo { x: 24; y: 24; nome: d.modelData.externo ? "usb" : "disco"; tamanho: 40; cor: Tema.glifo }
                Text { x: 84; y: 16; width: parent.width - 110; elide: Text.ElideRight; textFormat: Text.PlainText; text: d.modelData.nome; color: Tema.texto; font { family: Tema.fonte; pixelSize: 24; weight: Font.DemiBold } }
                Text { x: 84; y: 48; width: parent.width - 110; elide: Text.ElideRight; textFormat: Text.PlainText; text: d.modelData.detalhe; color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 18 } }
                Rectangle {
                    x: 24; y: 88; width: parent.width - 116; height: 10; radius: 5; color: Tema.trilho
                    Rectangle { width: parent.width * d.uso; height: 10; radius: 5; color: d.uso > 0.92 ? Tema.perigo : d.uso > 0.82 ? Tema.aviso : Tema.destaque }
                }
                Text { anchors { right: parent.right; rightMargin: 24 } y: 80; text: d.modelData.montado ? Math.round(d.uso * 100) + "%" : ""; color: Tema.texto; font { family: Tema.fonte; pixelSize: 20; weight: Font.DemiBold } }
                Text {
                    x: 24; y: 114; width: parent.width - 48; elide: Text.ElideRight; textFormat: Text.PlainText
                    text: d.modelData.montado ? qsTr("%1 livres de %2  •  %3 em %4").arg(raiz.tam(d.modelData.livre)).arg(raiz.tam(d.modelData.total)).arg(d.modelData.formato).arg(d.modelData.montado)
                                              : qsTr("Conectado, mas ainda não aberto  •  %1").arg(d.modelData.formato)
                    color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 18 }
                }
            }
        }
    }
}
