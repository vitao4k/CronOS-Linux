import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Todos os jogos da conta em uma loja (Steam, Epic, GOG ou RecompLauncher), instalados ou não.
FocusScope {
    id: raiz
    property bool aberto: false
    property var loja: null
    property string busca
    property int filtro: 0
    property bool nosFiltros: false
    signal fechar()
    signal abrirJogo(var j)
    signal opcoes()
    signal pedirBusca()
    readonly property var filtros: [{ id: "todos", nome: qsTr("Todos") }, { id: "instalar", nome: qsTr("Para instalar") }, { id: "instalados", nome: qsTr("Instalados") }]
    readonly property var itens: { if (!loja || !aberto) return []; loja.revisao; return loja.jogos(filtros[filtro].id, busca) }
    readonly property var atual: itens[grade.currentIndex]
    readonly property var dicas: [{ b: "a", t: nosFiltros ? qsTr("Ver jogos") : qsTr("Abrir") }, { b: "x", t: qsTr("Conta") }, { b: "y", t: qsTr("Buscar") }, { b: "b", t: busca ? qsTr("Limpar busca") : qsTr("Voltar") }]
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    function preparar(l) { loja = l; busca = ""; filtro = 0; nosFiltros = false; grade.currentIndex = 0 }
    onItensChanged: if (grade.currentIndex >= itens.length) grade.currentIndex = Math.max(0, itens.length - 1)

    Keys.onPressed: (e) => {
        const c = grade.colunas, i = grade.currentIndex, n = itens.length
        if (T.busca(e.key)) pedirBusca()
        else if (T.opcoes(e.key)) opcoes()
        else if (T.volta(e.key)) { if (busca) busca = ""; else fechar() }
        else if (nosFiltros) {
            if (e.key === Qt.Key_Left) filtro = Math.max(0, filtro - 1)
            else if (e.key === Qt.Key_Right) filtro = Math.min(filtros.length - 1, filtro + 1)
            else if (e.key === Qt.Key_Down || T.confirma(e.key)) nosFiltros = false
        }
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat && atual) abrirJogo(atual) }
        else if (e.key === Qt.Key_Left) { if (i % c > 0) grade.currentIndex = i - 1 }
        else if (e.key === Qt.Key_Right) { if (i % c < c - 1 && i < n - 1) grade.currentIndex = i + 1 }
        else if (e.key === Qt.Key_Up) { if (i < c) nosFiltros = true; else grade.currentIndex = i - c }
        else if (e.key === Qt.Key_Down) { if (Math.floor(i / c) < Math.floor((n - 1) / c)) grade.currentIndex = Math.min(i + c, n - 1) }
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Text {
        x: Tema.margem; y: 44
        text: raiz.loja ? raiz.loja.nome.toLocaleUpperCase() : ""; color: Tema.texto
        font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 }
    }
    Text {
        x: Tema.margem; y: 104; width: 1100; elide: Text.ElideRight; textFormat: Text.PlainText
        text: !raiz.loja ? "" : raiz.loja.erro ? raiz.loja.erro : raiz.loja.ocupada ? qsTr("Atualizando a lista...")
            : (raiz.loja.usuario ? qsTr("Conectado como %1").arg(raiz.loja.usuario) + "  •  " : "") + (raiz.itens.length === 1 ? qsTr("1 jogo") : qsTr("%1 jogos").arg(raiz.itens.length))
        color: raiz.loja && raiz.loja.erro ? Tema.aviso : Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
    CampoBusca {
        anchors { right: parent.right; rightMargin: Tema.margem }
        y: 54
        texto: raiz.busca; dica: qsTr("Buscar nos seus jogos")
        onAcionado: raiz.pedirBusca()
    }
    Row {
        x: Tema.margem; y: 156; spacing: 14
        Repeater {
            model: raiz.filtros
            Chip {
                required property int index
                required property var modelData
                texto: modelData.nome; marcado: index === raiz.filtro
                focado: marcado && raiz.nosFiltros && raiz.activeFocus
                onAcionado: raiz.filtro = index
            }
        }
    }
    Text {
        visible: raiz.itens.length === 0 && raiz.aberto
        anchors.centerIn: parent
        text: raiz.loja && raiz.loja.ocupada ? qsTr("Buscando seus jogos...") : raiz.busca ? qsTr("Nenhum jogo com esse nome.") : raiz.loja === LojaRecomp ? qsTr("Nenhum jogo por aqui.\nO catálogo é baixado quando há internet.") : raiz.loja === ContaSteam && filtro === 0 ? qsTr("Abra o programa da Steam e entre na sua conta.\nSe já entrou e falta algum jogo, aperte X para ler a lista completa.") : qsTr("Nenhum jogo por aqui.")
        horizontalAlignment: Text.AlignHCenter; lineHeight: 1.3
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 28 }
    }
    GridView {
        id: grade
        readonly property int colunas: Math.max(1, Math.floor((width - 2) / (300 * Tema.cartao)))
        x: Tema.margem - 14
        anchors { top: parent.top; topMargin: 220; bottom: parent.bottom; bottomMargin: Tema.alturaRodape }
        width: parent.width - 2 * (Tema.margem - 14)
        clip: true
        model: raiz.itens
        cellWidth: Math.floor(width / colunas)
        cellHeight: Math.round((cellWidth - 28) * 1.6) + 30
        topMargin: 6; bottomMargin: 12
        interactive: false
        highlightMoveDuration: Tema.suave
        highlightRangeMode: GridView.ApplyRange
        preferredHighlightBegin: 8; preferredHighlightEnd: Math.max(cellHeight, height - 20)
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
                onAcionado: { raiz.nosFiltros = false; grade.currentIndex = celula.index; raiz.abrirJogo(celula.modelData) }
            }
        }
        WheelHandler { onWheel: (w) => grade.currentIndex = T.limitar(grade.currentIndex + (w.angleDelta.y < 0 ? grade.colunas : -grade.colunas), 0, raiz.itens.length - 1) }
    }
}
