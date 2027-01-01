import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    signal subir()
    signal abrir(var app)
    signal opcoes(var app)
    signal adicionar()

    signal pedirBusca()

    property string busca
    readonly property var apps: { Aplicativos.revisao; return Aplicativos.lista(busca) }
    readonly property var itens: apps.concat([{ acao: "adicionar", id: "adicionar", glifo: "mais", nome: qsTr("Adicionar App"), descricao: qsTr("AppImage, script ou programa") }])
    readonly property var atual: itens[grade.currentIndex] || itens[0]
    readonly property var dicas: [{ b: "a", t: atual.acao === "adicionar" ? qsTr("Adicionar") : qsTr("Abrir") }].concat(
        atual.acao === "adicionar" ? [] : [{ b: "x", t: qsTr("Opções") }],
        busca ? [{ b: "b", t: qsTr("Limpar busca") }] : [],
        [{ b: "y", t: qsTr("Buscar") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }])

    property string idAtual
    onItensChanged: Qt.callLater(() => {
        const n = itens.findIndex(i => i.id === idAtual)
        mover(n >= 0 ? n : grade.currentIndex)
    })
    function mover(n) { grade.currentIndex = T.limitar(n, 0, itens.length - 1); idAtual = atual.id }
    function mostrar(id) { busca = ""; idAtual = id }
    onBuscaChanged: { idAtual = ""; grade.currentIndex = 0 }
    function ativar() { atual.acao === "adicionar" ? adicionar() : abrir(atual) }

    Keys.onPressed: (e) => {
        const c = grade.colunas, i = grade.currentIndex
        if (e.key === Qt.Key_Left) { if (i % c > 0) mover(i - 1) }
        else if (e.key === Qt.Key_Right) { if (i % c < c - 1) mover(i + 1) }
        else if (e.key === Qt.Key_Up) { if (i < c) subir(); else mover(i - c) }
        else if (e.key === Qt.Key_Down) { if (Math.floor(i / c) < Math.floor((itens.length - 1) / c)) mover(i + c) }
        else if (T.confirma(e.key)) ativar()
        else if (T.busca(e.key)) pedirBusca()
        else if (T.volta(e.key)) { if (busca) busca = ""; else subir() }
        else if (T.opcoes(e.key)) { if (atual.acao !== "adicionar") opcoes(atual) }
        else return
        e.accepted = true
    }

    Text {
        x: Tema.margem; y: 34
        text: qsTr("APLICATIVOS"); color: Tema.texto
        font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 }
    }
    Text {
        x: Tema.margem; y: 94
        textFormat: Text.PlainText
        text: raiz.busca ? qsTr("%1 para \"%2\"").arg(raiz.apps.length === 1 ? qsTr("1 aplicativo") : qsTr("%1 aplicativos").arg(raiz.apps.length)).arg(raiz.busca)
                         : qsTr("%1 instalados neste computador").arg(raiz.apps.length)
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
    CampoBusca {
        anchors { right: parent.right; rightMargin: Tema.margem }
        y: 44
        texto: raiz.busca; dica: qsTr("Buscar aplicativos")
        onAcionado: raiz.pedirBusca()
    }
    GridView {
        id: grade
        readonly property int colunas: Math.max(1, Math.floor((width - 2) / 350))
        x: Tema.margem - 14
        anchors { top: parent.top; topMargin: 144; bottom: parent.bottom }
        width: parent.width - 2 * (Tema.margem - 14)
        clip: true
        model: raiz.itens
        cellWidth: Math.floor(width / colunas)
        cellHeight: 286
        topMargin: 8
        interactive: false
        highlightMoveDuration: Tema.suave
        highlightRangeMode: GridView.ApplyRange
        preferredHighlightBegin: 8
        preferredHighlightEnd: Math.max(cellHeight, height - 10)
        bottomMargin: 12
        delegate: Item {
            id: celula
            required property int index
            required property var modelData
            width: grade.cellWidth; height: grade.cellHeight
            z: GridView.isCurrentItem ? 2 : 1
            CartaoApp {
                anchors { fill: parent; margins: 15 }
                dado: celula.modelData
                focado: celula.GridView.isCurrentItem && raiz.activeFocus
                onAcionado: {
                    const ja = grade.currentIndex === celula.index
                    raiz.mover(celula.index)
                    if (ja || celula.modelData.acao === "adicionar") raiz.ativar()
                }
            }
        }
        WheelHandler { onWheel: (w) => raiz.mover(grade.currentIndex + (w.angleDelta.y < 0 ? grade.colunas : -grade.colunas)) }
    }
}
