import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Toda a interface. É descarregada da memória enquanto um jogo está na frente
// e montada de novo na volta; o que precisa sobreviver fica em Sessao ou no C++.
Item {
    id: app
    required property var sessao
    width: parent.width / Tema.escala
    height: parent.height / Tema.escala
    scale: Tema.escala
    transformOrigin: Item.TopLeft
    focus: true

    property int aba: sessao.aba
    property bool naBarra: false
    property var pilha: []                      // camadas abertas sobre a página
    readonly property var paginas: [inicio, biblioteca, loja, terminal, apps, config]
    readonly property Item topo: pilha.length ? pilha[pilha.length - 1] : abrindo.aberto ? abrindo : naBarra ? barra : paginas[aba]
    onTopoChanged: topo.forceActiveFocus()
    onAbaChanged: { aviso.opacity = 0; sessao.aba = aba }
    Component.onCompleted: {
        topo.forceActiveFocus()
        Energia.atualizar()
        if (Overclock.faltam > 0) abrir(confirmaOc)
        if (Biblioteca.erro) aviso.mostrar(Biblioteca.erro, true)
        if (sessao.falha) mostrarFalha()
        if (sessao.conflito) mostrarConflito()
        const susp = Ajudante.suspensoAgora()
        if (susp) aviso.mostrar(susp, true)
        const calor = Temperatura.desligou()
        if (calor) aviso.mostrar(calor, true)
        // Um launcher novo no CronOS instalado: o serviço dele também traz correções do sistema.
        if (Atualizador.instalado && Ajudante.estado === "antigo") Qt.callLater(autorizar, () => { if (Atualizador.usbComDefeito) perguntarReinicio(qsTr("A correção das portas USB está pronta e vale depois de reiniciar. Se a tela não abrir, segure a barra de espaço ao ligar e escolha o kernel reserva.")) })
        if (Ajudante.pergunta.tipo) Qt.callLater(mostrarPergunta, true)      // voltou do jogo com um ajuste em experiência
    }
    Connections {
        target: app.sessao
        function onFalhaChanged() { if (app.sessao.falha) app.mostrarFalha() }
        function onConflitoChanged() { if (app.sessao.conflito) app.mostrarConflito() }
        function onAviso(t) { aviso.mostrar(t) }
        function onErro(t) { aviso.mostrar(t, true) }
        function onAbrirJogo(item) { app.jogar(item) }
        function onAbrirEnergia() { app.caixaDeEnergia() }
    }

    Connections { target: Epic; function onAviso(t) { aviso.mostrar(t) } function onLoginTerminou(ok, t) { app.loginAcabou(Epic, ok, t) } }
    Connections { target: Gog; function onAviso(t) { aviso.mostrar(t) } function onLoginTerminou(ok, t) { app.loginAcabou(Gog, ok, t) } }
    Connections {
        target: Entrada
        function onFalhou(t) { app.fechar(conta); aviso.mostrar(t, true) }
        function onCancelou() { app.fechar(conta) }
    }
    Connections {
        target: Downloads
        function onTerminou(nome, tipo, erro) {
            aviso.mostrar(erro ? nome + ": " + erro : tipo === "instalar" ? qsTr("%1 está pronto para jogar.").arg(nome) : tipo === "reparar" ? qsTr("%1 foi verificado.").arg(nome) : qsTr("%1 foi atualizado.").arg(nome), !!erro)
        }
    }
    Connections { target: Aplicativos; function onFalhou(a) { app.sessao.falha = a } }
    Connections { target: RedeLocal; function onTerminou(rede, ok, t) { aviso.mostrar(t, !ok) } }
    Connections { target: Bluetooth; function onTerminou(nome, ok, t) { aviso.mostrar(t, !ok) } }
    // ---- Ajustes de desempenho ----
    // Tudo passa pelo serviço. Se ele ainda não foi autorizado neste PC, pede a senha uma vez e segue com o que foi pedido.
    property var depoisDeAutorizar: null
    function aplicarAjuste(pedido, titulo) {
        if (Ajudante.estado === "ausente") { autorizar(() => aplicarAjuste(pedido, titulo)); return }
        const e = Ajudante.pedir(pedido, titulo)
        if (e) { aviso.mostrar(e, true); if (Ajudante.pergunta.tipo) mostrarPergunta() }
    }
    function autorizar(depois) {
        if (Ajudante.instalando) return
        depoisDeAutorizar = depois || null
        const opcoes = [{ nome: Ajudante.estado === "antigo" ? qsTr("Atualizar") : qsTr("Autorizar"), glifo: "cadeado", acao: () => Ajudante.dispensaSenha() ? Ajudante.instalar("") : pedirSenha() },
            { nome: qsTr("Fazer pelo Terminal"), glifo: "terminal", acao: () => { const c = Ajudante.comandoInstalar(); depoisDeAutorizar = null; if (c) abrirNoTerminal(c); else aviso.mostrar(qsTr("Não consegui preparar os arquivos do serviço. Baixe o launcher de novo."), true) } },
            { nome: qsTr("Agora não"), glifo: "sair", acao: () => { depoisDeAutorizar = null } }]
        const usb = Atualizador.usbComDefeito
        menu.preparar(usb ? qsTr("Corrigir as portas USB?") : Ajudante.estado === "antigo" ? qsTr("Atualizar o serviço de ajustes?") : qsTr("Autorizar os ajustes deste PC?"),
            usb ? qsTr("Uma opção de boot do CronOS 1.0 impede o mouse e o controle de funcionar em parte das portas. Digite a sua senha para corrigir. Depois é só reiniciar.") : qsTr("Digite a senha de administrador, só desta vez. Ela instala um pequeno serviço que aplica clock, tensão, unidades da GPU e swap direto pelos botões, dentro de limites seguros. O resto do sistema continua pedindo senha."), opcoes)
        abrir(menu)
    }
    function pedirSenha(errada) {
        teclado.preparar({ titulo: errada ? qsTr("Senha incorreta. Digite de novo a senha de administrador deste PC") : qsTr("Senha de administrador deste PC"), texto: "", senha: true, aoConcluir: (t) => { if (t) Ajudante.instalar(t); else depoisDeAutorizar = null } })
        abrir(teclado)
    }
    Connections {
        target: Ajudante
        function onInstalou(ok, texto, senhaErrada) {
            const f = app.depoisDeAutorizar
            if (senhaErrada) { app.pedirSenha(true); return }
            aviso.mostrar(texto, !ok)
            if (ok) { app.depoisDeAutorizar = null; if (f) Qt.callLater(f) }
            else app.depoisDeAutorizar = null
        }
        function onTerminou(op, ok, texto, calado) {
            // Uma instalação ou atualização pede para reiniciar: fica em uma pergunta, e não em um aviso que some.
            if (ok && (op === "atualizar" || op === "voltar" || op === "protecoes") && texto.includes("einici")) { Qt.callLater(app.perguntarReinicio, texto); return }
            if (texto && (!calado || !ok)) aviso.mostrar(texto, !ok) }
        function onPerguntou() { Qt.callLater(app.mostrarPergunta, false) }
    }
    function perguntarReinicio(texto) {
        menu.preparar(qsTr("Reiniciar agora?"), texto, [{ nome: qsTr("Depois"), glifo: "relogio" }, { nome: qsTr("Reiniciar"), glifo: "atualizar", acao: () => confirmarEnergia("reiniciar") }], 1)
        abrir(menu)
    }
    // ---- Versão nova do launcher, do GitHub ----
    function oferecerVersao(pedido) {
        const n = Atualizador.nova
        if (!n.versao || (!pedido && (sessao.oferecida === n.versao || pilha.length || Executor.ativo || !app.visible || abriuAgora))) return
        sessao.oferecida = n.versao
        if (!Atualizador.instalado) { if (pedido) abrirSite(Atualizador.pagina); return }
        menu.preparar(qsTr("CronOS Launcher %1").arg(n.versao), n.notas ? n.notas.replace(/[#*`>]/g, "").trim().slice(0, 700) : qsTr("Há uma versão nova."), [
            { nome: qsTr("Atualizar"), glifo: "baixar", acao: () => { aviso.mostrar(qsTr("Baixando o launcher %1...").arg(n.versao)); Atualizador.baixarNova() } },
            { nome: qsTr("Agora não"), glifo: "sair" }], 0)
        abrir(menu)
    }
    property bool abriuAgora: true
    Timer { running: true; interval: 8000; onTriggered: { app.abriuAgora = false; app.oferecerVersao(false) } }
    Connections {
        target: Atualizador
        function onProcurou() { app.oferecerVersao(false) }
        function onTrocou(ok, t) {
            if (!ok) { aviso.mostrar(t, true); return }
            menu.preparar(qsTr("O launcher %1 está pronto").arg(t), qsTr("Ele entra no lugar deste quando o modo de jogo abrir de novo. Se não abrir direito, o de agora volta sozinho."), [
                { nome: qsTr("Depois"), glifo: "relogio" }, { nome: qsTr("Reiniciar o PC"), glifo: "atualizar", acao: () => confirmarEnergia("reiniciar") }], 1)
            abrir(menu)
        }
    }
    // O teste passou e o ajuste já está valendo: manter, experimentar antes em um jogo, ou desfazer.
    function mostrarPergunta(doJogo) {
        const p = Ajudante.pergunta
        if (!p.tipo || Executor.ativo) return
        const jogar = { nome: qsTr("Jogar um pouco e decidir depois"), glifo: "jogar", acao: () => aviso.mostrar(qsTr("O ajuste fica valendo por até %1 minutos. Quando você voltar do jogo, pergunto de novo.").arg(p.minutos)) }
        const nao = (t) => ({ nome: t, glifo: "atualizar", acao: () => Ajudante.responder(false) })
        const sim = { nome: qsTr("Usar sempre"), glifo: "certo", acao: () => Ajudante.responder(true) }
        if (doJogo) menu.preparar(qsTr("Rodou bem com o ajuste novo?"), p.tipo === "cpu" ? qsTr("A CPU está em %1 MHz, em experiência.").arg(p.mhz) : p.tipo === "cu" ? qsTr("A GPU está com %1 unidades, em experiência.").arg(p.cus)
            : qsTr("A GPU está com a tensão recomendada, em experiência: %1 mV em %2 MHz.").arg(p.mv).arg(p.mhz), [sim, Object.assign(jogar, { nome: qsTr("Jogar mais um pouco") }), nao(p.tipo === "cu" ? qsTr("Só até reiniciar") : qsTr("Voltar ao que era"))])
        else if (p.tipo === "cpu") menu.preparar(p.mhz < p.alvo ? qsTr("A CPU passou em %1 MHz, e não em %2").arg(p.mhz).arg(p.alvo) : qsTr("A CPU passou no teste em %1 MHz").arg(p.mhz),
            qsTr("Usou %1 mV e chegou a %2 graus. Já está valendo. Todos os núcleos ficaram %3 min no máximo. Se puder, jogue algo pesado antes de decidir. Se o PC travar, desligue e ligue: nada fica salvo.").arg(p.mv).arg(p.graus).arg(p.duracao || 1), [sim, jogar, nao(qsTr("Voltar ao que era"))])
        else if (p.tipo === "cu") {
            const soAgora = { nome: qsTr("Só até reiniciar"), glifo: "relogio", acao: () => Ajudante.responder(false) }, num = (x) => x.toFixed(2).replace(".", ",")
            if (p.ganho && !p.rendeu) menu.preparar(qsTr("%1 unidades ligadas, mas sem ganho").arg(p.cus), qsTr("Nenhuma conta deu errado, só que a placa ficou em %1 vez a velocidade das 24, e o esperado era perto de %2. Elas podem não estar trabalhando de verdade. O melhor é não deixar salvo.").arg(num(p.ganho)).arg(num(p.maximo)), [soAgora, jogar, sim])
            else menu.preparar(qsTr("%1 unidades ligadas e aprovadas").arg(p.cus), (p.ganho ? qsTr("A placa ficou em %1 vez a velocidade das 24 de fábrica (o máximo possível é %2).").arg(num(p.ganho)).arg(num(p.maximo)) + " " : "") + qsTr("Já estão valendo. Quer que elas liguem sempre junto com o PC?"), [sim, jogar, soAgora])
        }
        else {
            // tensão da GPU
            const ult = p.pontos[p.pontos.length - 1], subiu = p.pontos.filter(x => x.passou > x.pedida)
            const muitos = p.modo !== "maximo" && p.pontos.length > 9, baixa = p.pontos.some(x => x.recomendada < Overclock.padrao(x.mhz))
            let linhas = (p.modo === "maximo" ? [ult] : p.pontos).map(x => (muitos ? "%1 MHz: %2 → %3" : qsTr("%1 MHz: lida %2, recomendada %3 mV")).arg(x.mhz).arg(x.lida).arg(x.recomendada))
            // Muitos pontos: dois por linha, para caber na tela.
            if (muitos) linhas = [qsTr("Lida → recomendada, em mV:")].concat(linhas.reduce((l, x, n) => { if (n % 2) l[l.length - 1] += "     " + x; else l.push(x); return l }, []))
            menu.preparar(qsTr("Recomendada: %1 mV em %2 MHz").arg(p.mv).arg(p.mhz), linhas.join("\n") + "\n\n" + (subiu.length ? qsTr("Com a tensão que você escolheu, %1 falhou, então ela foi aumentada.").arg(subiu.map(x => x.mhz + " MHz").join(", ")) + " " : qsTr("Todos os pontos passaram.") + " ")
                + qsTr("Chegou a %1 graus. A recomendada já está valendo, só para teste.").arg(p.graus)
                + (baixa ? " " + qsTr("Ela ainda fica abaixo da tabela padrão: passou aqui, mas um jogo pode exigir mais. Se aparecer artefato, aumente.") : ""),
                [{ nome: qsTr("Usar a recomendada"), glifo: "certo", acao: () => Ajudante.responder(true) }, jogar].concat(p.minha ? [{ nome: qsTr("Usar a que eu escolhi (%1 mV)").arg(ult.pedida), glifo: "mais", acao: () => Ajudante.manterMinha() }] : [], [nao(qsTr("Voltar à tensão anterior"))]))
        }
        while (pilha.length) fechar(pilha[pilha.length - 1])
        abrir(menu)
    }

    Connections { target: Ampliador; function onTerminou(t, erro) { aviso.mostrar(t, erro) } }
    Connections { target: LojaRecomp; function onAviso(t) { aviso.mostrar(t) } }
    Connections { target: Recomp; function onBaixou(ok, t) { if (!ok) aviso.mostrar(t, true); else if (Executor.ativo || app.pilha.length) { LojaRecomp.atualizar(); aviso.mostrar(t) } else app.recompPronto(t) } }
    Connections { target: AntiCheat; function onAvisou(t, erro) { aviso.mostrar(t, erro) } }
    Connections { target: Protons; function onAvisou(t, erro) { aviso.mostrar(t, erro) } }
    Connections { target: ContaSteam; function onLoginTerminou(ok, t) { app.loginAcabou(ContaSteam, ok, t) } }
    // No Terminal, as teclas são texto: sem sons.
    Binding { target: Efeitos; property: "silencio"; value: terminal.visible && terminal.digitando }
    Connections { target: Energia; function onFalhou(t) { aviso.mostrar(t, true) } }
    Connections { target: Overclock; function onContagem() { if (Overclock.faltam > 0 && !confirmaOc.aberto) app.abrir(confirmaOc) } }
    Connections { target: Telas; function onContagem() { if (Telas.faltam > 0 && !confirmaTela.aberto) app.abrir(confirmaTela) } function onAvisou(t, erro) { aviso.mostrar(t, erro) } }
    Connections { target: Capas; function onChaveConferida(ok, t) { aviso.mostrar(t, !ok) } }

    function abrir(c) { aviso.opacity = 0; c.aberto = true; pilha = pilha.concat([c]) }
    function fechar(c) { c.aberto = false; pilha = pilha.filter(x => x !== c) }
    function trocarAba(n) { const d = T.limitar(n, 0, paginas.length - 1); if (d !== aba) { aba = d; Efeitos.focou() } }

    // ---- Abrir jogos e aplicativos ----
    function jogar(item) {
        if (Executor.ativo && Executor.atualId === item.id) { sessao.voltarAoJogo(); return }
        if (Executor.ativo) { perguntarTroca(item); return }
        while (pilha.length) fechar(pilha[pilha.length - 1])
        if (VisualC.instalando) { perguntarParada(item); return }
        const p = AntiCheat.problema(item.id)
        if (p && !Ajustes.valor("semAvisoAntiCheat", "").split("\n").includes(item.id)) { avisarAntiCheat(item, p); return }
        abrirJogo(item)
    }
    // O anti-cheat vai recusar: melhor dizer antes do que deixar a pessoa diante de uma janela de erro.
    function avisarAntiCheat(item, p) {
        menu.preparar(p === "exige" ? qsTr("%1 não deve abrir neste PC").arg(item.nome) : qsTr("O online de %1 não deve funcionar").arg(item.nome), p === "exige"
            ? qsTr("O anti-cheat dele (EasyAntiCheat para Linux v2) só aceita PCs que ligam com proteções que faltam aqui: %1. Instalar o EasyAntiCheat da Steam não resolve.").arg(AntiCheat.falta().join(", "))
            : qsTr("O estúdio não liberou o anti-cheat no Linux. O que é online costuma fechar com erro, em qualquer launcher. A parte offline pode funcionar."), [
            { nome: qsTr("Voltar"), glifo: "sair" }, { nome: qsTr("Abrir assim mesmo"), glifo: "jogar", acao: () => abrirJogo(item) },
            { nome: qsTr("Abrir e não avisar mais neste jogo"), glifo: "certo", acao: () => { Ajustes.definir("semAvisoAntiCheat", Ajustes.valor("semAvisoAntiCheat", "").split("\n").filter(x => x).concat([item.id]).join("\n")); abrirJogo(item) } }], 0)
        abrir(menu)
    }
    function abrirJogo(item) {
        // Jogos de Windows de fora da Steam: antes, vê se falta o Visual C++. Leva um instante.
        if (item.execucao === "proton" && item.origem !== "steam" && !item.id.startsWith("recomp-") && !item.saves && !VisualC.ignorado(item.id)) { esperaVc = item; VisualC.procurar(item.id); return }
        abrirAgora(item)
    }
    function abrirAgora(item) {
        const erro = sessao.abrir(item)
        if (erro) aviso.mostrar(erro, true)
    }

    // ---- Visual C++ ----
    property var esperaVc: null
    Connections {
        target: VisualC
        function onVisto(id, faltam, nomes) {
            const item = app.esperaVc
            if (!item || item.id !== id) return
            app.esperaVc = null
            if (!faltam.length) { if (item.soVc) aviso.mostrar(qsTr("Este jogo já tem o Visual C++ de que precisa.")); else app.abrirAgora(item); return }
            const faltando = qsTr("%1 usa o %2, que ainda não está no Windows deste jogo. O Proton traz um substituto, que serve para muitos jogos, mas alguns não abrem ou fecham sozinhos com ele.").arg(item.nome).arg(nomes)
            menu.preparar(qsTr("Falta o Visual C++"), faltando + "\n" + qsTr("O instalador vem direto da Microsoft e só mexe neste jogo. Leva um ou dois minutos."), [
                { nome: item.soVc ? qsTr("Instalar") : qsTr("Instalar e jogar"), glifo: "baixar", acao: () => { app.esperaVc = item; VisualC.instalar(id) } }].concat(
                item.soVc ? [{ nome: qsTr("Agora não"), glifo: "sair" }] : [{ nome: qsTr("Abrir mesmo assim"), glifo: "jogar", acao: () => { VisualC.ignorar(id, true); app.abrirAgora(item) } }]))
            app.abrir(menu)
        }
        function onTerminou(id, ok, texto) {
            const item = app.esperaVc
            app.esperaVc = null
            if (!item || item.id !== id) return
            if (ok) { VisualC.ignorar(id, false); if (item.soVc) aviso.mostrar(texto); else app.jogar(item); return }
            if (!texto) { aviso.mostrar(qsTr("Instalação cancelada.")); return }
            menu.preparar(qsTr("O Visual C++ não foi instalado"), texto, [
                { nome: qsTr("Tentar de novo"), glifo: "atualizar", acao: () => { app.esperaVc = item; VisualC.instalar(id) } }].concat(
                item.soVc ? [] : [{ nome: qsTr("Abrir mesmo assim"), glifo: "jogar", acao: () => app.abrirAgora(item) }], [{ nome: qsTr("Agora não"), glifo: "sair" }]))
            while (pilha.length) fechar(pilha[pilha.length - 1])
            app.abrir(menu)
        }
    }
    function perguntarParada(item) {
        menu.preparar(qsTr("O Visual C++ ainda está sendo instalado"), qsTr("%1 abre sozinho quando terminar.").arg(VisualC.nome), [
            { nome: qsTr("Esperar"), glifo: "certo" }, { nome: qsTr("Cancelar a instalação"), glifo: "sair", perigo: true, acao: () => VisualC.cancelar() }])
        abrir(menu)
    }
    function opcaoVc(item) { return { nome: qsTr("Visual C++"), glifo: "ferramenta", acao: () => { if (VisualC.instalando) { perguntarParada(item); return } esperaVc = Object.assign({}, item, { soVc: true }); VisualC.procurar(item.id) } } }

    // ---- Steam ----
    Connections { target: OpcoesSteam; function onAvisou(t) { aviso.mostrar(t) } }
    function perguntarTroca(item) {
        const a = Executor.atual
        menu.preparar(qsTr("%1 ainda está aberto").arg(a.nome), qsTr("Só um pode ficar aberto por vez. O que não foi salvo em %1 será perdido.").arg(a.nome), [
            { nome: qsTr("Voltar para %1").arg(a.nome), glifo: "jogar", acao: () => sessao.voltarAoJogo() },
            { nome: qsTr("Fechar e abrir %1").arg(item.nome), glifo: "sair", perigo: true, acao: () => { sessao.proximo = item; Executor.fechar() } },
            { nome: qsTr("Cancelar"), glifo: "certo" }])
        abrir(menu)
    }
    function abrirApp(a) {
        const erro = sessao.abrirApp(a)
        if (erro) aviso.mostrar(erro, true)
        else aviso.mostrar(qsTr("Abrindo %1...").arg(a.nome))
    }
    function mostrarConflito() {
        const item = sessao.conflito
        sessao.conflito = null
        const com = (s) => () => jogar(Object.assign({}, Biblioteca.item(item.id), { saves: s }))
        menu.preparar(qsTr("Os saves são diferentes"), qsTr("Os saves de %1 na nuvem e os deste computador mudaram separadamente. Qual você quer usar? O outro será substituído, mas os deste computador ganham uma cópia antes.").arg(item.nome), [
            { nome: qsTr("Usar os da nuvem"), glifo: "nuvem", acao: com("nuvem") },
            { nome: qsTr("Usar os deste computador"), glifo: "disco", acao: com("local") },
            { nome: qsTr("Jogar sem sincronizar agora"), glifo: "jogar", acao: com("pular") },
            { nome: qsTr("Cancelar"), glifo: "certo" }])
        abrir(menu)
    }

    // ---- Steam, Epic e GOG ----
    function lojaDe(id) { return id === "gog" ? Gog : id === "epic" ? Epic : id === "steam" ? ContaSteam : id === "recomp" ? LojaRecomp : null }
    function abrirLoja(id) {
        if (id === "apps") {
            const d = Aplicativos.lista("").find(a => a.id === "app-org.kde.discover" || a.id === "app-org.gnome.Software")
            if (d) abrirApp(d); else abrirSite("https://flathub.org/pt-BR")
        } else {
            const l = lojaDe(id)
            if (l === LojaRecomp && !l.conectada) { faltaRecomp(); return }
            if (l === ContaSteam && Steam.instalada && !l.usuario) entrarNaSteam()
            else if (l.conectada) { colecao.preparar(l); abrir(colecao) } else perguntarLogin(l)
        }
    }
    function faltaRecomp() {
        if (Recomp.baixa.fase) {
            menu.preparar("RecompLauncher", qsTr("Baixando: %1%").arg(Recomp.baixa.pct), [{ nome: qsTr("Continuar baixando"), glifo: "certo" }, { nome: qsTr("Cancelar o download"), glifo: "sair", perigo: true, acao: () => Recomp.cancelar() }])
            abrir(menu)
            return
        }
        const o = [], parado = Recomp.parado
        if (parado) o.push({ nome: qsTr("Usar o que já está neste PC"), glifo: "certo", acao: () => usarRecomp(parado) })
        o.push({ nome: qsTr("Baixar e instalar"), glifo: "baixar", acao: () => { aviso.mostrar(qsTr("Baixando o RecompLauncher...")); Recomp.baixar() } })
        o.push({ nome: qsTr("Escolher o arquivo"), glifo: "pasta", acao: () => { navegador.preparar("appimage", "", usarRecomp); abrir(navegador) } })
        o.push({ nome: qsTr("Abrir a página"), glifo: "globo", acao: () => abrirSite("https://recomplauncher.com/") })
        o.push({ nome: qsTr("Agora não"), glifo: "sair" })
        menu.preparar("RecompLauncher", parado ? qsTr("Achei o arquivo %1. Falta só a permissão para ele abrir, que o navegador não dá ao baixar.").arg(parado.split("/").pop())
                                               : qsTr("Ele é grátis e instala os clássicos refeitos para PC. Posso baixar do GitHub de quem o faz, ou usar um AppImage que você já tem, em qualquer pasta."), o)
        abrir(menu)
    }
    function usarRecomp(arquivo) {
        const e = Recomp.usar(arquivo)
        if (e) { aviso.mostrar(e, true); return }
        recompPronto(qsTr("RecompLauncher pronto."))
    }
    function recompPronto(t) {
        LojaRecomp.atualizar()
        // Na primeira vez ele precisa abrir: é lá que a pessoa entra na conta e escolhe a pasta dos jogos.
        menu.preparar(t, qsTr("Abra uma vez para entrar na sua conta. Os jogos que você instalar nele aparecem sozinhos na Biblioteca."), [
            { nome: qsTr("Abrir o RecompLauncher"), glifo: "marca-recomplauncher", acao: () => abrirRecomp() },
            { nome: qsTr("Ver os jogos"), glifo: "biblioteca", acao: () => abrirLoja("recomp") }, { nome: qsTr("Depois"), glifo: "relogio" }])
        abrir(menu)
    }
    // Um login só: o do programa da Steam, que é quem baixa e abre os jogos. A lista vem do que ele deixa neste PC.
    function entrarNaSteam() {
        menu.preparar(qsTr("Entrar na Steam"), qsTr("O programa da Steam abre em uma janela. Entre na sua conta nele: é o único login necessário. Na primeira vez ele se atualiza antes, e isso pode levar alguns minutos. Depois, B fecha, e os seus jogos aparecem aqui."), [
            { nome: qsTr("Abrir a Steam"), glifo: "marca-steam", acao: () => abrirNaSteam("") },
            { nome: qsTr("Agora não"), glifo: "certo" }].concat(ContaSteam.total ? [{ nome: qsTr("Ver os jogos que já estão neste PC"), glifo: "biblioteca", acao: () => { colecao.preparar(ContaSteam); abrir(colecao) } }] : []))
        abrir(menu)
    }
    function perguntarLogin(l) {
        const texto = l === ContaSteam ? qsTr("A página oficial da Steam abre em uma janela separada, para ler a lista completa dos seus jogos. Senha e acesso à conta não passam pelo launcher e nada disso fica salvo: só os números dos jogos. Para jogar, vale a conta do programa da Steam.") : qsTr("A página oficial da loja abre em uma janela separada. Sua senha é digitada só nela: o launcher não vê nem guarda. O que fica salvo é um código de acesso e a sessão do site, para as páginas da loja abrirem já conectadas. Tudo fica em uma pasta que só o seu usuário lê, e é apagado quando você sai da conta.")
        menu.preparar(qsTr("Entrar na %1").arg(l.nome), texto, [
            { nome: qsTr("Abrir a página de login"), glifo: "cadeado", acao: () => { conta.loja = l; abrir(conta); Entrada.abrir(l) } },
            { nome: qsTr("Agora não"), glifo: "certo" }].concat(l.total && !l.conectada ? [{ nome: qsTr("Ver os jogos já instalados"), glifo: "biblioteca", acao: () => { colecao.preparar(l); abrir(colecao) } }] : []))
        abrir(menu)
    }
    function loginAcabou(l, ok, t) {
        fechar(conta)
        if (!ok) { aviso.mostrar(t, true); return }
        aviso.mostrar(l === ContaSteam ? qsTr("Lista completa recebida. Buscando nomes e capas...") : qsTr("%1 conectada.").arg(l.nome))
        colecao.preparar(l)
        if (!colecao.aberto) abrir(colecao)
    }
    function opcoesDaSteam() {
        const s = ContaSteam, o = [{ nome: qsTr("Atualizar a lista"), glifo: "atualizar", acao: () => s.atualizar() }]
        if (Steam.instalada) o.push({ nome: qsTr("Abrir a loja da Steam"), glifo: "marca-steam", acao: () => abrirNaSteam("steam://store/", qsTr("Abrindo a loja da Steam...")) })
        else o.push({ nome: qsTr("Abrir a página da loja"), glifo: "globo", acao: () => abrirSite(s.pagina()) })
        o.push({ nome: s.completa ? qsTr("Ler a lista completa de novo") : qsTr("Falta algum jogo? Ler a lista completa"), glifo: "conta", acao: () => perguntarLogin(s) })
        if (s.completa) o.push({ nome: qsTr("Apagar a lista lida da conta"), glifo: "lixeira", perigo: true, acao: () => { s.esquecerLogin(); aviso.mostrar(qsTr("Lista apagada.")) } })
        menu.preparar("Steam", s.completa ? qsTr("Lista lida da sua conta. Jogos comprados depois aparecem quando a Steam os registra aqui, ou lendo de novo.")
                                          : qsTr("Lista montada com o que o programa da Steam guarda neste computador."), o)
        abrir(menu)
    }
    function opcoesDaConta(l) {
        if (l === ContaSteam) { if (Steam.instalada && !l.usuario) entrarNaSteam(); else opcoesDaSteam(); return }
        if (l === LojaRecomp) {
            menu.preparar("RecompLauncher", l.usuario ? qsTr("Conectado como %1. A conta e os saves na nuvem são os dele.").arg(l.usuario) : qsTr("Para entrar na sua conta, abra o RecompLauncher."), [
                { nome: qsTr("Atualizar a lista"), glifo: "atualizar", acao: () => { Recomp.atualizar(); l.atualizar() } },
                { nome: qsTr("Abrir o RecompLauncher"), glifo: "marca-recomplauncher", acao: () => abrirRecomp() }])
            abrir(menu)
            return
        }
        const o = [{ nome: qsTr("Atualizar a lista"), glifo: "atualizar", acao: () => l.atualizar() },
                   { nome: qsTr("Abrir a página da loja"), glifo: "globo", acao: () => abrirSite(l.pagina()) }]
        o.push(l.conectada ? { nome: qsTr("Sair da conta"), glifo: "sair", perigo: true, acao: () => confirmarSaida(l) } : { nome: qsTr("Entrar na conta"), glifo: "conta", acao: () => perguntarLogin(l) })
        menu.preparar(l.nome, l.usuario ? qsTr("Conectado como %1").arg(l.usuario) : "", o)
        abrir(menu)
    }
    function confirmarSaida(l) {
        menu.preparar(qsTr("Sair da %1?").arg(l.nome), qsTr("O código de acesso e a lista dos seus jogos são apagados deste computador. Os jogos instalados e os saves continuam aqui."), [
            { nome: qsTr("Continuar conectado"), glifo: "certo" },
            { nome: qsTr("Sair da conta"), glifo: "sair", perigo: true, acao: () => { l.sair(); while (pilha.length) fechar(pilha[pilha.length - 1]); aviso.mostrar(qsTr("Você saiu da %1.").arg(l.nome)) } }])
        abrir(menu)
    }
    function abrirRecomp(pedido) {
        const a = { id: "recomplauncher", nome: "RecompLauncher", categoria: "app", comando: Recomp.comando(pedido || ""), classes: ["recomplauncher", "com.recomplauncher.app"] }
        const erro = sessao.abrirRecomp(a, !!pedido)
        if (erro) aviso.mostrar(erro, true); else aviso.mostrar(qsTr("Abrindo o RecompLauncher..."))
    }
    function abrirSite(url) { sessao.abrirSite(url); aviso.mostrar(qsTr("Abrindo a página...")) }
    function abrirNaSteam(url, texto, instalar) { sessao.abrirSteam(url, !!instalar); aviso.mostrar(texto || qsTr("Abrindo a Steam...")) }
    function verJogoDaLoja(loja, id) { painelLoja.preparar(loja, id); abrir(painelLoja) }
    function abrirResultado(r) {
        if (r.itemId && r.instalado) jogar(Biblioteca.item(r.itemId))
        else if (r.adquirido || r.loja === "recomp") verJogoDaLoja(r.loja, r.id)
        else if (r.loja === "steam" && Steam.instalada) abrirNaSteam("steam://store/" + r.id)
        else abrirSite(r.url)
    }
    // Epic e GOG atualizam aqui. A Steam e o RecompLauncher atualizam os deles: abre na página certa, e é só confirmar.
    function atualizarJogo(item) {
        if (item.appid) { abrirNaSteam("steam://nav/games/details/" + item.appid, qsTr("Na página do jogo, escolha Atualizar.")); return }
        if (item.id.startsWith("recomp-")) { abrirRecomp("install/" + item.id.slice(7)); return }
        const j = item.loja, e = Downloads.adicionar(j.loja, j.id, "atualizar", "", j.plataforma, 0)
        aviso.mostrar(e || qsTr("%1 entrou na fila de downloads.").arg(item.nome), !!e)
    }
    // Avisa uma vez de cada jogo com versão nova, e só com o launcher à vista.
    function conferirNovidades() {
        if (Executor.ativo || !app.visible) return
        const d = Biblioteca.desatualizados(), novos = Object.keys(d).filter(id => !sessao.jaAvisados[id])
        sessao.jaAvisados = d
        if (novos.length) aviso.mostrar(novos.length === 1 ? qsTr("Há uma atualização de %1.").arg(d[novos[0]]) : qsTr("%1 jogos têm atualização.").arg(novos.length))
    }
    Timer { id: novidades; interval: 3000; onTriggered: app.conferirNovidades() }
    Connections { target: Biblioteca; function onMudou() { novidades.restart() } }
    Component.onDestruction: novidades.stop()
    function opcoesDoJogoDaLoja(item) {
        const j = item.loja, l = lojaDe(j.loja)
        const naFila = !!Downloads.item(j.loja, j.id).chave
        const o = [{ nome: qsTr("Detalhes"), glifo: "info", acao: () => detalhar(item) },
                   { nome: item.favorito ? qsTr("Tirar dos favoritos") : qsTr("Adicionar aos favoritos"), glifo: item.favorito ? "estrelacheia" : "estrela", acao: () => Biblioteca.alternarFavorito(item.id) }]
        const pedir = (t) => () => { const e = Downloads.adicionar(j.loja, j.id, t, "", j.plataforma, 0); aviso.mostrar(e || qsTr("%1 entrou na fila de downloads.").arg(item.nome), !!e) }
        if (naFila) o.push({ nome: qsTr("Ver downloads"), glifo: "baixar", acao: () => abrirDownloads() })
        else {
            if (j.atualizar) o.unshift({ nome: qsTr("Atualizar"), glifo: "atualizar", acao: () => atualizarJogo(item) })
            o.push({ nome: qsTr("Verificar arquivos"), glifo: "ferramenta", acao: pedir("reparar") })
        }
        o.push({ nome: qsTr("Argumentos"), glifo: "terminal", acao: () => {
            teclado.preparar({ titulo: qsTr("Argumentos, ex.: -windowed   ou   MANGOHUD=1 %command% -windowed"), texto: item.argumentos, aoConcluir: (t) => Biblioteca.ajustar(item.id, { argumentos: t }) }); abrir(teclado) } })
        if (item.execucao === "proton") o.push(opcaoVc(item), { nome: qsTr("Versão do Proton"), glifo: "camadas", acao: () => escolherProton(item.versaoProton, (v) => Biblioteca.ajustar(item.id, { versaoProton: v })) })
        if (Executor.temRegistro(item.id)) o.push({ nome: qsTr("Ver o último registro"), glifo: "script", acao: () => verRegistro(item) })
        if (!naFila && Executor.atualId !== item.id) o.push({ nome: qsTr("Desinstalar"), glifo: "lixeira", perigo: true, acao: () => {
            menu.preparar(qsTr("Desinstalar %1?").arg(item.nome), qsTr("Os arquivos do jogo são apagados. Os saves deste computador ficam guardados."), [
                { nome: qsTr("Cancelar"), glifo: "certo" },
                { nome: qsTr("Desinstalar"), glifo: "lixeira", perigo: true, acao: () => { aviso.mostrar(qsTr("Desinstalando %1...").arg(item.nome)); desinstalar(l, j) } }])
            abrir(menu) } })
        menu.preparar(item.nome, l.nome, o)
        abrir(menu)
    }
    function desinstalar(l, j) {
        l.remover(j.id)
        while (pilha.length) fechar(pilha[pilha.length - 1])
    }
    function abrirDownloads() { abrir(downloads) }
    function escolherProton(atual, cb) {
        const v = Executor.versoesProton()
        const nome = v.length ? v[0].nome : ""
        const o = [{ nome: nome ? qsTr("Automático (%1)").arg(nome) : qsTr("Automático"), glifo: atual ? "camadas" : "certo", acao: () => cb("") }]
        v.forEach(x => o.push({ nome: x.nome, glifo: x.id === atual ? "certo" : "camadas", acao: () => cb(x.id) }))
        menu.preparar(qsTr("Versão do Proton"), v.length ? "" : qsTr("Nenhum Proton encontrado neste computador."), o, atual ? Math.max(0, v.findIndex(x => x.id === atual) + 1) : 0)
        abrir(menu)
    }
    function mostrarFalha() {
        const f = sessao.falha
        sessao.falha = null
        const o = [{ nome: qsTr("Tentar de novo"), glifo: "jogar", acao: () => f.categoria === "app" ? abrirApp(f) : jogar(f) },
                   { nome: qsTr("Ver o registro do erro"), glifo: "script", acao: () => verRegistro(f) }]
        if (f.acao === "item" && !f.appid && !f.loja.id && !f.id.startsWith("recomp-")) o.push({ nome: qsTr("Editar"), glifo: "editar", acao: () => { form.preparar(Biblioteca.item(f.id), ""); abrir(form) } })
        o.push({ nome: qsTr("Fechar"), glifo: "certo" })
        menu.preparar(qsTr("%1 não abriu").arg(f.nome), f.origem === "steam" ? qsTr("A Steam não respondeu. Abra a Steam em Apps e confira se ela está conectada.")
            : qsTr("O programa fechou logo depois de começar. O registro costuma mostrar o motivo."), o)
        abrir(menu)
    }
    function verRegistro(item) { registro.preparar(item.nome, Executor.registro(item.id)); abrir(registro) }
    function detalhar(item) { detalhes.item = item; abrir(detalhes) }
    function adicionar(cat) { form.preparar(null, cat); abrir(form) }
    function buscar() {
        if (aba === 4) {
            teclado.preparar({ titulo: qsTr("Buscar aplicativos"), texto: apps.busca, aoMudar: (t) => { apps.busca = t } })
            abrir(teclado)
            return
        }
        if (aba === 2) {
            teclado.preparar({ titulo: qsTr("Buscar em todas as lojas"), texto: Vitrine.texto, aoConcluir: (t) => Vitrine.buscar(t) })
            naBarra = false
            abrir(teclado)
            return
        }
        aba = 1; naBarra = false; biblioteca.nosFiltros = false
        teclado.preparar({ titulo: qsTr("Buscar na biblioteca"), texto: biblioteca.busca, aoMudar: (t) => { biblioteca.busca = t } })
        abrir(teclado)
    }
    function opcoesDoApp(a) {
        const o = []
        if (Aplicativos.aberto(a.id)) {
            if (Janelas.minimizada(Aplicativos.pids(a.id), a.classes || [])) o.push({ nome: qsTr("Aumentar"), glifo: "janela", acao: () => sessao.irParaApp(a.id) })
            else o.push({ nome: qsTr("Minimizar"), glifo: "janela", acao: () => sessao.minimizarApp(a) })
            o.push({ nome: qsTr("Fechar %1").arg(a.nome), glifo: "sair", acao: () => sessao.fecharApp(a) })
        } else o.push({ nome: qsTr("Abrir"), glifo: "jogar", acao: () => abrirApp(a) })
        o.push({ nome: a.fixo ? qsTr("Soltar do começo da lista") : qsTr("Fixar no começo da lista"), glifo: "fixar", acao: () => Aplicativos.fixar(a.id) })
        o.push({ nome: Aplicativos.usaMouse(a) ? qsTr("Controle como mouse: ligado") : qsTr("Controle como mouse: desligado"), glifo: "controle", acao: () => Aplicativos.trocarMouse(a) })
        const fica = sessao.ficaNoJogo(a.id)
        if (a.id !== "steam") o.push({ nome: fica ? qsTr("Manter aberto durante os jogos: sim") : qsTr("Manter aberto durante os jogos: não"), glifo: "jogar", acao: () => { sessao.mudarFicaNoJogo(a); aviso.mostrar(fica ? qsTr("%1 fecha quando um jogo abrir.").arg(a.nome) : qsTr("%1 continua aberto durante os jogos.").arg(a.nome)) } })
        if (Executor.temRegistro(a.id)) o.push({ nome: qsTr("Ver o último registro"), glifo: "script", acao: () => verRegistro(a) })
        if (a.acao === "item") {
            o.push({ nome: qsTr("Editar"), glifo: "editar", acao: () => { form.preparar(a, ""); abrir(form) } })
            o.push({ nome: qsTr("Remover"), glifo: "lixeira", perigo: true, acao: () => confirmarRemocao(a) })
        }
        menu.preparar(a.nome, a.descricao || "", o)
        abrir(menu)
    }
    function opcoesDe(item) {
        if (item.categoria === "app") { opcoesDoApp(item); return }
        if (item.loja && item.loja.id) { opcoesDoJogoDaLoja(item); return }
        const o = []
        if (item.categoria === "jogo") {
            o.push({ nome: qsTr("Detalhes"), glifo: "info", acao: () => detalhar(item) })
            o.push({ nome: item.favorito ? qsTr("Tirar dos favoritos") : qsTr("Adicionar aos favoritos"), glifo: item.favorito ? "estrelacheia" : "estrela", acao: () => { if (!Biblioteca.alternarFavorito(item.id)) aviso.mostrar(Biblioteca.erro, true) } })
        }
        if (item.atualizar) o.unshift({ nome: item.appid ? qsTr("Atualizar pela Steam") : qsTr("Atualizar pelo RecompLauncher"), glifo: "atualizar", acao: () => atualizarJogo(item) })
        if (!item.appid && Executor.temRegistro(item.id)) o.push({ nome: qsTr("Ver o último registro"), glifo: "script", acao: () => verRegistro(item) })
        if (item.categoria === "jogo" && !item.appid && item.execucao === "proton" && !item.id.startsWith("recomp-")) o.push(opcaoVc(item))
        if (item.appid && OpcoesSteam.foiRetirado("" + item.appid)) o.push({ nome: qsTr("Voltar a usar os ajustes do launcher"), glifo: "atualizar", acao: () => { OpcoesSteam.devolver("" + item.appid); aviso.mostrar(qsTr("GameMode e MangoHud voltam a valer neste jogo.")) } })
        if (item.appid) o.push({ nome: qsTr("Gerenciar na Steam"), glifo: "engrenagem", acao: () => abrirNaSteam("steam://nav/games/details/" + item.appid) })
        if (item.appid && Executor.atualId !== item.id) o.push({ nome: qsTr("Desinstalar pela Steam"), glifo: "lixeira", perigo: true, acao: () => abrirNaSteam("steam://uninstall/" + item.appid, qsTr("A Steam vai pedir a confirmação.")) })
        const recomp = item.id.startsWith("recomp-")
        if (recomp) {
            const id = item.id.slice(7)
            o.push({ nome: qsTr("Mudar nome e capa"), glifo: "editar", acao: () => editarAparencia(item.id) })
            o.push({ nome: qsTr("Ver no RecompLauncher"), glifo: "engrenagem", acao: () => abrirRecomp("game/" + id) })
            if (Executor.atualId !== item.id) o.push({ nome: qsTr("Desinstalar pelo RecompLauncher"), glifo: "lixeira", perigo: true, acao: () => abrirRecomp("uninstall/" + id) })
        }
        if (!item.appid && !recomp) o.push({ nome: qsTr("Editar"), glifo: "editar", acao: () => { form.preparar(item, ""); abrir(form) } })
        if (!item.appid && !recomp) o.push({ nome: qsTr("Tirar da biblioteca"), glifo: "lixeira", acao: () => confirmarRemocao(item) })
        if (!item.appid && !recomp && item.categoria === "jogo" && !item.sumiu) o.push({ nome: qsTr("Desinstalar"), glifo: "lixeira", perigo: true, acao: () => confirmarDesinstalacao(item) })
        menu.preparar(item.nome, "", o)
        abrir(menu)
    }
    // Só muda o que aparece no launcher: no RecompLauncher tudo continua igual.
    function editarAparencia(id) {
        const item = Biblioteca.item(id), mudar = (d) => { if (!Biblioteca.ajustar(id, d)) aviso.mostrar(Biblioteca.erro || qsTr("Não foi possível salvar."), true) }
        const capa = (tipo) => () => { seletor.preparar(tipo, item.nomeOriginal, (arq) => mudar(tipo === "capa" ? { capa: arq } : { heroi: arq })); abrir(seletor) }
        menu.preparar(item.nome, qsTr("Muda só aqui. No RecompLauncher, nada muda."), [
            { nome: qsTr("Mudar o nome"), glifo: "editar", acao: () => { teclado.preparar({ titulo: qsTr("Nome no launcher"), texto: item.nome, aoConcluir: (t) => mudar({ nome: t.trim() === item.nomeOriginal ? "" : t }) }); abrir(teclado) } },
            { nome: qsTr("Trocar a capa"), glifo: "imagem", acao: capa("capa") },
            { nome: qsTr("Trocar o fundo"), glifo: "imagem", acao: capa("heroi") },
            { nome: qsTr("Voltar ao original"), glifo: "atualizar", acao: () => mudar({ nome: "", capa: "", heroi: "" }) }])
        abrir(menu)
    }
    // Apaga o jogo do disco. A pasta é achada sozinha; na dúvida, o motivo aparece e nada é apagado.
    function textoDaDesinstalacao(r) {
        const b = r.bytes < 0 ? qsTr("calculando...") : r.bytes >= 1e9 ? (r.bytes / 1e9).toFixed(1).replace(".", ",") + " GB" : Math.max(1, Math.round(r.bytes / 1e6)) + " MB"
        return (r.soArquivo ? qsTr("Apaga este arquivo para sempre:") : qsTr("Apaga esta pasta e tudo o que há nela, para sempre:")) + "\n\n" + r.pasta + "\n" + qsTr("Tamanho: %1").arg(b)
            + "\n\n" + qsTr("Saves guardados dentro dela também vão. Os que o jogo guarda em outro lugar ficam.")
    }
    function confirmarDesinstalacao(item) {
        const r = Desinstalador.verificar(item.id), tirar = { nome: qsTr("Só tirar da biblioteca"), glifo: "biblioteca", acao: () => aviso.mostrar(Biblioteca.remover(item.id) ? qsTr("%1 saiu da biblioteca.").arg(item.nome) : Biblioteca.erro) }
        if (r.pode) menu.preparar(qsTr("Desinstalar %1?").arg(item.nome), textoDaDesinstalacao(r), [{ nome: qsTr("Cancelar"), glifo: "certo", acao: () => Desinstalador.largar() }, tirar,
            { nome: r.soArquivo ? qsTr("Apagar o arquivo") : qsTr("Apagar a pasta"), glifo: "lixeira", perigo: true, acao: () => { Desinstalador.apagar(item.id, r.pasta); aviso.mostrar(qsTr("Desinstalando %1...").arg(item.nome)) } }])
        else menu.preparar(qsTr("Não dá para apagar %1 com segurança").arg(item.nome), r.motivo + " " + qsTr("Para não apagar a pasta errada, nada será apagado. Se quiser, apague pelo gerenciador de arquivos."), [{ nome: qsTr("Voltar"), glifo: "certo" }, tirar])
        menu.desinstalando = r.pode ? item.id : ""
        abrir(menu)
    }
    Connections {
        target: Desinstalador
        function onMudou() { const r = Desinstalador.atual; if (r.pode && menu.aberto && menu.desinstalando === r.id) menu.texto = textoDaDesinstalacao(r) }
        function onTerminou(id, nome, ok, texto, bytes) {
            if (ok) Biblioteca.remover(id)
            aviso.mostrar(ok ? bytes >= 1e8 ? qsTr("%1 foi desinstalado: %2 GB liberados.").arg(nome).arg((bytes / 1e9).toFixed(1).replace(".", ",")) : qsTr("%1 foi desinstalado.").arg(nome) : qsTr("Não consegui desinstalar %1. %2").arg(nome).arg(texto), !ok)
        }
    }
    function confirmarRemocao(item) {
        menu.preparar(qsTr("Tirar %1 da biblioteca?").arg(item.nome), qsTr("Sai apenas daqui. O jogo e os saves continuam no disco."), [
            { nome: qsTr("Cancelar"), glifo: "certo" },
            { nome: qsTr("Tirar da biblioteca"), glifo: "lixeira", perigo: true, acao: () => aviso.mostrar(Biblioteca.remover(item.id) ? qsTr("%1 foi removido.").arg(item.nome) : Biblioteca.erro) }])
        abrir(menu)
    }
    function menuPrincipal() {
        const o = [{ nome: qsTr("Continuar"), glifo: "certo" }]
        if (Executor.ativo) {
            o.push({ nome: qsTr("Voltar para %1").arg(Executor.atual.nome), glifo: "jogar", acao: () => sessao.voltarAoJogo() })
            o.push({ nome: qsTr("Fechar %1").arg(Executor.atual.nome), glifo: "sair", perigo: true, acao: () => Executor.fechar() })
        }
        if (Downloads.quantos) o.push({ nome: qsTr("Downloads"), glifo: "baixar", acao: () => abrirDownloads() })
        o.push({ nome: qsTr("Fechar tudo (libera memória)"), glifo: "lixeira", acao: () => confirmarFecharTudo() })
        if (Atualizador.aoVivo) o.push({ nome: qsTr("Instalar o CronOS"), glifo: "baixar", acao: () => abrirInstalador() })
        o.push({ nome: qsTr("Configurações"), glifo: "engrenagem", acao: () => { naBarra = false; aba = 5 } })
        if (Energia.pode.length) o.push({ nome: qsTr("Desligar ou reiniciar"), glifo: "sair", acao: () => menuEnergia() })
        o.push({ nome: Sistema.console ? qsTr("Ir para o modo desktop") : qsTr("Fechar o launcher"), glifo: "janela", perigo: !Sistema.console, acao: () => sairDoLauncher() })
        menu.preparar(Sistema.nome, "", o)
        abrir(menu)
    }
    function confirmarFecharTudo() {
        const l = (Executor.ativo ? [Executor.atual.nome] : []).concat(Aplicativos.abertos.map(a => a.nome), Site.aberto ? [qsTr("a página aberta")] : [])
        const texto = (l.length ? qsTr("Abertos agora: %1.").arg(l.join(", ")) + " " : "") + qsTr("Fecha o jogo, os programas, os sites e a Steam. O launcher continua. O que não foi salvo pode ser perdido.")
                      + (Steam.aberta && ContaSteam.baixandoAlgo() ? " " + qsTr("A Steam está baixando: o download continua quando ela abrir de novo.") : "")
        menu.preparar(qsTr("Fechar tudo?"), texto, [{ nome: qsTr("Cancelar"), glifo: "certo" },
            { nome: qsTr("Fechar tudo"), glifo: "sair", perigo: true, acao: () => { sessao.fecharTudo(); aviso.mostrar(qsTr("Fechando tudo...")) } }], 1)
        abrir(menu)
    }
    function pedirChaveCapas() {
        menu.preparar(qsTr("Conectar o SteamGridDB"), qsTr("É grátis: entre em steamgriddb.com, abra Preferences > API, gere a sua chave e digite aqui. Ela fica guardada só neste computador."), [
            { nome: qsTr("Digitar a chave"), glifo: "chave", acao: () => { teclado.preparar({ titulo: qsTr("Chave do SteamGridDB"), texto: "", aoConcluir: (t) => { if (t.trim()) Capas.conferirChave(t) } }); app.abrir(teclado) } },
            { nome: qsTr("Abrir a página"), glifo: "globo", acao: () => app.abrirSite("https://www.steamgriddb.com/profile/preferences/api") },
            { nome: qsTr("Agora não"), glifo: "certo" }])
        app.abrir(menu)
    }
    function abrirNoTerminal(comando) {
        while (pilha.length) fechar(pilha[pilha.length - 1])
        naBarra = false
        aba = 3
        if (!Terminal.executar(comando)) aviso.mostrar(qsTr("Há um programa rodando no Terminal. Termine-o e tente de novo."), true)
    }
    function menuEnergia() {
        const p = Energia.pode, o = [{ nome: qsTr("Voltar"), glifo: "certo" }]
        if (p.includes("suspender")) o.push({ nome: qsTr("Suspender"), glifo: "lua", acao: () => confirmarEnergia("suspender") })
        if (p.includes("reiniciar")) o.push({ nome: qsTr("Reiniciar"), glifo: "atualizar", acao: () => confirmarEnergia("reiniciar") })
        if (p.includes("desligar")) o.push({ nome: qsTr("Desligar"), glifo: "sair", acao: () => confirmarEnergia("desligar") })
        menu.preparar(qsTr("Energia"), "", o, o.length - 1)
        abrir(menu)
    }
    function abrirInstalador() { instalador.preparar(); abrir(instalador) }
    // No meio de uma instalação ou atualização, desligar ou fechar deixaria o sistema pela metade.
    function esperando() {
        if (!Ajudante.mudandoSistema) return false
        aviso.mostrar(Ajudante.op === "instalar" ? qsTr("Espere a instalação terminar.") : qsTr("Espere a atualização terminar."), true)
        return true
    }
    // Botão central do controle, segurado. De novo: fecha.
    function caixaDeEnergia() {
        if (caixa.aberto) { fechar(caixa); return }
        if (esperando()) return
        caixa.preparar()
        abrir(caixa)
    }
    function acaoDeEnergia(acao) {
        if (acao === "desktop") sairDoLauncher()
        else if (acao === "controle") Bluetooth.desligarControle(Controle.semFio())
        // Quem segurou o botão e escolheu já decidiu. Só pergunta se houver algo a perder.
        else if (Executor.ativo || Aplicativos.abertos.length || Downloads.ativo || Ajudante.ocupado || VisualC.instalando) confirmarEnergia(acao)
        else Energia.fazer(acao)
    }
    function confirmarEnergia(acao) {
        if (esperando()) return
        const n = { suspender: qsTr("Suspender"), reiniciar: qsTr("Reiniciar"), desligar: qsTr("Desligar") }[acao]
        const perde = Executor.ativo && acao !== "suspender" ? qsTr("%1 está aberto: o que não foi salvo será perdido.").arg(Executor.atual.nome) : Aplicativos.abertos.length && acao !== "suspender" ? qsTr("Há programas abertos: o que não foi salvo neles será perdido.") : Downloads.ativo && acao !== "suspender" ? qsTr("O download continua de onde parou quando o PC ligar.") : ""
        menu.preparar(qsTr("%1 o PC?").arg(n), perde, [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: n, glifo: acao === "suspender" ? "lua" : acao === "reiniciar" ? "atualizar" : "sair", perigo: !!Executor.ativo, acao: () => Energia.fazer(acao) }], 1)
        abrir(menu)
    }
    function sairDoLauncher() {
        if (esperando()) return
        if (VisualC.instalando) {
            menu.preparar(qsTr("O Visual C++ está sendo instalado"), qsTr("Se você fechar o launcher agora, a instalação para."), [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Fechar"), glifo: "sair", perigo: true, acao: () => Qt.quit() }])
            abrir(menu)
            return
        }
        if (!Executor.ativo && Ajudante.ocupado) {
            menu.preparar(qsTr("Há um ajuste em teste"), qsTr("Se você fechar o launcher agora, ele é desfeito."), [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Fechar e desfazer"), glifo: "sair", perigo: true, acao: () => Qt.quit() }])
            abrir(menu)
            return
        }
        if (!Executor.ativo) { Qt.quit(); return }
        const n = Executor.atual.nome
        menu.preparar(Sistema.console ? qsTr("Ir para o modo desktop?") : qsTr("Fechar o launcher?"), qsTr("%1 também será fechado. O que não foi salvo será perdido.").arg(n), [
            { nome: qsTr("Cancelar"), glifo: "certo" },
            { nome: Sistema.console ? qsTr("Fechar e ir") : qsTr("Fechar tudo"), glifo: "sair", perigo: true, acao: () => { sessao.sairDepois = true; Executor.fechar() } }])
        abrir(menu)
    }

    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Q && (e.modifiers & Qt.ControlModifier)) { sairDoLauncher(); return }
        if (pilha.length || abrindo.aberto) return
        if (e.key === Qt.Key_PageUp) trocarAba(aba - 1)
        else if (e.key === Qt.Key_PageDown) trocarAba(aba + 1)
        else if (T.menu(e.key)) menuPrincipal()
        else return
        e.accepted = true
    }

    FundoVivo { anchors.fill: parent }

    Item {
        id: conteudo
        anchors { left: parent.left; right: parent.right; top: barra.bottom; bottom: rodape.top }

        PaginaInicio {
            id: inicio
            anchors.fill: parent; visible: app.aba === 0
            onSubir: app.naBarra = true
            onJogar: (i) => app.jogar(i)
            onDetalhes: (i) => app.detalhar(i)
            onOpcoes: (i) => app.opcoesDe(i)
            onIrPara: (d) => d === "biblioteca" ? app.trocarAba(1) : d === "apps" ? app.trocarAba(4) : d === "loja" ? app.trocarAba(2) : d === "instalar" ? app.abrirInstalador() : d === "buscar" ? app.buscar() : app.adicionar("jogo")
        }
        PaginaBiblioteca {
            id: biblioteca
            anchors.fill: parent; visible: app.aba === 1
            onSubir: app.naBarra = true
            onJogar: (i) => app.jogar(i)
            onOpcoes: (i) => app.opcoesDe(i)
            onAdicionar: app.adicionar("jogo")
            onPedirBusca: app.buscar()
        }
        PaginaLoja {
            id: loja
            anchors.fill: parent; visible: app.aba === 2
            onSubir: app.naBarra = true
            onAbrirLoja: (id) => app.abrirLoja(id)
            onAbrirResultado: (r) => app.abrirResultado(r)
            onAbrirDownloads: app.abrirDownloads()
            onPedirBusca: app.buscar()
        }
        PaginaTerminal {
            id: terminal
            anchors.fill: parent; visible: app.aba === 3
            onSubir: app.naBarra = true
            onPedirTexto: (o) => { teclado.preparar(o); app.abrir(teclado) }
            onPedirMenu: (t, d, o) => { menu.preparar(t, d, o); app.abrir(menu) }
            onAvisar: (t, erro) => aviso.mostrar(t, erro)
        }
        PaginaApps {
            id: apps
            anchors.fill: parent; visible: app.aba === 4
            onSubir: app.naBarra = true
            onAbrir: (a) => app.abrirApp(a)
            onOpcoes: (a) => app.opcoesDe(a)
            onAdicionar: app.adicionar("app")
            onPedirBusca: app.buscar()
        }
        PaginaAjustes {
            id: config
            anchors.fill: parent; visible: app.aba === 5
            onSubir: app.naBarra = true
            onPedirMenu: (t, d, o, n) => { menu.preparar(t, d, o, n); app.abrir(menu) }
            onPedirTexto: (o) => { teclado.preparar(o); app.abrir(teclado) }
            onPedirConta: (l) => l.conectada ? app.opcoesDaConta(l) : app.perguntarLogin(l)
            onPedirChaveCapas: app.pedirChaveCapas()
            onPedirEnergia: (a) => app.confirmarEnergia(a)
            onPedirTerminal: (c) => app.abrirNoTerminal(c)
            sessao: app.sessao
            folga: faixa.ativo ? 120 : 0
            onPedirAjuste: (p, t) => app.aplicarAjuste(p, t)
            onPedirVersao: app.oferecerVersao(true)
            onPedirAutorizacao: app.autorizar()
            onVerPergunta: app.mostrarPergunta()
            onPedirSteam: (u) => app.abrirNaSteam(u)
            onPedirImagem: (cb) => { navegador.preparar("imagem", "", cb); app.abrir(navegador) }
            onPedirRecomp: Recomp.instalado ? app.abrirRecomp() : app.faltaRecomp()
            onPedirSaida: app.sairDoLauncher()
            onPedirInstalador: app.abrirInstalador()
            onPedirApps: app.trocarAba(4)
            onAvisar: (t, erro) => aviso.mostrar(t, erro)
        }
    }

    BarraSuperior {
        id: barra
        anchors { left: parent.left; right: parent.right; top: parent.top }
        atual: app.aba
        abas: [{ nome: qsTr("Início"), glifo: "inicio" }, { nome: qsTr("Biblioteca"), glifo: "biblioteca" }, { nome: qsTr("Loja"), glifo: "loja" },
               { nome: qsTr("Terminal"), glifo: "terminal" }, { nome: qsTr("Apps"), glifo: "apps" }, { nome: qsTr("Configurações"), glifo: "engrenagem" }]
        onTrocar: (n) => app.trocarAba(n)
        onDescer: app.naBarra = false
    }

    TelaAbrindo {
        id: abrindo
        aberto: Executor.ativo && !app.sessao.segundoPlano
        onVoltar: {
            menu.preparar(Executor.atual.nome, qsTr("Ainda está abrindo."), [
                { nome: qsTr("Continuar esperando"), glifo: "relogio" },
                { nome: qsTr("Usar o launcher enquanto isso"), glifo: "inicio", acao: () => { app.sessao.segundoPlano = true } },
                { nome: qsTr("Cancelar e fechar"), glifo: "sair", perigo: true, acao: () => Executor.fechar() }])
            app.abrir(menu)
        }
    }
    PaginaColecao {
        id: colecao
        onFechar: app.fechar(colecao)
        onAbrirJogo: (j) => app.verJogoDaLoja(j.loja, j.id)
        onOpcoes: app.opcoesDaConta(colecao.loja)
        onPedirBusca: { teclado.preparar({ titulo: qsTr("Buscar nos seus jogos"), texto: colecao.busca, aoMudar: (t) => { colecao.busca = t } }); app.abrir(teclado) }
    }
    PainelDownloads {
        id: downloads
        onFechar: app.fechar(downloads)
        onVerNaSteam: app.abrirNaSteam("steam://open/downloads")
        onOpcoes: (d) => {
            menu.preparar(d.nome, "", [{ nome: qsTr("Baixar este primeiro"), glifo: "maiuscula", acao: () => Downloads.subir(d.chave) },
                { nome: qsTr("Ver o registro"), glifo: "script", acao: () => { registro.preparar(d.nome, Executor.registro("download-" + d.chave)); app.abrir(registro) } },
                { nome: d.tipo === "instalar" ? qsTr("Cancelar e apagar o que baixou") : qsTr("Cancelar"), glifo: "lixeira", perigo: true, acao: () => Downloads.cancelar(d.chave) }])
            app.abrir(menu)
        }
    }
    PainelJogoLoja {
        id: painelLoja
        onFechar: app.fechar(painelLoja)
        onJogar: (id) => app.jogar(Biblioteca.item(id))
        onAvisar: (t, erro) => aviso.mostrar(t, erro)
        onVerNaSteam: (id) => app.abrirNaSteam("steam://nav/games/details/" + id)
        onInstalarNoRecomp: (id) => app.abrirRecomp("install/" + id)
        onInstalarNaSteam: (id) => app.abrirNaSteam("steam://install/" + id, qsTr("Abrindo a Steam para instalar. Confirme na janela dela."), true)
        onPedirOpcoes: (j) => app.opcoesDe(Biblioteca.item(j.itemId))
        onPedirPasta: (atual) => {
            const l = Downloads.lugares()
            menu.preparar(qsTr("Instalar em"), "", l.map(x => ({ nome: x.nome + "  •  " + qsTr("%1 livres").arg(painelLoja.tamanho(x.livre)), glifo: x.pasta === atual ? "certo" : "disco", acao: () => { painelLoja.pasta = x.pasta } })),
                          Math.max(0, l.findIndex(x => x.pasta === atual)))
            app.abrir(menu)
        }
    }
    PainelConta { id: conta; onFechar: app.fechar(conta) }
    PainelDetalhes { id: detalhes; onFechar: app.fechar(detalhes); onJogar: (i) => app.jogar(i); onAtualizar: (i) => { app.fechar(detalhes); app.atualizarJogo(i) } }
    FormExecutavel {
        id: form
        onFechar: app.fechar(form)
        onAvisar: (t) => aviso.mostrar(t, true)
        onPedirArquivo: (f, i, cb) => { navegador.preparar(f, i, cb); app.abrir(navegador) }
        onPedirProton: (atual) => app.escolherProton(atual, (v) => { form.versaoProton = v })
        onPedirCapa: (tipo, nome, cb) => { seletor.preparar(tipo, nome, cb); app.abrir(seletor) }
        onPedirTexto: (o) => { teclado.preparar(o); app.abrir(teclado) }
        onConfirmarDescarte: {
            menu.preparar(qsTr("Descartar as alterações?"), "", [{ nome: qsTr("Continuar editando"), glifo: "editar" },
                { nome: qsTr("Descartar"), glifo: "lixeira", perigo: true, acao: () => app.fechar(form) }])
            app.abrir(menu)
        }
        onSalvo: (id, nome, novo) => {
            if (form.categoria === "app") { apps.mostrar(id); app.aba = 4 }
            else { biblioteca.mostrar(id); inicio.idAtual = id; if (novo) app.aba = 1 }
            app.naBarra = false
            aviso.mostrar(novo ? qsTr("%1 foi adicionado.").arg(nome) : qsTr("%1 foi atualizado.").arg(nome))
        }
    }
    SeletorCapa {
        id: seletor
        onFechar: app.fechar(seletor)
        onAvisar: (t) => aviso.mostrar(t, true)
        onPedirTexto: (o) => { teclado.preparar(o); app.abrir(teclado) }
        onPedirArquivo: (cb) => { navegador.preparar("imagem", "", cb); app.abrir(navegador) }
        onPedirChave: app.pedirChaveCapas()
    }
    NavegadorArquivos { id: navegador; onFechar: app.fechar(navegador); onAvisar: (t) => aviso.mostrar(t, true) }
    PainelRegistro { id: registro; onFechar: app.fechar(registro) }
    PainelInstalar {
        id: instalador
        onFechar: app.fechar(instalador)
        onPedirMenu: (t, d, o, n) => { menu.preparar(t, d, o, n); app.abrir(menu) }
        onPedirTexto: (o) => { teclado.preparar(o); app.abrir(teclado) }
        onAvisar: (t, erro) => aviso.mostrar(t, erro)
    }
    CaixaEnergia { id: caixa; onFechar: app.fechar(caixa); onEscolhido: (a) => app.acaoDeEnergia(a) }
    MenuOpcoes { id: menu; onFechar: app.fechar(menu) }
    DialogoTela { id: confirmaTela; onFechar: app.fechar(confirmaTela) }
    DialogoOverclock { id: confirmaOc; onFechar: app.fechar(confirmaOc) }
    TecladoVirtual { id: teclado; onFechar: app.fechar(teclado) }

    FaixaAjuste { id: faixa; anchors { horizontalCenter: parent.horizontalCenter; bottom: rodape.top; bottomMargin: 22 } }
    Rodape {
        id: rodape
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        dicas: app.topo.dicas || []
    }
    Aviso {
        id: aviso
        anchors { horizontalCenter: parent.horizontalCenter; bottom: faixa.visible ? faixa.top : rodape.top; bottomMargin: 22 }
    }
}
