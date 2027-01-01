import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Detalhes de um jogo da Steam, da Epic ou da GOG: instalar, acompanhar, atualizar.
FocusScope {
    id: raiz
    property bool aberto: false
    property string lojaId
    property string jogoId
    readonly property var loja: lojaId === "gog" ? Gog : lojaId === "steam" ? ContaSteam : lojaId === "recomp" ? LojaRecomp : Epic
    readonly property bool steam: lojaId === "steam"     // quem baixa e instala é ela
    readonly property bool recomp: lojaId === "recomp"   // idem
    readonly property int naSteam: { if (!steam || !visible) return -1; ContaSteam.revisao; return ContaSteam.progresso(jogoId) }
    readonly property var jogo: { if (!aberto && !visible) return ({}); loja.revisao; return loja.jogo(jogoId) }
    readonly property var baixando: { Downloads.fila; return jogoId ? Downloads.item(lojaId, jogoId) : ({}) }
    readonly property bool naFila: !!baixando.chave && !baixando.externo
    property string plataforma: "windows"
    property string pasta
    property var detalhes: null
    property int indice: 0
    signal fechar()
    signal jogar(string itemId)
    signal verNaSteam(string id)
    signal instalarNaSteam(string id)
    signal instalarNoRecomp(string id)
    signal pedirPasta(string atual)
    signal pedirOpcoes(var jogo)
    signal avisar(string t, bool erro)
    readonly property var dicas: [{ b: "a", t: qsTr("Selecionar") }].concat(jogo.instalado ? [{ b: "x", t: qsTr("Opções") }] : [], [{ b: "b", t: qsTr("Voltar") }])
    readonly property double livre: { Downloads.fila; return pasta ? Downloads.livre(pasta) : 0 }
    readonly property bool cabe: !detalhes || !detalhes.disco || livre <= 0 || livre > detalhes.disco * 1.02

    readonly property var linhas: {
        if (jogo.instalado || naFila || jogo.impedimento || steam || recomp) return []
        const l = []
        if (jogo.nativo) l.push({ id: "versao", nome: qsTr("Versão"), valor: plataforma === "linux" ? qsTr("Linux (nativa)") : qsTr("Windows (Proton)") })
        l.push({ id: "pasta", nome: qsTr("Instalar em"), valor: pasta })
        return l
    }
    readonly property var botoes: {
        if (naFila) {
            const e = baixando.estado
            return [e === "baixando" || e === "fila" || e === "jogo" ? { id: "pausar", nome: qsTr("Pausar"), glifo: "pausa" } : { id: "retomar", nome: qsTr("Continuar"), glifo: "baixar", principal: true },
                    { id: "cancelar", nome: qsTr("Cancelar"), glifo: "lixeira", perigo: true }]
        }
        if (naSteam >= 0 && !jogo.instalado || steam && !Steam.instalada) return Steam.instalada ? [{ id: "ver", nome: qsTr("Ver na Steam"), glifo: "marca-steam", principal: true }] : []
        if (jogo.instalado) return (jogo.atualizar ? [{ id: "atualizar", nome: qsTr("Atualizar"), glifo: "atualizar", principal: true }] : [])
            .concat([{ id: "jogar", nome: qsTr("Jogar"), glifo: "jogar", principal: !jogo.atualizar }])
        if (jogo.impedimento) return []
        return [{ id: "instalar", nome: qsTr("Instalar"), glifo: "baixar", principal: true }]
    }
    readonly property int total: linhas.length + (botoes.length ? 1 : 0)
    property int botao: 0
    onBotoesChanged: botao = Math.min(botao, Math.max(0, botoes.length - 1))
    // Até alguém mexer no direcional, o foco fica no botão principal, mesmo que apareçam linhas acima.
    property bool intocado: true
    onTotalChanged: indice = intocado ? Math.max(0, total - 1) : Math.min(indice, Math.max(0, total - 1))

    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    function preparar(l, id) {
        lojaId = l; jogoId = id; detalhes = null; botao = 0
        const j = loja.jogo(id)
        plataforma = j.instalado ? j.plataforma : j.nativo ? "linux" : "windows"
        pasta = Downloads.pastaPadrao()
        intocado = true; indice = Math.max(0, total - 1)
        consultar()
    }
    function consultar() { detalhes = null; if (!jogo.instalado && !jogo.impedimento) loja.detalhar(jogoId, plataforma) }
    Connections {
        target: raiz.loja
        function onDetalhesProntos(id, d) { if (id === raiz.jogoId) raiz.detalhes = d }
    }
    function tamanho(b) { return !b ? "—" : b >= 1e9 ? (b / 1e9).toFixed(1).replace(".", ",") + " GB" : Math.max(1, Math.round(b / 1e6)) + " MB" }
    function acionar() {
        if (indice < linhas.length) {
            if (linhas[indice].id === "versao") { plataforma = plataforma === "linux" ? "windows" : "linux"; consultar() }
            else pedirPasta(pasta)
            return
        }
        const b = botoes[botao]
        if (!b) return
        if (b.id === "jogar") jogar(jogo.itemId)
        else if (b.id === "ver" || steam && b.id === "atualizar") verNaSteam(jogoId)
        else if (steam) instalarNaSteam(jogoId)
        else if (recomp) instalarNoRecomp(jogoId)
        else if (b.id === "pausar") Downloads.pausar(baixando.chave)
        else if (b.id === "retomar") Downloads.retomar(baixando.chave)
        else if (b.id === "cancelar") Downloads.cancelar(baixando.chave)
        else {
            if (b.id === "instalar" && !cabe) { avisar(qsTr("Não cabe neste disco: faltam %1.").arg(tamanho(detalhes.disco - livre)), true); return }
            const erro = Downloads.adicionar(lojaId, jogoId, b.id, pasta, jogo.instalado ? jogo.plataforma : plataforma, detalhes && detalhes.baixar ? detalhes.baixar : 0)
            avisar(erro || qsTr("%1 entrou na fila de downloads.").arg(jogo.nome), !!erro)
        }
    }
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Up || e.key === Qt.Key_Down) intocado = false
        if (e.key === Qt.Key_Up) indice = T.limitar(indice - 1, 0, Math.max(0, total - 1))
        else if (e.key === Qt.Key_Down) indice = T.limitar(indice + 1, 0, Math.max(0, total - 1))
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_Right) {
            if (indice >= linhas.length) botao = T.limitar(botao + (e.key === Qt.Key_Right ? 1 : -1), 0, Math.max(0, botoes.length - 1))
            else if (linhas[indice].id === "versao") acionar()
        }
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) acionar() }
        else if (T.opcoes(e.key)) { if (jogo.instalado) pedirOpcoes(jogo) }
        else if (T.volta(e.key)) fechar()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.veu }
    MouseArea { anchors.fill: parent; onClicked: raiz.fechar() }
    Rectangle {
        anchors.centerIn: parent
        width: 1320; height: 720; radius: Tema.curva(28)
        color: Tema.painel
        border { width: 2; color: Tema.borda }
        MouseArea { anchors.fill: parent }
        Image {
            id: arte
            x: 44; y: 44; width: 420; height: 632
            asynchronous: true
            sourceSize: Tema.nitido(width, height)
            source: { Imagens.revisao; return raiz.visible && raiz.jogo.nome ? "image://arte/capa/" + Imagens.arteDe(raiz.jogo.nome, [raiz.jogo.capaUrl || ""].concat(raiz.jogo.capas || [], [raiz.jogo.heroiUrl || ""])) + "/50" : "" }
        }
        Column {
            anchors { left: arte.right; leftMargin: 48; right: parent.right; rightMargin: 48; top: parent.top; topMargin: 44 }
            id: col
            spacing: 16
            Text {
                width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText
                text: raiz.jogo.nome || ""; color: Tema.texto
                font { family: Tema.fonte; pixelSize: 44; weight: Font.Bold }
            }
            Text {
                width: parent.width; elide: Text.ElideRight
                text: raiz.loja.nome + (raiz.recomp && LojaRecomp.sobre(raiz.jogoId) ? "  •  " + LojaRecomp.sobre(raiz.jogoId) : "") + (raiz.jogo.nuvem ? "  •  " + qsTr("Saves na nuvem") : "") + (raiz.jogo.nativo ? "  •  " + qsTr("Tem versão para Linux") : ""); color: Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 22 }
            }
            Text {
                visible: !!raiz.jogo.impedimento; width: parent.width; wrapMode: Text.WordWrap
                text: raiz.jogo.impedimento || ""; color: Tema.aviso; lineHeight: 1.2
                font { family: Tema.fonte; pixelSize: 24 }
            }
            Text {
                visible: !raiz.jogo.instalado && !raiz.naFila && !raiz.jogo.impedimento && raiz.naSteam < 0
                width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.25
                text: raiz.recomp ? qsTr("O RecompLauncher abre e pergunta se você quer instalar. Muitos destes jogos pedem o arquivo do jogo original, tirado da sua cópia. Depois disso, o jogo aparece aqui e abre direto pelo launcher.") + (raiz.jogo.nativo ? "" : "\n\n" + qsTr("Só tem versão para Windows: ligue o Proton nas configurações do RecompLauncher."))
                    : raiz.steam ? (Steam.instalada ? qsTr("O download é feito pela Steam: ela abre, mostra o tamanho e pergunta em qual disco instalar. Depois disso, o jogo aparece aqui e abre direto pelo launcher.") : qsTr("Para instalar e jogar, é preciso ter o programa da Steam neste computador."))
                    : !raiz.detalhes ? qsTr("Consultando o tamanho...") : raiz.detalhes.erro ? raiz.detalhes.erro
                    : !raiz.detalhes.baixar && !raiz.detalhes.disco ? qsTr("A loja não informou o tamanho.")
                    : qsTr("Download de %1. Ocupa %2 no disco.").arg(raiz.tamanho(raiz.detalhes.baixar)).arg(raiz.tamanho(raiz.detalhes.disco))
                color: raiz.detalhes && raiz.detalhes.erro ? Tema.aviso : Tema.textoMedio
                font { family: Tema.fonte; pixelSize: 24 }
            }
            Text {
                visible: !!raiz.jogo.instalado && !raiz.naFila && !raiz.recomp
                width: parent.width; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText
                text: (raiz.jogo.atualizar ? qsTr("Há uma atualização disponível.") + "\n" : "") + qsTr("Instalado em %1").arg(raiz.jogo.pasta || "") + (raiz.jogo.tamanho ? "  (" + raiz.tamanho(raiz.jogo.tamanho) + ")" : "")
                color: Tema.textoMedio; lineHeight: 1.25
                font { family: Tema.fonte; pixelSize: 22 }
            }
            // Progresso
            Column {
                visible: raiz.naFila || raiz.naSteam >= 0; width: parent.width; spacing: 12; topPadding: 10
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: raiz.naSteam >= 0 ? (raiz.baixando.externo ? qsTr("Pela Steam: %1").arg(Tema.textoDownload(raiz.baixando)) : qsTr("Baixando pela Steam: %1%").arg(raiz.naSteam)) : Tema.textoDownload(raiz.baixando); color: raiz.baixando.estado === "erro" ? Tema.perigo : Tema.texto
                    font { family: Tema.fonte; pixelSize: 24; weight: Font.Medium }
                }
                Rectangle {
                    width: parent.width; height: 14; radius: 7; color: Tema.trilho
                    Rectangle { width: Math.max(parent.height, parent.width * (raiz.naSteam >= 0 ? raiz.naSteam : raiz.baixando.pct || 0) / 100); height: parent.height; radius: 7; color: Tema.destaque; Behavior on width { NumberAnimation { duration: 400 } } }
                }
            }
            Item { width: 1; height: 2 }
            Repeater {
                model: raiz.linhas
                Rectangle {
                    id: linha
                    required property int index
                    required property var modelData
                    readonly property bool sel: index === raiz.indice && raiz.activeFocus
                    width: col.width; height: 92; radius: Tema.curva(20)
                    color: sel ? Tema.linhaAtiva : Tema.linha
                    border { width: 2; color: modelData.id === "pasta" && !raiz.cabe ? Tema.perigo : Tema.borda }
                    Contorno { raio: Tema.curva(20); ativo: linha.sel }
                    Glifo { x: 26; anchors.verticalCenter: parent.verticalCenter; tamanho: 32; nome: linha.modelData.id === "pasta" ? "disco" : "janela"; cor: linha.sel ? Tema.destaque : Tema.textoFraco }
                    Text { x: 82; y: 16; text: linha.modelData.nome; color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 19 } }
                    Text {
                        x: 82; y: 44; width: parent.width - 82 - 260; elide: Text.ElideMiddle; textFormat: Text.PlainText
                        text: linha.modelData.valor; color: Tema.texto; font { family: Tema.fonte; pixelSize: 24; weight: Font.Medium }
                    }
                    Text {
                        visible: linha.modelData.id === "pasta" && raiz.livre > 0
                        anchors { right: parent.right; rightMargin: 26; verticalCenter: parent.verticalCenter }
                        text: qsTr("%1 livres").arg(raiz.tamanho(raiz.livre)); color: raiz.cabe ? Tema.textoFraco : Tema.perigo
                        font { family: Tema.fonte; pixelSize: 20 }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { raiz.indice = linha.index; raiz.acionar() } }
                }
            }
        }
        Row {
            anchors { left: arte.right; leftMargin: 48; bottom: parent.bottom; bottomMargin: 48 }
            spacing: 18
            Repeater {
                model: raiz.botoes
                Botao {
                    required property int index
                    required property var modelData
                    principal: !!modelData.principal; perigo: !!modelData.perigo; glifo: modelData.glifo; texto: modelData.nome
                    focado: raiz.activeFocus && raiz.indice >= raiz.linhas.length && raiz.botao === index
                    onAcionado: { raiz.indice = raiz.linhas.length; raiz.botao = index; raiz.acionar() }
                }
            }
        }
    }
}
