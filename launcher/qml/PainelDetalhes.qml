import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    property var item: ({})
    property bool aberto: false
    readonly property var dicas: [{ b: "a", t: botao && novo ? qsTr("Atualizar") : qsTr("Jogar") }, { b: "b", t: qsTr("Voltar") }]
    signal fechar()
    signal jogar(var item)
    signal atualizar(var item)
    property int botao: 0
    onAbertoChanged: botao = 0
    readonly property bool novo: !!item.atualizar && Executor.atualId !== item.id
    anchors.fill: parent
    opacity: aberto ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    Keys.onPressed: (e) => {
        if (T.confirma(e.key)) { if (botao && novo) atualizar(item); else jogar(item) }
        else if (novo && (e.key === Qt.Key_Right || e.key === Qt.Key_Left)) botao = e.key === Qt.Key_Right ? 1 : 0
        else if (T.volta(e.key)) fechar()
        e.accepted = true
    }
    readonly property var fatos: !item.id ? [] : [
        { n: qsTr("Origem"), v: item.origemNome },
        { n: qsTr("Executa com"), v: item.execucao !== "proton" ? qsTr("Linux nativo") : item.versaoProton || (item.appid ? qsTr("Proton (escolhido na Steam)") : qsTr("Proton (automático)")) },
        { n: qsTr("Tempo de jogo"), v: Sistema.duracao(item.segundos) },
        { n: qsTr("Última sessão"), v: Sistema.tempoRelativo(item.ultimoUso) },
        { n: qsTr("Arquivo"), v: item.appid ? qsTr("Instalado pela Steam") : item.loja.id ? item.loja.pasta : item.arquivo }
    ].concat(item.argumentos ? [{ n: qsTr("Argumentos"), v: item.argumentos }] : [])

    Rectangle { anchors.fill: parent; color: Tema.veu }
    MouseArea { anchors.fill: parent; onClicked: raiz.fechar() }
    Rectangle {
        anchors.centerIn: parent
        width: 1320
        height: Math.max(680, col.implicitHeight + 88)
        radius: Tema.curva(28)
        color: Tema.painel
        border { width: 2; color: Tema.borda }
        MouseArea { anchors.fill: parent }
        Image {
            id: arte
            x: 44; y: 44; width: 400; height: 592
            sourceSize: Tema.nitido(width, height)
            source: raiz.visible && raiz.item.arte ? "image://arte/capa/" + raiz.item.arte + "/50" : ""
        }
        Column {
            id: col
            anchors { left: arte.right; leftMargin: 48; right: parent.right; rightMargin: 48 }
            y: 44
            spacing: 18
            Text {
                width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
                textFormat: Text.PlainText
                text: raiz.item.nome || ""; color: Tema.texto
                font { family: Tema.fonte; pixelSize: 44; weight: Font.Bold }
            }
            Text {
                width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.25; visible: text; bottomPadding: 8
                text: raiz.item.descricao || ""; color: Tema.textoMedio
                font { family: Tema.fonte; pixelSize: 23 }
            }
            Repeater {
                model: raiz.fatos
                Item {
                    id: fato
                    required property var modelData
                    width: col.width; height: Math.max(50, v.height + 20)
                    Rectangle { width: parent.width; height: 2; color: Tema.divisor }
                    Text { y: 16; text: fato.modelData.n; color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 21 } }
                    Text {
                        id: v
                        x: 230; y: 16; width: parent.width - 230; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: fato.modelData.v; color: Tema.texto; font { family: Tema.fonte; pixelSize: 21; weight: Font.Medium }
                    }
                }
            }
            Item { width: 1; height: 4 }
            Row {
                spacing: 20
                Botao { principal: !raiz.botao; focado: !raiz.botao; glifo: "jogar"; texto: Executor.atualId === raiz.item.id ? qsTr("Voltar ao jogo") : qsTr("Jogar"); onAcionado: raiz.jogar(raiz.item) }
                Botao { visible: raiz.novo; principal: raiz.botao === 1; focado: raiz.botao === 1; glifo: "atualizar"; texto: qsTr("Atualizar"); onAcionado: raiz.atualizar(raiz.item) }
            }
        }
    }
}
