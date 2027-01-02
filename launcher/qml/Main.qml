import QtQuick
import QtQuick.Window
import CronOS.Nucleo

Window {
    id: janela
    property bool emJanela: false
    property int larguraInicial: 1600
    property int alturaInicial: 900
    readonly property alias gerente: sessao
    width: Janelas.semBorda ? Screen.width : larguraInicial
    height: Janelas.semBorda ? Screen.height : alturaInicial
    flags: Janelas.semBorda ? Qt.Window | Qt.FramelessWindowHint : Qt.Window
    visibility: emJanela || Janelas.semBorda ? Window.Windowed : Window.FullScreen
    visible: true
    title: Sistema.nome
    color: Tema.fundo
    onClosing: (e) => { e.accepted = !Executor.ativo; if (Executor.ativo) sessao.aviso(qsTr("Feche o jogo antes de sair.")); else Qt.quit() }

    // A última medida boa vale também para o Painel Rápido, quando esta janela está escondida.
    onWidthChanged: medir()
    onHeightChanged: medir()
    Component.onCompleted: medir()
    function medir() {
        if (width < 100 || height < 100) return
        Tema.escala = Math.min(width / 1920, height / 1080)
        Tema.densidade = Screen.devicePixelRatio
    }

    Loader {
        id: interfaceCompleta
        anchors.fill: parent
        focus: true
        active: !Janelas.escondido
        // O Loader impõe o tamanho dele ao primeiro item. A interface se mede sozinha (ver App.qml), então fica dentro de outro.
        sourceComponent: Item { App { sessao: janela.gerente } }
    }

    Loader {
        id: abertura
        anchors.fill: parent
        z: 10
        active: Sistema.console && Sistema.primeiraVez && Ajustes.valor("abertura", true)
        sourceComponent: Abertura { onTerminou: abertura.active = false }
    }

    // Decide quem está na frente: launcher, jogo ou Painel Rápido.
    QtObject {
        id: sessao
        property bool segundoPlano: false    // o usuário voltou ao launcher com o jogo aberto
        property bool jogoVisto: false       // o jogo já apareceu na tela alguma vez
        property bool sairDepois: false
        property int aba: 0                  // ao voltar do jogo, reabre na mesma aba
        property var falha: null
        property var proximo: null
        property var conflito: null          // saves diferentes na nuvem e aqui: o usuário escolhe
        property var jaAvisados: ({})        // jogos com versão nova que já foram avisados
        property string oferecida: ""       // a versão do launcher que já foi oferecida
        property var pendentes: ({})         // valores mudados em Desempenho e ainda não aplicados
        property var contexto: null          // { tipo: jogo | app, item }: do que o Painel Rápido está falando
        property var appNaFrente: ({})
        readonly property bool painel: carregador.active
        signal aviso(string t)
        signal erro(string t)
        signal abrirJogo(var item)
        signal abrirEnergia()

        function abrir(item) {
            segundoPlano = false
            jogoVisto = false
            const erro = Executor.abrir(item)
            if (!erro) fecharParaOJogo(item)
            return erro
        }
        // ---- Ao abrir um jogo, os outros programas fecham ----
        // Como ao clicar no X: quem tiver algo por salvar pergunta, e não é derrubado.
        property var fechando: []
        function ficam() { return Ajustes.valor("manterNoJogo", []) }
        function ficaNoJogo(id) { return ficam().some(a => a.id === id) }
        function mudarFicaNoJogo(a) {
            const l = ficam().filter(x => x.id !== a.id)
            Ajustes.definir("manterNoJogo", l.length < ficam().length ? l : l.concat([{ id: a.id, nome: a.nome, classes: a.classes || [] }]))
        }
        function fecharParaOJogo(item) {
            if (!Ajustes.valor("fecharProgramas", true)) return
            fecharFlutuante()
            if (Site.aberto) Site.fechar()
            const daSteam = item.origem === "steam", baixando = Steam.aberta && !Ajustes.valor("pausarDownloads", true) && ContaSteam.baixandoAlgo()
            const fica = (a) => a.id === "steam" ? daSteam || baixando : a.id === "recomplauncher" ? item.origem === "recomp" : ficaNoJogo(a.id)
            const abertos = Aplicativos.abertos, poupar = abertos.filter(fica)
            fechando = abertos.filter(a => !fica(a) && a.id !== "steam")
            if (Steam.aberta && !daSteam && !baixando) { Despedida.cancelar(); marcarTemporaria("steam", false); Executor.fecharSteam() }
            Janelas.fecharOutras(poupar.reduce((l, a) => l.concat(Aplicativos.pids(a.id)), Executor.pids()),
                                 ficam().concat(poupar).reduce((l, a) => l.concat(a.classes || []), Steam.aberta ? ["steam", "steamwebhelper"] : []))
            for (const a of fechando) marcarTemporaria(a.id, false)
            insistir.restart()
        }
        // Fecha tudo que não é o launcher: jogo, programas, sites e a Steam.
        function fecharTudo() {
            fecharFlutuante()
            if (Site.aberto) Site.fechar()
            if (Executor.ativo) Executor.fechar()
            Despedida.cancelar()
            temporarias = ({})
            Aplicativos.fecharTudo()
            if (Steam.aberta) Executor.fecharSteam()
            Janelas.fecharJanelas()
        }
        function voltarAoJogo() {
            fecharPainel()
            segundoPlano = false
            // Ainda abrindo e sem janela: a tela "Abrindo" continua até ele aparecer.
            if (!jogoVisto && Executor.estado !== "rodando") return
            Janelas.recuar(Aplicativos.abertos.reduce((l, a) => l.concat(Aplicativos.pids(a.id)), []))
            sumir()
            if (!Janelas.gamescope) Janelas.trazer(Executor.pids())
        }
        // ---- Aplicativos: o launcher continua aberto atrás deles ----
        function abrirApp(a) {
            if (a.id === "steam" || a.acao === "steam") { abrirSteam("", false); return "" }
            if (Aplicativos.aberto(a.id) && Janelas.trazer(Aplicativos.pids(a.id), a.classes || [])) return ""
            return Aplicativos.abrir(a)
        }
        // Com um pedido (instalar, desinstalar), abre em cima do launcher e B fecha. Ele mesmo avisa se houver algo baixando.
        function abrirRecomp(a, temporario) {
            if (temporario) marcarTemporaria(a.id, true)
            if (!Aplicativos.aberto(a.id)) return Aplicativos.abrir(a)
            Aplicativos.mandar(a)
            Janelas.trazer(Aplicativos.pids(a.id), a.classes)
            return ""
        }
        function irParaApp(id) {
            fecharPainel()
            // A Steam pode estar aberta sem janela nenhuma; aí ela mesma mostra a principal.
            if (id === "steam") { abrirSteam("", false); return }
            const a = Aplicativos.abertos.find(x => x.id === id) || (contexto && contexto.item.id === id ? contexto.item : null)
            Janelas.trazer(Aplicativos.pids(id), a && a.classes || [])
        }
        function minimizarApp(a) { Janelas.minimizar(Aplicativos.pids(a.id), a.classes || []); Janelas.mostrarLauncher() }
        function fecharApp(a) {
            marcarTemporaria(a.id, false)
            if (Aplicativos.aberto(a.id)) Aplicativos.fechar(a.id)
            else if (a.classes && a.classes.length) Janelas.fecharJanelas(a.classes)
        }
        // De quem é a janela da frente. Sem o KDE, no Wayland não dá para saber: vale o último programa aberto.
        function donoDaFrente() {
            const p = Janelas.naFrente()
            const a = Aplicativos.donoDaJanela(p, Janelas.classes())
            return a.id ? a : Janelas.cego && !p && !Janelas.launcherAtivo && !Executor.ativo ? Aplicativos.maisNovo() : ({})
        }

        // ---- Janelas temporárias: B ou Esc fecham, e nada fica em segundo plano ----
        property var temporarias: ({})                  // id do programa -> true
        property real instalando: 0
        readonly property bool temporariaNaFrente: !Janelas.launcherAtivo && !!appNaFrente.id && !!temporarias[appNaFrente.id]
        readonly property bool janelaWeb: Entrada.loja !== "" || Site.aberto
        readonly property bool tecladoWeb: janelaWeb && (Entrada.teclado || Site.teclado)      // o teclado dentro da janela de login ou de sites
        // A janela da frente não é a do próprio programa: pode ser um jogo aberto por dentro dele, que precisa do controle.
        property bool janelaAlheia: false
        readonly property bool comoMouse: !Janelas.launcherAtivo && !painel && (janelaWeb || Aplicativos.usaMouse(appNaFrente) && !(janelaAlheia && appNaFrente.id === "recomplauncher"))
        function marcarTemporaria(id, sim) { const t = Object.assign({}, temporarias); if (sim) t[id] = true; else delete t[id]; temporarias = t }
        function abrirSteam(url, instalar) {
            instalando = instalar ? Date.now() : 0
            Despedida.cancelar()
            marcarTemporaria("steam", true)
            Executor.abrirSteam(url)
            chamarSteam.vezes = 0
            chamarSteam.restart()
            steamEmJanela.vezes = 0
            steamEmJanela.restart()
        }
        function abrirSite(url) { Site.abrir(url, !!Ajustes.valor("lembrarSites", false)) }
        function fecharTemporaria() {
            const id = appNaFrente.id
            if (!temporariaNaFrente) return
            if (flutuante.teclado) { fecharFlutuante(); return }
            const pids = Aplicativos.pids(id)
            if (id === "recomplauncher") { Janelas.fecharJanelas(appNaFrente.classes); return }
            marcarTemporaria(id, false)
            appNaFrente = ({})
            if (id === "steam") {
                const r = Despedida.largar(Date.now() - instalando < 60000)
                Janelas.minimizar(pids)
                aviso(r === "fechou" ? qsTr("Steam fechada.") : r === "jogo" ? qsTr("A Steam fecha sozinha quando o jogo terminar.")
                    : r === "baixando" ? qsTr("A Steam continua baixando e fecha sozinha ao terminar.") : qsTr("Fechando a Steam..."))
            } else Aplicativos.fechar(id)
            Janelas.mostrarLauncher()
        }

        // Segurar B em um programa. Pede com educação, como o X da janela: se houver algo por salvar, ele pergunta e continua aberto.
        function fecharDaFrente() {
            const a = appNaFrente
            if (!a.id || Janelas.launcherAtivo) return
            fecharFlutuante()
            const pids = Aplicativos.pids(a.id)
            if (a.id === "steam" || !Janelas.fecharDe(pids, a.classes || [])) { fecharApp(a); Janelas.mostrarLauncher(); return }
            fechandoUm = a
            umFechou.vezes = 0
            umFechou.restart()
        }
        property var fechandoUm: null

        // ---- Teclado e dicas por cima de outros programas ----
        function abrirTeclado() { dica.sumir(); flutuante.active = true }
        function fecharFlutuante() {
            if (!flutuante.active) return
            Janelas.fecharPorCima(flutuante.item)
            flutuante.active = false
        }
        onComoMouseChanged: {
            if (!comoMouse) { fecharFlutuante(); return }
            Janelas.prepararMouse()
            Janelas.centrarPonteiro()
            centrar.vezes = 0
            centrar.restart()
        }
        function voltarDoPainel() {
            const c = contexto
            if (c && c.tipo === "jogo") voltarAoJogo()
            else if (c && !Janelas.gamescope) irParaApp(c.item.id)
            else fecharPainel()
        }
        function irParaInicio() {
            segundoPlano = Executor.ativo
            // Os programas ficam sempre por cima: para ver o início, eles são minimizados, e continuam abertos.
            for (const a of Aplicativos.abertos) Janelas.minimizar(Aplicativos.pids(a.id), a.classes || [])
            if (Executor.ativo) Janelas.soltar(Executor.pids())
            Janelas.mostrarLauncher()
            fecharPainel()
        }
        function abrirPainel() { carregador.active = true }
        function fecharPainel() {
            if (!carregador.active) return
            Janelas.fecharPainel(carregador.item)
            carregador.active = false
        }
        function sumir() {
            if (Executor.ativo) Janelas.soltar(Executor.pids())
            jogoVisto = true
            segundoPlano = false
            Janelas.esconderLauncher()
            limpeza.restart()
        }
        // Botão central do controle. Com a Steam aberta, o toque rápido é dela; segurar é nosso.
        function guia(longo) {
            if (painel) { voltarDoPainel(); return }
            if (Entrada.loja !== "" || Site.aberto) return  // login ou site aberto: B fecha
            // Antes de fechar a dica: ao sumir, ela passa um instante como a janela da frente.
            const dono = donoDaFrente()
            fecharFlutuante()
            const naFrente = Janelas.launcherAtivo
            if (naFrente) { if (longo) abrirEnergia(); else if (Executor.ativo && segundoPlano) voltarAoJogo(); return }
            if (!longo && Steam.aberta) return
            const app = dono.id ? dono : donoDaFrente()
            contexto = app.id ? { tipo: "app", item: app } : Executor.ativo ? { tipo: "jogo", item: Executor.atual } : null
            if (contexto) abrirPainel()
            else Janelas.mostrarLauncher()
        }
    }
    // Alguns programas continuam na bandeja depois de perder a janela. Os que ainda têm uma estão perguntando algo: ficam.
    Timer {
        id: insistir
        interval: 4000
        onTriggered: { for (const a of sessao.fechando) if (Aplicativos.aberto(a.id) && !Janelas.temJanela(Aplicativos.pids(a.id), a.classes || [])) Aplicativos.fechar(a.id); sessao.fechando = [] }
    }
    Timer {
        id: umFechou
        property int vezes: 0
        interval: 250; repeat: true
        onTriggered: {
            const a = sessao.fechandoUm
            if (!a || ++vezes > 12) { stop(); return }        // continua aberto: está perguntando algo, e a pergunta fica na tela
            if (Janelas.temJanela(Aplicativos.pids(a.id), a.classes || [])) return
            stop()
            sessao.marcarTemporaria(a.id, false)
            if (Aplicativos.aberto(a.id)) Aplicativos.fechar(a.id)      // sem janela, não fica para trás
            sessao.aviso(qsTr("%1 fechado.").arg(a.nome))
            Janelas.mostrarLauncher()
        }
    }
    // ---- Otimização durante o jogo ----
    // Só com o jogo na tela. Quem sai dele para usar outra coisa encontra tudo funcionando.
    property bool outroNaFrente: false
    readonly property bool jogoNaTela: Executor.estado === "rodando" && Janelas.escondido && !sessao.painel && !outroNaFrente
    onJogoNaTelaChanged: { Otimizacao.situacao(Executor.ativo, jogoNaTela); Enxuto.situacao(jogoNaTela, !!Ajustes.valor("enxuto", true)) }
    Connections { target: Executor; function onMudou() { Otimizacao.situacao(Executor.ativo, janela.jogoNaTela) } function onJogoExterno() { sessao.fecharParaOJogo({ origem: "steam" }) } }
    Connections {
        target: Janelas
        function onFrenteMudou() { const p = Janelas.naFrente(); janela.outroNaFrente = Executor.ativo && p > 0 && !Executor.pids().includes(p) }
    }
    Connections {
        target: Controle
        function onGuia(longo) { sessao.guia(longo) }
        function onFecharPedido() { if (sessao.temporariaNaFrente) sessao.fecharTemporaria(); else sessao.fecharDaFrente() }
        function onTecladoPedido() { if (!sessao.janelaWeb) sessao.abrirTeclado() }
    }
    Connections {
        target: Site
        // O navegador comum só entra em cena quando falta o módulo que abre sites aqui dentro.
        function onSemNavegador(url) {
            const nav = Aplicativos.lista("").find(a => a.navegador)
            if (!nav) { sessao.erro(qsTr("Nenhum navegador encontrado. Instale o Firefox para abrir esta página.")); return }
            const jaAberto = Aplicativos.aberto(nav.id)
            const e = Aplicativos.abrirEndereco(nav, url)
            if (e) { sessao.erro(e); return }
            if (jaAberto) Janelas.trazer(Aplicativos.pids(nav.id)); else sessao.marcarTemporaria(nav.id, true)
        }
        function onFalhou(t) { sessao.erro(t) }
        function onFechou() { if (!Janelas.escondido) Janelas.mostrarLauncher() }
    }
    Connections {
        target: Steam
        function onAbertaMudou() { if (!Steam.aberta) sessao.marcarTemporaria("steam", false) }
    }
    // A Steam demora para abrir e, às vezes, a janela dela nasce atrás do launcher.
    Timer {
        id: chamarSteam
        property int vezes: 0
        interval: 1500; repeat: true
        onTriggered: if (++vezes > 24 || !Janelas.launcherAtivo || !sessao.temporarias.steam || (Steam.aberta && Janelas.trazer(Aplicativos.pids("steam")))) stop()
    }
    // A Steam guarda como foi usada da última vez, e pode insistir na tela cheia dela. Aqui ela é sempre uma janela.
    Timer {
        id: steamEmJanela
        property int vezes: 0
        interval: 3000; repeat: true
        // Ela pode ainda não atender no primeiro pedido. Depois de um minuto, quem abriu o Big Picture foi a pessoa.
        onTriggered: if (++vezes > 20 || !sessao.temporarias.steam) stop(); else if (Janelas.temTitulo("Big Picture")) Executor.sairDoBigPicture()
    }
    Connections {
        target: Janelas
        function onAtalho() { sessao.guia(!Janelas.launcherAtivo) }
        function onEscapou() { sessao.fecharTemporaria() }
    }
    Connections {
        target: Executor
        function onRetomado() { sessao.sumir() }
        function onTerminou(item, segundos, motivo) {
            sessao.fecharPainel()
            sessao.segundoPlano = false
            sessao.jogoVisto = false
            if (sessao.sairDepois) { Qt.quit(); return }
            if (motivo === "erro") sessao.falha = item
            if (motivo === "saves") sessao.conflito = item
            Janelas.mostrarLauncher()
            if (sessao.proximo) {
                const p = sessao.proximo
                sessao.proximo = null
                sessao.abrirJogo(p)
            }
        }
    }

    // O jogo tomou a frente: espera firmar e tira o launcher da memória.
    Timer {
        interval: 2500
        running: Executor.estado === "rodando" && janela.visible && !Janelas.launcherAtivo && !sessao.painel && !sessao.segundoPlano
        repeat: true
        // Quem está na frente pode ser um aplicativo aberto antes: aí ainda não é a vez do jogo.
        onTriggered: if (!Aplicativos.dono(Janelas.naFrente()).id) sessao.sumir()
    }
    Timer { id: limpeza; interval: 1200; onTriggered: { gc(); Janelas.liberarMemoria() } }
    // Rede de segurança: jogo aberto, mas sem nenhuma janela por vários segundos.
    Timer {
        property int vezes: 0
        interval: 2000; repeat: true
        running: Janelas.gamescope && Janelas.escondido
        onRunningChanged: vezes = 0
        onTriggered: {
            vezes = Janelas.telaVazia() ? vezes + 1 : 0
            if (vezes >= 4) { sessao.jogoVisto = false; Janelas.mostrarLauncher() }
        }
    }
    Binding {
        target: Controle; property: "exclusivo"
        value: sessao.comoMouse && !sessao.janelaAlheia     // a Steam, o RecompLauncher e outros também leem o controle: cada botão faria duas coisas
            || Executor.ativo && (sessao.painel || (Janelas.launcherAtivo && (sessao.jogoVisto || sessao.segundoPlano)))
    }

    // Controle como mouse: no login das lojas e em aplicativos que não entendem controle.
    Timer {
        id: olhar
        property string visto
        interval: 900; repeat: true; triggeredOnStart: true
        running: !Janelas.launcherAtivo && !sessao.painel
        onRunningChanged: { visto = ""; if (!running) sessao.appNaFrente = ({}) }
        readonly property string deQuem: sessao.appNaFrente.id || ""
        onDeQuemChanged: if (!deQuem) Janelas.esticar(true)
        onTriggered: {
            const classes = Janelas.classes(), k = Janelas.naFrente() + " " + classes.join(" ") + (Janelas.cego ? " " + Aplicativos.abertos.length : "")
            if (k === visto) return
            const a = sessao.donoDaFrente()
            // Um programa recém-aberto pode ainda não ter sido reconhecido: olha de novo.
            visto = a.id ? k : ""
            // Um menu ou uma caixa do próprio programa às vezes não diz de quem é: continua valendo o que estava na frente.
            if (!a.id && !Executor.ativo && sessao.appNaFrente.id && (Aplicativos.revisao, Aplicativos.aberto(sessao.appNaFrente.id))) return
            sessao.janelaAlheia = !sessao.janelaWeb && classes.length > 0 && a.id !== "steam" && (a.classes || []).length > 0 && !classes.some(c => a.classes.includes(c))
            if (a.id !== sessao.appNaFrente.id) sessao.appNaFrente = a
            // Um jogo aberto por dentro da Steam é filho dela, mas não é a janela dela.
            if (a.id && (a.id !== "steam" || classes.includes("steam"))) Janelas.emJanela()
        }
    }
    // A janela nova pode levar um tempo para aparecer e puxar o ponteiro para o canto. Só mexe se ele estiver lá.
    Timer { id: centrar; property int vezes: 0; interval: 500; repeat: true; onTriggered: { if (sessao.comoMouse) Janelas.centrarPonteiro(); if (++vezes >= 8 || !sessao.comoMouse) stop() } }
    Connections { target: Janelas; function onFrenteMudou() { if (olhar.running) olhar.triggered() } }
    Connections { target: Despedida; function onFicouBaixando() { sessao.aviso(qsTr("A Steam continua baixando e fecha sozinha ao terminar.")) } }
    Binding {
        target: Controle; property: "mouse"
        value: sessao.comoMouse && !flutuante.teclado && !sessao.tecladoWeb
    }
    Binding { target: Controle; property: "desviar"; value: sessao.tecladoWeb && !Janelas.launcherAtivo }
    Binding { target: Controle; property: "bSegura"; value: !sessao.temporariaNaFrente && !sessao.janelaWeb }
    Binding { target: Controle; property: "velocidade"; value: { Ajustes.revisao; return Ajustes.valor("velocidadeMouse", 750) } }
    Binding { target: Controle; property: "bFecha"; value: sessao.temporariaNaFrente && !sessao.janelaWeb }
    Binding { target: Controle; property: "yTeclado"; value: true }
    Binding { target: Controle; property: "alvo"; value: flutuante.teclado ? flutuante.item : null }
    Binding { target: Controle; property: "calmo"; value: Janelas.escondido }
    Binding { target: Janelas; property: "pegarEsc"; value: sessao.temporariaNaFrente && !sessao.janelaWeb && !sessao.painel }

    Loader {
        id: flutuante
        readonly property bool teclado: active
        active: false
        sourceComponent: TecladoFlutuante {
            transientParent: null
            bFecha: sessao.temporariaNaFrente
            onFechar: sessao.fecharFlutuante()
        }
        onLoaded: Janelas.abrirPorCima(item)
    }

    // O que cada botão faz, enquanto houver um programa usado pelo controle na frente. Dá o lugar ao teclado, ao Painel Rápido e ao
    // aviso de temperatura (o Gamescope só mostra uma janela por cima), e volta depois.
    Loader {
        id: dica
        readonly property bool quer: sessao.comoMouse && !sessao.janelaWeb && Controle.conectado && !flutuante.active && !calor.quer && !sessao.painel
        active: false
        sourceComponent: TecladoFlutuante { transientParent: null; dica: true; bFecha: sessao.temporariaNaFrente }
        onLoaded: Janelas.abrirPorCima(item)
        function sumir() { if (item) Janelas.fecharPorCima(item); active = false }
        onQuerChanged: if (quer) volta.restart(); else if (flutuante.active || calor.quer || sessao.painel || Janelas.launcherAtivo) { volta.stop(); sumir() } else volta.restart()
    }
    // Trocar de janela dentro do programa muda a resposta por um instante: só vale o que firmar.
    Timer { id: volta; interval: 500; onTriggered: if (!dica.quer) dica.sumir(); else dica.active = true }

    // ---- Um X para quem usa mouse e teclado. Com o controle, a dica já diz como fechar ----
    Loader {
        id: botaoX
        readonly property bool vale: Janelas.gamescope && !!sessao.appNaFrente.id && !sessao.janelaWeb && !sessao.painel && !Janelas.launcherAtivo
        readonly property bool quer: vale && Janelas.lugarX.width > 0 && !flutuante.teclado && (Janelas.mouseEmUso || !Controle.conectado)
        onValeChanged: Janelas.vigiarMouse = vale
        active: false
        sourceComponent: BotaoFechar { transientParent: null }
        onLoaded: Janelas.abrirMedidor(item)
        onQuerChanged: if (quer) active = true; else { if (item) Janelas.fecharPorCima(item); active = false }
    }
    Binding { target: Janelas; property: "tamanhoX"; value: Math.round(46 * Tema.escala) }
    Connections {
        target: Janelas
        function fechar() { if (sessao.temporariaNaFrente) sessao.fecharTemporaria(); else sessao.fecharDaFrente() }
        function onCliqueNoX() { if (botaoX.quer) fechar() }
        function onAltF4() { if (botaoX.vale) fechar() }
    }

    // ---- Medidor de desempenho, por cima do jogo ----
    Loader {
        id: medidor
        readonly property bool quer: { Ajustes.revisao; return janela.jogoNaTela && !!Ajustes.valor("medidor", false) }
        active: false
        sourceComponent: JanelaMedidor { transientParent: null }
        onLoaded: Janelas.abrirMedidor(item)
        // No primeiro segundo, o jogo e as outras janelas ainda estão trocando de lugar.
        onQuerChanged: { Hardware.noJogo = quer; Quadros.medindo = quer && Quadros.disponivel; if (quer) apareceMedidor.restart(); else { apareceMedidor.stop(); if (item) Janelas.fecharPorCima(item); active = false } }
    }
    Timer { id: apareceMedidor; interval: 1000; onTriggered: medidor.active = medidor.quer }

    // ---- Temperatura: uma caixa por cima de tudo, sem tirar o controle do jogo ----
    Loader {
        id: calor
        property string era
        property bool quer: false
        property bool aliviou: false
        // O Gamescope mostra uma janela só por cima do jogo: com o Painel Rápido aberto, é ele que mostra o aviso.
        active: quer && !sessao.painel
        sourceComponent: AvisoCalor { transientParent: null; aliviou: calor.aliviou }
        onLoaded: Janelas.abrirPorCima(item)
        function mostrar(ms, passou) { someCalor.stop(); aliviou = passou; quer = true; if (ms) { someCalor.interval = ms; someCalor.start() } }
        function sumir() { if (item) Janelas.fecharPorCima(item); quer = false }
    }
    Timer { id: someCalor; onTriggered: calor.sumir() }
    Connections {
        target: Temperatura
        function onMudou() {
            const f = Temperatura.fase, era = calor.era
            if (f === era) return
            calor.era = f
            if (f === "alerta" && era !== "desligando") calor.mostrar(15000, false)
            else if (f === "desligando") calor.mostrar(0, false)
            else if (era === "desligando") calor.mostrar(8000, true)
            else calor.sumir()
        }
    }

    Loader {
        id: carregador
        active: false
        sourceComponent: PainelRapido {
            transientParent: null
            contexto: sessao.contexto
            quente: calor.quer; aliviou: calor.aliviou
            onVoltar: sessao.voltarDoPainel()
            onInicio: sessao.irParaInicio()
            onIrParaJogo: sessao.voltarAoJogo()
            onIrParaApp: (id) => sessao.irParaApp(id)
            onTeclado: { sessao.voltarDoPainel(); Qt.callLater(sessao.abrirTeclado) }
            onEnergia: (acao) => {
                if (acao === "controle") { sessao.voltarDoPainel(); Bluetooth.desligarControle(Controle.semFio()) }
                else if (acao !== "desktop") Energia.fazer(acao)
                else if (Executor.ativo) { sessao.sairDepois = true; Executor.fechar() }
                else Qt.quit()
            }
            onEncerrar: {
                if (sessao.contexto.tipo === "jogo") Executor.fechar()
                else { sessao.fecharApp(sessao.contexto.item); sessao.fecharPainel() }
            }
        }
        onLoaded: Janelas.abrirPainel(item)
    }
}
