import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    signal subir()
    signal jogar(var item)
    signal detalhes(var item)
    signal opcoes(var item)
    signal irPara(string destino)

    property bool nosBotoes: false
    property int botao: 0
    readonly property var atalhos: [
        { acao: "atalho", id: "biblioteca", nome: qsTr("Biblioteca"), glifo: "biblioteca", descricao: qsTr("Todos os seus jogos, de todas as lojas, em um só lugar.") },
        { acao: "atalho", id: "apps", nome: qsTr("Aplicativos"), glifo: "apps", descricao: qsTr("Navegador, launchers e ferramentas da sua BC-250.") },
        { acao: "atalho", id: "adicionar", nome: qsTr("Adicionar Executável"), glifo: "mais", descricao: qsTr("Coloque qualquer jogo .exe, AppImage, script ou programa Linux na biblioteca.") }
    ]
    // Sem nenhum jogo, o começo é por onde consegui-los.
    readonly property var comeco: (Atualizador.aoVivo ? [{ acao: "atalho", id: "instalar", nome: qsTr("Instalar o CronOS"), glifo: "baixar", descricao: qsTr("Você está testando sem instalar: nada do que fizer agora fica guardado. Se a imagem, o som, o controle e a internet estiverem bem, instale no disco do PC.") }] : []).concat([
        { acao: "atalho", id: "loja", nome: qsTr("Encontre os seus jogos"), glifo: "loja", descricao: qsTr("A sua biblioteca ainda está vazia. Entre na Steam, na Epic ou na GOG, e os jogos que você já tem aparecem aqui.") },
        atalhos[2], atalhos[1]])
    readonly property var itens: { Biblioteca.revisao; const r = Biblioteca.recentes(8); return r.length ? r.concat(atalhos) : comeco }
    readonly property var atual: itens[lista.currentIndex] || atalhos[0]
    readonly property bool jogo: atual.acao === "item"
    readonly property bool aberto: jogo && Executor.atualId === atual.id
    readonly property var dicas: jogo
        ? [{ b: "a", t: nosBotoes && botao === 1 ? qsTr("Detalhes") : aberto ? qsTr("Voltar ao jogo") : qsTr("Jogar") }, { b: "x", t: qsTr("Opções") }, { b: "y", t: qsTr("Buscar") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]
        : [{ b: "a", t: qsTr("Abrir") }, { b: "y", t: qsTr("Buscar") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]

    // Mantém o mesmo cartão selecionado quando a biblioteca muda.
    property string idAtual
    function lembrar() { idAtual = atual.id }
    onItensChanged: Qt.callLater(() => {
        const n = itens.findIndex(i => i.id === idAtual)
        lista.currentIndex = n >= 0 ? n : T.limitar(lista.currentIndex, 0, itens.length - 1)
        lembrar()
    })
    function selecionar(id) { idAtual = id; const n = itens.findIndex(i => i.id === id); if (n >= 0) lista.currentIndex = n }

    function ativar() {
        if (!jogo) irPara(atual.id)
        else if (nosBotoes && botao === 1) detalhes(atual)
        else jogar(atual)
    }

    Keys.onPressed: (e) => {
        const max = nosBotoes ? (jogo ? 1 : 0) : itens.length - 1
        if (e.key === Qt.Key_Left || e.key === Qt.Key_Right) {
            const d = e.key === Qt.Key_Right ? 1 : -1
            if (nosBotoes) botao = T.limitar(botao + d, 0, max)
            else { lista.currentIndex = T.limitar(lista.currentIndex + d, 0, max); lembrar() }
        } else if (e.key === Qt.Key_Up) {
            if (nosBotoes) { nosBotoes = false; subir() } else { nosBotoes = true; botao = 0 }
        } else if (e.key === Qt.Key_Down) nosBotoes = false
        else if (T.confirma(e.key)) ativar()
        else if (T.volta(e.key)) nosBotoes = false
        else if (T.opcoes(e.key)) { if (jogo) opcoes(atual) }
        else if (T.busca(e.key)) irPara("buscar")
        else return
        e.accepted = true
    }

    FundoHeroi {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 600
        arte: raiz.jogo && Tema.ajuste("arteDeFundo", true) ? raiz.atual.arte : ""
    }

    Column {
        x: Tema.margem
        y: 82
        width: 860
        spacing: 20
        Rectangle {
            width: tg.implicitWidth + 32; height: 38; radius: Tema.curva(19)
            color: Tema.superficieForte
            border { width: 2; color: Tema.borda }
            Text {
                id: tg
                anchors.centerIn: parent
                text: raiz.jogo ? raiz.atual.origemNome + "  •  " + (raiz.atual.execucao === "proton" ? "Proton" : qsTr("Nativo")) : qsTr("Atalho")
                color: Tema.textoMedio
                font { family: Tema.fonte; pixelSize: 18; weight: Font.DemiBold }
            }
        }
        Text {
            width: parent.width
            text: raiz.atual.nome.toLocaleUpperCase()
            color: Tema.texto
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            lineHeight: 0.98
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 44
            font { family: Tema.fonte; pixelSize: 68; weight: Font.Bold; letterSpacing: -1 }
        }
        Text {
            width: 640
            visible: text
            text: raiz.atual.descricao || (!raiz.jogo ? "" : raiz.atual.appid || raiz.atual.loja.id ? "" : qsTr("Adicionado por você à biblioteca."))
            color: Tema.textoMedio
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
            lineHeight: 1.25
            font { family: Tema.fonte; pixelSize: 24 }
        }
        Text {
            visible: raiz.jogo
            text: !raiz.jogo ? "" : raiz.aberto ? qsTr("Aberto agora") : raiz.atual.ultimoUso > 0 ? qsTr("Última sessão: %1").arg(Sistema.tempoRelativo(raiz.atual.ultimoUso)) : qsTr("Ainda não jogado")
            color: raiz.aberto ? Tema.verde : Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 21; weight: raiz.aberto ? Font.DemiBold : Font.Normal }
        }
        Row {
            topPadding: 10
            spacing: 18
            Botao {
                principal: true
                glifo: raiz.jogo ? "jogar" : raiz.atual.glifo
                texto: !raiz.jogo ? qsTr("Abrir") : raiz.aberto ? qsTr("Voltar ao jogo") : raiz.atual.ultimoUso > 0 ? qsTr("Continuar") : qsTr("Jogar")
                focado: raiz.activeFocus && raiz.nosBotoes && raiz.botao === 0
                onAcionado: raiz.jogo ? raiz.jogar(raiz.atual) : raiz.irPara(raiz.atual.id)
            }
            Botao {
                visible: raiz.jogo
                glifo: "info"; texto: qsTr("Detalhes")
                focado: raiz.activeFocus && raiz.nosBotoes && raiz.botao === 1
                onAcionado: raiz.detalhes(raiz.atual)
            }
        }
    }

    ListView {
        id: lista
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 46 }
        height: 290
        orientation: ListView.Horizontal
        model: raiz.itens
        spacing: 26
        leftMargin: Tema.margem + 14
        rightMargin: Tema.margem + 14
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: Tema.margem + 14
        preferredHighlightEnd: width - 420
        highlightMoveDuration: Tema.suave
        highlightMoveVelocity: -1
        interactive: false
        delegate: Item {
            id: celula
            required property int index
            required property var modelData
            width: 220; height: lista.height
            z: ListView.isCurrentItem ? 2 : 1
            CartaoInicio {
                anchors.verticalCenter: parent.verticalCenter
                dado: celula.modelData
                focado: celula.ListView.isCurrentItem && raiz.activeFocus && !raiz.nosBotoes
                onAcionado: {
                    const ja = lista.currentIndex === celula.index
                    raiz.nosBotoes = false
                    lista.currentIndex = celula.index
                    raiz.lembrar()
                    if (ja) raiz.ativar()
                }
            }
        }
    }
}
