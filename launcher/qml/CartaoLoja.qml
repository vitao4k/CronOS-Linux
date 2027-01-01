import QtQuick
import CronOS.Nucleo

// Dois formatos: a entrada de uma loja (glifo grande) e um jogo do catálogo (capa deitada, nome e preço).
Item {
    id: raiz
    property var dado: ({})
    property bool focado: false
    readonly property bool entrada: dado.acao === "entrada"
    signal acionado()
    scale: focado ? 1.03 : 1
    z: focado ? 2 : 1
    opacity: dado.breve ? 0.75 : 1
    Behavior on scale { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }

    Contorno { ativo: raiz.focado; raio: Tema.raio }
    Rectangle {
        anchors.fill: parent
        radius: Tema.raio
        color: Tema.superficieForte
        border { width: 2; color: Tema.borda }
    }

    Column {
        visible: raiz.entrada
        anchors.centerIn: parent
        width: parent.width - 40
        spacing: 12
        Glifo { nome: raiz.dado.glifo || ""; tamanho: 78; cor: Tema.glifo; anchors.horizontalCenter: parent.horizontalCenter }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
            text: raiz.dado.nome || ""; color: Tema.texto
            font { family: Tema.fonte; pixelSize: 30; weight: Font.Bold }
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
            text: raiz.dado.descricao || ""; color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 19 }
        }
        Rectangle {
            visible: !!raiz.dado.estado
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(est.implicitWidth + 32, parent.width); height: 36; radius: Tema.curva(18)
            color: raiz.dado.ligada ? "#1f4bd488" : "#1fffffff"
            Text {
                id: est
                anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                text: raiz.dado.estado || ""; textFormat: Text.PlainText
                color: raiz.dado.ligada ? Tema.verde : raiz.dado.problema ? Tema.aviso : Tema.texto
                font { family: Tema.fonte; pixelSize: 18; weight: Font.DemiBold }
            }
        }
    }

    Item {
        visible: !raiz.entrada
        anchors.fill: parent
        readonly property string url: raiz.dado.capaUrl || ""
        Image {
            id: capa
            width: parent.width; height: parent.height - 116 + Tema.raio
            asynchronous: true
            visible: source != ""
            sourceSize: Tema.nitido(width, height)
            source: {
                if (raiz.entrada || raiz.dado.atalho) return ""
                Imagens.revisao
                const arte = raiz.dado.arte || Imagens.arteDe(raiz.dado.nome || "", raiz.dado.capas || [parent.url])
                return "image://arte/capa/" + arte + "/" + Math.round(1000 * Tema.raio / width)
            }
        }
        Glifo { visible: !!raiz.dado.atalho; nome: "busca"; tamanho: 80; cor: Tema.textoFraco; anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 60 } }
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 116; radius: Tema.raio
            color: Tema.opaco
            Rectangle { width: parent.width; height: Tema.raio; color: parent.color }
            Text {
                x: 20; y: 14; width: parent.width - 40; elide: Text.ElideRight
                text: raiz.dado.nome || ""; textFormat: Text.PlainText; color: Tema.texto
                font { family: Tema.fonte; pixelSize: 24; weight: Font.DemiBold }
            }
            Text {
                x: 20; y: 46; width: parent.width - 40; elide: Text.ElideRight
                text: (raiz.dado.lojaNome || "") + (raiz.dado.nativo ? "  •  " + qsTr("Linux nativo") : ""); color: Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 18 }
            }
            Row {
                x: 20; y: 76; spacing: 10
                Text {
                    text: raiz.dado.instalado ? qsTr("Instalado") : raiz.dado.adquirido ? qsTr("Adquirido") : raiz.dado.preco || ""
                    color: raiz.dado.adquirido || raiz.dado.instalado || (raiz.dado.preco || "").startsWith(qsTr("Grátis")) ? Tema.verde : Tema.texto
                    font { family: Tema.fonte; pixelSize: 21; weight: Font.DemiBold }
                }
                Text {
                    visible: !!raiz.dado.cheio && !raiz.dado.adquirido
                    anchors.baseline: parent.children[0].baseline
                    text: raiz.dado.cheio || ""; color: Tema.textoFraco
                    font { family: Tema.fonte; pixelSize: 17; strikeout: true }
                }
            }
        }
    }
    Rectangle { anchors.fill: parent; radius: Tema.raio; color: "transparent"; border { width: 2; color: Tema.borda } }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
