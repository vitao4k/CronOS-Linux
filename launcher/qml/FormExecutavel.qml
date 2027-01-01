import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Tela para adicionar ou editar um jogo/aplicativo por executável.
FocusScope {
    id: raiz
    property bool aberto: false
    property string idItem
    property string categoria: "jogo"
    property string arquivo
    property string nome
    property string capa
    property string heroi
    property bool tinhaArte: false
    property string argumentos
    property string execucao: "nativo"
    property string versaoProton
    property bool permitir: true
    property bool nomeDigitado: false
    property string retrato          // valores iniciais, para saber se algo mudou
    property int indice: 0
    readonly property var analise: Arquivos.analisar(arquivo)
    readonly property bool app: categoria === "app"

    signal fechar()
    signal pedirArquivo(string filtro, string inicio, var cb)
    signal pedirCapa(string tipo, string nome, var cb)
    signal pedirTexto(var opcoes)
    signal pedirProton(string atual)
    signal confirmarDescarte()
    signal salvo(string id, string nome, bool novo)
    signal avisar(string t)

    readonly property var campos: [
        { id: "arquivo", rotulo: qsTr("Arquivo"), glifo: "pasta" },
        { id: "nome", rotulo: qsTr("Nome"), glifo: "editar" },
        { id: "capa", rotulo: qsTr("Capa vertical (opcional)"), glifo: "imagem" },
        { id: "heroi", rotulo: qsTr("Capa horizontal (opcional)"), glifo: "imagem" },
        { id: "argumentos", rotulo: qsTr("Argumentos (opcional)"), glifo: "terminal" },
        { id: "execucao", rotulo: qsTr("Executar com"), glifo: "jogar" }
    ].filter(c => !(app && (c.id === "capa" || c.id === "heroi")))
     .concat(execucao === "proton" ? [{ id: "versao", rotulo: qsTr("Versão do Proton"), glifo: "camadas" }] : [])
     .concat(analise.valido && analise.semPermissao ? [{ id: "permitir", rotulo: qsTr("Permitir execução"), glifo: "certo" }] : [])
    readonly property int nBotoes: 2
    readonly property int total: campos.length + 1    // a última linha são os botões
    property int botao: 0
    readonly property bool nosBotoes: indice >= campos.length
    readonly property string campo: nosBotoes ? "" : campos[indice].id
    readonly property var dicas: [{ b: "a", t: nosBotoes ? (botao ? qsTr("Cancelar") : qsTr("Salvar")) : campo === "execucao" || campo === "permitir" ? qsTr("Alternar") : campo === "nome" || campo === "argumentos" ? qsTr("Digitar") : campo === "versao" || campo === "capa" || campo === "heroi" ? qsTr("Escolher") : qsTr("Procurar") }]
        .concat((campo === "capa" && capa) || (campo === "heroi" && heroi) ? [{ b: "x", t: qsTr("Remover capa") }] : [], [{ b: "menu", t: qsTr("Salvar") }, { b: "b", t: qsTr("Cancelar") }])

    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    function estado() { return JSON.stringify([arquivo, nome, capa, heroi, argumentos, execucao, versaoProton]) }
    function preparar(item, cat) {
        idItem = item ? item.id : ""
        categoria = item ? item.categoria : cat
        arquivo = item ? item.arquivo : ""; nome = item ? item.nome : ""; capa = item ? item.capa : ""; heroi = item ? item.heroi : ""; tinhaArte = !!(capa || heroi)
        argumentos = item ? item.argumentos : ""; execucao = item ? item.execucao : "nativo"
        versaoProton = item ? item.versaoProton : ""
        nomeDigitado = !!item; permitir = true; indice = 0; botao = 0
        retrato = estado()
    }
    function pastaDe(c) { return c ? Arquivos.pai(c) : "" }
    function cancelar() { estado() === retrato ? fechar() : confirmarDescarte() }

    function acionar() {
        switch (campo) {
        case "arquivo":
            pedirArquivo("executavel", pastaDe(arquivo), (c) => {
                arquivo = c
                const a = Arquivos.analisar(c)
                execucao = a.execucao
                if (!nomeDigitado) nome = a.nome
            }); break
        case "nome":
            pedirTexto({ titulo: app ? qsTr("Nome do aplicativo") : qsTr("Nome do jogo"), texto: nome, maiuscula: true, aoConcluir: (t) => { nome = t.trim().replace(/\s+/g, " "); nomeDigitado = nome !== "" } }); break
        case "capa":
        case "heroi": {
            const qual = campo
            if (!nome) { indice = 1; avisar(qsTr("Escolha o arquivo ou dê um nome primeiro: a busca usa o nome do jogo.")); break }
            pedirCapa(qual, nome, (c) => { if (qual === "capa") capa = c; else heroi = c }); break
        }
        case "argumentos":
            pedirTexto({ titulo: qsTr("Argumentos, ex.: -windowed   ou   MANGOHUD=1 %command% -windowed"), texto: argumentos, aoConcluir: (t) => { argumentos = t.trim() } }); break
        case "execucao": execucao = execucao === "proton" ? "nativo" : "proton"; break
        case "versao": pedirProton(versaoProton); break
        case "permitir": permitir = !permitir; break
        default: botao ? cancelar() : salvar()
        }
    }
    function salvar() {
        if (!analise.valido) { indice = 0; avisar(analise.erro); return }
        if (!nome) { indice = 1; avisar(qsTr("Dê um nome antes de salvar.")); return }
        if (analise.semPermissao && permitir && !Arquivos.permitirExecucao(arquivo)) {
            avisar(qsTr("Não foi possível dar permissão de execução a este arquivo.")); return
        }
        const novo = !idItem
        const id = Biblioteca.salvar({ id: idItem, categoria: categoria, arquivo: arquivo, nome: nome, capa: capa, heroi: heroi, semBusca: tinhaArte && (!capa || !heroi), argumentos: argumentos, execucao: execucao, versaoProton: versaoProton })
        if (!id) { avisar(Biblioteca.erro || qsTr("Não foi possível salvar.")); return }
        fechar()
        salvo(id, nome, novo)
    }

    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Up) indice = T.limitar(indice - 1, 0, total - 1)
        else if (e.key === Qt.Key_Down) indice = T.limitar(indice + 1, 0, total - 1)
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_Right) {
            const dir = e.key === Qt.Key_Right
            if (nosBotoes) botao = dir ? 1 : 0
            else if (campo === "execucao") execucao = dir ? "proton" : "nativo"
            else if (campo === "permitir") permitir = dir
        }
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) acionar() }
        else if (T.menu(e.key)) salvar()
        else if (T.opcoes(e.key)) { if (campo === "capa") capa = ""; else if (campo === "heroi") heroi = "" }
        else if (T.volta(e.key)) cancelar()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }

    Text {
        x: Tema.margem; y: 44
        text: raiz.idItem ? qsTr("Editar") : raiz.app ? qsTr("Adicionar App") : qsTr("Adicionar Executável")
        color: Tema.texto
        font { family: Tema.fonte; pixelSize: 42; weight: Font.Bold }
    }
    Text {
        x: Tema.margem; y: 104
        text: qsTr("Aceita .exe, .sh, AppImage e programas Linux")
        color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }

    Column {
        id: form
        x: Tema.margem; y: 166
        width: raiz.app ? parent.width - 2 * Tema.margem : parent.width - 2 * Tema.margem - 460
        spacing: raiz.campos.length > 6 ? 10 : 14
        readonly property int linhaAltura: Math.min(98, Math.floor((700 - spacing * (raiz.campos.length - 1)) / raiz.campos.length))
        Repeater {
            model: raiz.campos
            Rectangle {
                id: linha
                required property int index
                required property var modelData
                readonly property string qual: modelData.id
                readonly property bool sel: index === raiz.indice
                readonly property string valor: qual === "arquivo" ? raiz.arquivo : qual === "nome" ? raiz.nome : qual === "capa" ? raiz.capa : qual === "heroi" ? raiz.heroi : qual === "argumentos" ? raiz.argumentos : qual === "versao" ? raiz.versaoProton : ""
                readonly property bool problema: qual === "arquivo" && raiz.arquivo && !raiz.analise.valido
                width: form.width; height: form.linhaAltura; radius: Tema.curva(20)
                color: sel ? Tema.linhaAtiva : Tema.painel
                border { width: 2; color: problema ? Tema.perigo : Tema.borda }
                Contorno { raio: Tema.curva(20); ativo: linha.sel }
                Glifo { x: 28; anchors.verticalCenter: parent.verticalCenter; tamanho: 32; nome: linha.modelData.glifo; cor: linha.sel ? Tema.destaque : Tema.textoFraco }
                Text {
                    x: 86; y: linha.temValor ? (linha.height - 60) / 2 : 0
                    height: linha.temValor ? implicitHeight : parent.height
                    verticalAlignment: Text.AlignVCenter
                    text: linha.modelData.rotulo; color: Tema.textoFraco
                    font { family: Tema.fonte; pixelSize: linha.temValor ? 19 : 23 }
                }
                readonly property bool temValor: qual !== "execucao" && qual !== "permitir"
                Text {
                    visible: linha.temValor
                    x: 86; y: (linha.height - 60) / 2 + 28; width: parent.width - 86 - 30
                    textFormat: Text.PlainText
                    text: linha.problema ? raiz.analise.erro
                        : linha.valor || ({ arquivo: qsTr("Escolha o arquivo do jogo"), nome: qsTr("Preenchido ao escolher o arquivo"), capa: qsTr("Automática: procura pelo nome do jogo"), heroi: qsTr("Automática: procura pelo nome do jogo"), argumentos: qsTr("Nenhum"), versao: qsTr("Automático: usa a melhor instalada") })[linha.qual] || ""
                    elide: linha.qual === "arquivo" || linha.qual === "capa" || linha.qual === "heroi" ? Text.ElideMiddle : Text.ElideRight
                    color: linha.problema ? Tema.perigo : linha.valor ? Tema.texto : Tema.textoMudo
                    font { family: Tema.fonte; pixelSize: 24; weight: linha.valor ? Font.Medium : Font.Normal }
                }
                // Escolha Nativo | Proton
                Row {
                    visible: linha.qual === "execucao"
                    anchors { right: parent.right; rightMargin: 26; verticalCenter: parent.verticalCenter }
                    spacing: 12
                    Chip { texto: qsTr("Nativo"); marcado: raiz.execucao === "nativo"; onAcionado: raiz.execucao = "nativo" }
                    Chip { texto: "Proton"; marcado: raiz.execucao === "proton"; onAcionado: raiz.execucao = "proton" }
                }
                Row {
                    visible: linha.qual === "permitir"
                    anchors { right: parent.right; rightMargin: 26; verticalCenter: parent.verticalCenter }
                    spacing: 18
                    Text { text: qsTr("O arquivo ainda não tem permissão para abrir"); color: Tema.aviso; anchors.verticalCenter: parent.verticalCenter; font { family: Tema.fonte; pixelSize: 19 } }
                    Rectangle {
                        width: 72; height: 38; radius: Tema.curva(19); color: raiz.permitir ? Tema.destaque : Tema.trilho
                        Rectangle {
                            width: 30; height: 30; radius: 15; y: 4; color: "#ffffff"
                            x: raiz.permitir ? 38 : 4
                            Behavior on x { NumberAnimation { duration: Tema.rapido } }
                        }
                    }
                }
                MouseArea { anchors.fill: parent; z: -1; onClicked: { raiz.indice = linha.index; raiz.acionar() } }
            }
        }
        Text {
            visible: raiz.analise.valido && ((raiz.analise.tipo === "exe") !== (raiz.execucao === "proton"))
            text: raiz.execucao === "proton" ? qsTr("Este é um programa Linux: normalmente funciona melhor como Nativo.") : qsTr("Arquivos .exe são de Windows e precisam do Proton.")
            color: Tema.aviso
            font { family: Tema.fonte; pixelSize: 20 }
        }
        Row {
            spacing: 18
            topPadding: 6
            Botao { principal: true; glifo: "certo"; texto: qsTr("Salvar"); focado: raiz.nosBotoes && raiz.botao === 0; onAcionado: raiz.salvar() }
            Botao { texto: qsTr("Cancelar"); focado: raiz.nosBotoes && raiz.botao === 1; onAcionado: raiz.cancelar() }
        }
    }

    Column {
        visible: !raiz.app
        anchors { right: parent.right; rightMargin: Tema.margem }
        y: 166
        spacing: 16
        CartaoJogo {
            width: 400; height: 540
            // A mesma arte que será salva
            dado: ({ acao: "item", nome: raiz.nome || qsTr("Novo jogo"), origemNome: qsTr("Executável"), execucao: raiz.execucao,
                     semArte: !(raiz.capa !== "" && Arquivos.existe(raiz.capa)), arte: Biblioteca.arteDe(raiz.nome, raiz.capa) })
        }
        Image {
            width: 400; height: 130
            sourceSize: Tema.nitido(width, height)
            opacity: raiz.heroi ? 1 : 0.45
            // Sem uma própria, o fundo usa a capa vertical desfocada
            source: "image://arte/capa/" + Biblioteca.arteDe(raiz.nome, raiz.heroi !== "" && Arquivos.existe(raiz.heroi) ? raiz.heroi : raiz.capa) + "/40"
        }
        Text {
            width: 400; horizontalAlignment: Text.AlignHCenter
            text: qsTr("Prévia na biblioteca e no início"); color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 19 }
        }
    }
}
