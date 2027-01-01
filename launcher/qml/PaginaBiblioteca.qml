import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    signal subir()
    signal jogar(var item)
    signal opcoes(var item)
    signal adicionar()
    signal pedirBusca()

    property bool nosFiltros: false
    property int filtro: 0
    property string busca
    readonly property var filtros: [
        { id: "todos", nome: qsTr("Todos") }, { id: "favoritos", nome: qsTr("Favoritos") }, { id: "steam", nome: "Steam" },
        { id: "epic", nome: "Epic" }, { id: "gog", nome: "GOG" }, { id: "recomp", nome: "Recomp" },
        { id: "executavel", nome: qsTr("Executáveis") }
    ]
    readonly property var jogos: { Biblioteca.revisao; return Biblioteca.jogos(filtros[filtro].id, busca) }
    readonly property var itens: jogos.concat([{ acao: "adicionar", id: "adicionar" }])
    readonly property var atual: itens[grade.currentIndex] || itens[0]
    readonly property var dicas: nosFiltros
        ? [{ b: "a", t: qsTr("Ver jogos") }, { b: "y", t: qsTr("Buscar") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]
        : [{ b: "a", t: atual.acao === "adicionar" ? qsTr("Adicionar") : Executor.atualId === atual.id ? qsTr("Voltar ao jogo") : qsTr("Jogar") }].concat(
              atual.acao === "adicionar" ? [] : [{ b: "x", t: qsTr("Opções") }],
              busca ? [{ b: "b", t: qsTr("Limpar busca") }] : [],
              [{ b: "y", t: qsTr("Buscar") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }])

    property string idAtual
    onItensChanged: Qt.callLater(() => {
        const n = itens.findIndex(i => i.id === idAtual)
        grade.currentIndex = n >= 0 ? n : T.limitar(grade.currentIndex, 0, itens.length - 1)
        idAtual = atual.id
    })
    function mover(n) { grade.currentIndex = T.limitar(n, 0, itens.length - 1); idAtual = atual.id }
    function escolherFiltro(n) { filtro = T.limitar(n, 0, filtros.length - 1); mover(0) }
    function mostrar(id) { busca = ""; filtro = 0; nosFiltros = false; idAtual = id }
    function ativar() { atual.acao === "adicionar" ? adicionar() : jogar(atual) }

    Keys.onPressed: (e) => {
        const c = grade.colunas, i = grade.currentIndex
        if (T.busca(e.key)) pedirBusca()
        else if (nosFiltros) {
            if (e.key === Qt.Key_Left) escolherFiltro(filtro - 1)
            else if (e.key === Qt.Key_Right) escolherFiltro(filtro + 1)
            else if (e.key === Qt.Key_Up) { nosFiltros = false; subir() }
            else if (e.key === Qt.Key_Down || T.confirma(e.key) || T.volta(e.key)) nosFiltros = false
            else return
        }
        else if (e.key === Qt.Key_Left) { if (i % c > 0) mover(i - 1) }
        else if (e.key === Qt.Key_Right) { if (i % c < c - 1) mover(i + 1) }
        else if (e.key === Qt.Key_Up) { if (i < c) nosFiltros = true; else mover(i - c) }
        else if (e.key === Qt.Key_Down) { if (Math.floor(i / c) < Math.floor((itens.length - 1) / c)) mover(i + c) }
        else if (T.confirma(e.key)) ativar()
        else if (T.volta(e.key)) { if (busca) busca = ""; else nosFiltros = true }
        else if (T.opcoes(e.key)) { if (atual.acao !== "adicionar") opcoes(atual) }
        else return
        e.accepted = true
    }

    Text {
        x: Tema.margem; y: 34
        text: qsTr("BIBLIOTECA"); color: Tema.texto
        font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 }
    }
    Text {
        x: Tema.margem; y: 94
        text: {
            const n = raiz.jogos.length
            const q = n === 0 ? qsTr("Nenhum jogo") : n === 1 ? qsTr("1 jogo") : qsTr("%1 jogos").arg(n)
            return raiz.busca ? qsTr("%1 para \"%2\"").arg(q).arg(raiz.busca) : q + "  •  " + qsTr("Mais recentes primeiro")
        }
        textFormat: Text.PlainText
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
    CampoBusca {
        anchors { right: parent.right; rightMargin: Tema.margem }
        y: 44
        texto: raiz.busca; dica: qsTr("Buscar na biblioteca")
        onAcionado: raiz.pedirBusca()
    }
    Row {
        x: Tema.margem; y: 144
        spacing: 14
        Repeater {
            model: raiz.filtros
            Chip {
                required property int index
                required property var modelData
                texto: modelData.nome
                marcado: index === raiz.filtro
                focado: marcado && raiz.nosFiltros && raiz.activeFocus
                onAcionado: raiz.escolherFiltro(index)
            }
        }
    }

    GridView {
        id: grade
        readonly property int colunas: Math.max(1, Math.floor((width - 2) / (365 * Tema.cartao)))
        x: Tema.margem - 14
        anchors { top: parent.top; topMargin: 206; bottom: parent.bottom }
        width: parent.width - 2 * (Tema.margem - 14)
        clip: true
        model: raiz.itens
        cellWidth: Math.floor(width / colunas)
        cellHeight: Math.round((cellWidth - 28) * 1.56) + 30
        topMargin: 8
        bottomMargin: 12
        interactive: false
        highlightMoveDuration: Tema.suave
        highlightRangeMode: GridView.ApplyRange
        preferredHighlightBegin: 8
        preferredHighlightEnd: Math.max(cellHeight, height - 20)
        cacheBuffer: 200
        delegate: Item {
            id: celula
            required property int index
            required property var modelData
            width: grade.cellWidth; height: grade.cellHeight
            z: GridView.isCurrentItem ? 2 : 1
            CartaoJogo {
                anchors { fill: parent; leftMargin: 14; rightMargin: 14; topMargin: 15; bottomMargin: 15 }
                dado: celula.modelData
                focado: celula.GridView.isCurrentItem && raiz.activeFocus && !raiz.nosFiltros
                onAcionado: {
                    const ja = grade.currentIndex === celula.index
                    raiz.nosFiltros = false
                    raiz.mover(celula.index)
                    if (ja || celula.modelData.acao === "adicionar") raiz.ativar()
                }
            }
        }
        WheelHandler { onWheel: (w) => raiz.mover(grade.currentIndex + (w.angleDelta.y < 0 ? grade.colunas : -grade.colunas)) }
    }
}
