import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Escolha de capa em pé ou de fundo deitado: SteamGridDB, Steam ou um arquivo do computador.
FocusScope {
    id: raiz
    property bool aberto: false
    property string tipo: "capa"          // capa | heroi
    property string nome
    property var aoEscolher: null
    property bool baixando: false
    readonly property bool deitada: tipo === "heroi"
    signal fechar()
    signal pedirTexto(var o)
    signal pedirArquivo(var cb)
    signal pedirChave()
    signal avisar(string t)
    readonly property var itens: [{ acao: "arquivo" }].concat(Capas.resultados)
    readonly property var dicas: [{ b: "a", t: grade.currentIndex ? qsTr("Usar esta") : qsTr("Procurar arquivo") }, { b: "y", t: qsTr("Buscar outro nome") }, { b: "x", t: Capas.temChave ? qsTr("Desconectar SteamGridDB") : qsTr("Conectar SteamGridDB") }, { b: "b", t: qsTr("Voltar") }]
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    function preparar(t, n, cb) { tipo = t; nome = n; aoEscolher = cb; baixando = false; grade.currentIndex = 0; Capas.procurar(n, t) }
    function escolher(i) {
        if (baixando) return
        if (i === 0) { pedirArquivo((c) => { aoEscolher(c); fechar() }); return }
        baixando = true
        Capas.baixar(itens[i].url, tipo)
    }
    function outroNome() {
        pedirTexto({ titulo: qsTr("Nome do jogo para procurar"), texto: nome, aoConcluir: (t) => { nome = t.trim(); grade.currentIndex = 0; Capas.procurar(nome, tipo) } })
    }
    Connections {
        target: Capas
        enabled: raiz.aberto
        function onBaixada(t, arq) {
            raiz.baixando = false
            if (!arq) { raiz.avisar(qsTr("Não foi possível baixar esta imagem.")); return }
            raiz.aoEscolher(arq)
            raiz.fechar()
        }
        function onChaveConferida(ok) { if (ok) Capas.procurar(raiz.nome, raiz.tipo) }
    }
    onItensChanged: if (grade.currentIndex >= itens.length) grade.currentIndex = 0
    Keys.onPressed: (e) => {
        const c = grade.colunas, i = grade.currentIndex, n = itens.length
        if (T.confirma(e.key)) { if (!e.isAutoRepeat) escolher(i) }
        else if (T.busca(e.key)) outroNome()
        else if (T.opcoes(e.key)) { if (Capas.temChave) { Capas.removerChave(); Capas.procurar(nome, tipo) } else pedirChave() }
        else if (T.volta(e.key)) fechar()
        else if (e.key === Qt.Key_Left) { if (i % c > 0) grade.currentIndex = i - 1 }
        else if (e.key === Qt.Key_Right) { if (i % c < c - 1 && i < n - 1) grade.currentIndex = i + 1 }
        else if (e.key === Qt.Key_Up) { if (i >= c) grade.currentIndex = i - c }
        else if (e.key === Qt.Key_Down) { if (Math.floor(i / c) < Math.floor((n - 1) / c)) grade.currentIndex = Math.min(i + c, n - 1) }
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Text { x: Tema.margem; y: 44; text: raiz.deitada ? qsTr("Capa horizontal") : qsTr("Capa vertical"); color: Tema.texto; font { family: Tema.fonte; pixelSize: 42; weight: Font.Bold } }
    Text {
        x: Tema.margem; y: 104; width: 1100; elide: Text.ElideRight; textFormat: Text.PlainText
        text: raiz.baixando ? qsTr("Baixando...") : Capas.ocupado ? qsTr("Procurando artes de \"%1\"...").arg(raiz.nome) : Capas.aviso
            || qsTr("%1 artes para \"%2\"").arg(Capas.resultados.length).arg(raiz.nome) + (Capas.temChave ? "" : "  •  " + qsTr("Conecte o SteamGridDB para ter muito mais opções"))
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
    CampoBusca { anchors { right: parent.right; rightMargin: Tema.margem } y: 54; texto: raiz.nome; dica: qsTr("Nome do jogo"); onAcionado: raiz.outroNome() }
    GridView {
        id: grade
        readonly property int colunas: Math.max(1, Math.floor((width - 2) / (raiz.deitada ? 560 : 250)))
        x: Tema.margem - 14
        anchors { top: parent.top; topMargin: 160; bottom: parent.bottom; bottomMargin: Tema.alturaRodape }
        width: parent.width - 2 * (Tema.margem - 14)
        clip: true
        model: raiz.itens
        cellWidth: Math.floor(width / colunas)
        cellHeight: Math.round((cellWidth - 28) * (raiz.deitada ? 620 / 1920 : 1.5)) + 62
        topMargin: 6; bottomMargin: 12
        interactive: false
        highlightMoveDuration: Tema.suave
        highlightRangeMode: GridView.ApplyRange
        preferredHighlightBegin: 8; preferredHighlightEnd: Math.max(cellHeight, height - 20)
        delegate: Item {
            id: celula
            required property int index
            required property var modelData
            readonly property bool sel: GridView.isCurrentItem && raiz.activeFocus
            width: grade.cellWidth; height: grade.cellHeight
            Item {
                id: quadro
                x: 14; y: 14; width: parent.width - 28; height: parent.height - 62
                Contorno { ativo: celula.sel; raio: Tema.curva(16) }
                Rectangle { anchors.fill: parent; radius: Tema.curva(16); color: Tema.superficieForte; border { width: 2; color: Tema.borda } }
                Glifo { visible: !!celula.modelData.acao; anchors.centerIn: parent; nome: "pasta"; tamanho: 64; cor: Tema.glifo }
                Image {
                    anchors.fill: parent; asynchronous: true
                    readonly property string local: { Imagens.revisao; return celula.modelData.miniatura ? Imagens.pedir(celula.modelData.miniatura) : "" }
                    sourceSize: Tema.nitido(width, height)
                    source: local ? "image://arte/capa/" + Biblioteca.arteDe("", local) + "/" + Math.round(16000 / width) : ""
                }
            }
            Text {
                anchors { left: quadro.left; right: quadro.right; top: quadro.bottom; topMargin: 8 }
                horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; textFormat: Text.PlainText
                text: celula.modelData.acao ? qsTr("Arquivo do computador") : celula.modelData.jogo + "  •  " + celula.modelData.fonte
                color: celula.sel ? Tema.texto : Tema.textoFraco; font { family: Tema.fonte; pixelSize: 17 }
            }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { grade.currentIndex = celula.index; raiz.escolher(celula.index) } }
        }
        WheelHandler { onWheel: (w) => grade.currentIndex = T.limitar(grade.currentIndex + (w.angleDelta.y < 0 ? grade.colunas : -grade.colunas), 0, raiz.itens.length - 1) }
    }
}
