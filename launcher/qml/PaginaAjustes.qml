import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Configurações: categorias à esquerda, opções à direita. Cada opção é um objeto (ver LinhaAjuste).
FocusScope {
    id: raiz
    signal subir()
    signal pedirMenu(string titulo, string texto, var opcoes, int inicial)
    signal pedirTexto(var opcoes)
    signal pedirConta(var loja)
    signal pedirChaveCapas()
    signal pedirEnergia(string acao)
    signal pedirTerminal(string comando)
    signal pedirSaida()
    signal pedirApps()
    signal pedirSteam(string url)
    signal pedirImagem(var cb)
    signal pedirRecomp()
    signal avisar(string texto, bool erro)

    property int categoria: 0
    property int indice: -1          // -1 = foco nas categorias
    readonly property var categorias: [
        { id: "imagem", nome: qsTr("Imagem"), glifo: "tela" }, { id: "som", nome: qsTr("Som"), glifo: "som" },
        { id: "conexoes", nome: qsTr("Conexões"), glifo: "wifi" },
        { id: "controles", nome: qsTr("Controles"), glifo: "controle" }, { id: "desempenho", nome: qsTr("Desempenho"), glifo: "velocimetro" },
        { id: "armazenamento", nome: qsTr("Armazenamento"), glifo: "disco" },
        { id: "jogos", nome: qsTr("Jogos e downloads"), glifo: "baixar" }, { id: "contas", nome: qsTr("Contas"), glifo: "conta" },
        { id: "energia", nome: qsTr("Energia"), glifo: "sair" }, { id: "sistema", nome: qsTr("Sistema"), glifo: "info" }]
    readonly property string atual: categorias[categoria].id
    readonly property var linhas: { if (!visible) return []; Ajustes.revisao; return montar(atual) }
    readonly property var dado: indice >= 0 ? linhas[indice] || ({}) : ({})
    property string modo: ""         // página dentro da página: mover, limpar, tema, proton, proton:<fonte>
    property var caminho: []          // de onde veio cada página de dentro, para voltar ao mesmo lugar
    function irPara(m) { caminho = caminho.concat([escolhida]); modo = m }
    function voltarModo() {
        const de = caminho.length ? caminho[caminho.length - 1] : ""
        caminho = caminho.slice(0, -1)
        modo = modo.startsWith("proton:") ? "proton" : ""
        const i = de ? linhas.findIndex(l => l.nome === de) : -1
        if (i >= 0) indice = i
    }
    readonly property var dicas: indice < 0
        ? [{ b: "a", t: qsTr("Abrir") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]
        : [].concat(dado.tipo === "texto" ? [] : [{ b: "a", t: dado.tipo === "liga" ? qsTr("Ligar ou desligar") : dado.tipo === "lista" ? qsTr("Ver opções") : dado.dica || qsTr("Selecionar") }],
                    dado.x ? [{ b: "x", t: dado.x }] : [], [{ b: "b", t: modo ? qsTr("Voltar") : qsTr("Categorias") }])

    onLinhasChanged: {   // a lista encolheu: a seleção não pode ficar no vazio nem em um título
        if (indice >= 0 && escolhida && !(linhas[indice] && linhas[indice].nome === escolhida))
            for (let d = 1; d <= linhas.length; d++) for (const i of [indice + d, indice - d]) if (linhas[i] && linhas[i].nome === escolhida) { indice = i; return }
        if (indice >= linhas.length) indice = linhas.length ? proxima(linhas.length, -1) : -1
        else if (indice >= 0 && linhas[indice].tipo === "titulo") { const i = proxima(indice, -1); indice = i >= 0 ? i : proxima(indice, 1) }
        if (indice >= 0 && linhas[indice]) { escolhida = linhas[indice].nome; Qt.callLater(mostrar) }     // a lista foi refeita, e a rolagem pode ter ido junto
    }
    onAtualChanged: entrar()
    onVisibleChanged: { entrar(); if (!visible) indice = -1 }
    onModoChanged: { Hardware.observando = visible && (atual === "desempenho" || modo === "medidor"); rolagem.contentY = 0; if (indice >= 0) indice = proxima(-1, 1) }
    function entrar() {
        modo = ""
        caminho = []
        Hardware.observando = visible && atual === "desempenho"
        Consumo.observando = visible && atual === "desempenho"
        Bluetooth.observando = visible && atual === "conexoes"
        if (!visible) return
        if (atual === "som") Som.atualizar()
        else if (atual === "imagem") { Ampliador.procurar(); Telas.atualizar() }
        else if (atual === "conexoes") RedeLocal.atualizar()
        else if (atual === "energia") Energia.atualizar()
        else if (atual === "desempenho") { Overclock.atualizar(); Processador.atualizar(); Unidades.atualizar(); Memoria.atualizar(); pontosGpu = Overclock.pontosSalvos(); Ajudante.atualizar()
            // Lê na placa quantas unidades estão mesmo ligadas, se ninguém leu desde que o PC ligou.
            if (Ajudante.estado === "pronto" && Unidades.ferramenta && !Unidades.peloKernel && !Unidades.lidas) Ajudante.pedir({ op: "cu-ler" }, "", true)
        }
        else if (atual === "armazenamento") Armazenamento.atualizar()
        else if (atual === "sistema") { Protons.atualizar(); AntiCheat.procurar() }
        else if (atual === "jogos") Ajudante.atualizar()
        rolagem.contentY = 0
    }
    function abrir(id) { categoria = Math.max(0, categorias.findIndex(c => c.id === id)); indice = proxima(-1, 1) }

    // ---- Montagem das opções ----
    function liga(chave, nome, desc, padrao, extra) {
        const v = !!Ajustes.valor(chave, padrao)
        return Object.assign({ tipo: "liga", nome: nome, desc: desc, valor: v, mudar: () => Ajustes.definir(chave, !v) }, extra || {})
    }
    function lista(chave, nome, desc, ops, padrao, extra) {   // ops: [[valor, texto]]
        const v = Ajustes.valor(chave, padrao)
        return Object.assign({ tipo: "lista", nome: nome, desc: desc, valor: Math.max(0, ops.findIndex(o => o[0] === v)), opcoes: ops.map(o => o[1]), escolher: (i) => Ajustes.definir(chave, ops[i][0]) }, extra || {})
    }
    function titulo(t) { return { tipo: "titulo", nome: t } }
    function gb(b) { return (b / 1073741824).toFixed(1).replace(".", ",") }

    function montar(c) {
        return c === "imagem" ? imagem() : c === "som" ? som() : c === "conexoes" ? conexoes() : c === "controles" ? controles()
             : c === "desempenho" ? desempenho() : c === "armazenamento" ? armazenamento() : c === "jogos" ? jogos() : c === "contas" ? contas() : c === "energia" ? energia() : sistema()
    }
    // FSR 4.1 pelo OptiScaler
    readonly property var estadosFsr: ({ ligado: qsTr("Ligado"), pode: qsTr("Desligado"), anticheat: qsTr("Tem anti-cheat") })
    function fsr() {
        const a = Ampliador; a.revisao
        const l = [titulo(qsTr("FSR 4.1 nos jogos"))]
        if (a.baixando >= 0) l.push({ tipo: "texto", nome: qsTr("Baixando o OptiScaler"), glifo: "girando", valor: a.baixando + "%", bom: true })
        if (a.procurando && !a.jogos.length) return l.concat([{ tipo: "texto", nome: qsTr("Procurando jogos compatíveis..."), glifo: "girando" }])
        if (!a.jogos.length) l.push({ tipo: "texto", nome: qsTr("Nenhum jogo compatível instalado"), glifo: "info", desc: qsTr("Servem jogos de Windows que já têm DLSS, FSR 2, FSR 3 ou XeSS, sem anti-cheat.") })
        for (const j of a.jogos) l.push(j.estado === "anticheat"
            ? { tipo: "texto", nome: j.nome, glifo: "cadeado", valor: estadosFsr.anticheat, desc: qsTr("Trocar arquivos deste jogo poderia banir a sua conta.") }
            : { tipo: "liga", nome: j.nome, desc: j.estado === "ligado" ? qsTr("No jogo, escolha %1 nas opções de imagem. A tecla Insert abre o menu do OptiScaler.").arg(j.entrada) : qsTr("Usa o %1 do jogo.").arg(j.entrada), valor: j.estado === "ligado", mudar: () => mudarFsr(j) })
        if (a.jogos.some(j => j.estado === "ligado")) l.push({ tipo: "liga", nome: qsTr("Mostrar a marca do FSR 4 na tela"), desc: qsTr("Para conferir se ele está mesmo ativo. Depois, desligue."), valor: a.marca, mudar: () => { a.marca = !a.marca } })
        l.push({ tipo: "acao", nome: qsTr("Procurar de novo"), glifo: "atualizar", acao: () => a.procurar(true) })
        return l
    }
    function mudarFsr(j) {
        if (j.estado === "ligado") { Ampliador.desligar(j.id); return }
        pedirMenu(qsTr("Ligar o FSR 4.1 em %1?").arg(j.nome), qsTr("Usa o OptiScaler, um programa livre da comunidade, baixado do GitHub na primeira vez. Os arquivos trocados ganham cópia, e desligar traz tudo de volta. Use só em jogos sem partida online.")
                  + (Hardware.bc250 ? " " + qsTr("Na BC-250, o ganho depende do driver de vídeo: com o Mesa comum, o FSR 4 pode ficar mais lento que o FSR 3.") : ""), [
            { nome: qsTr("Agora não"), glifo: "certo" }, { nome: qsTr("Ligar"), glifo: "baixar", acao: () => Ampliador.ligar(j.id) }], 1)
    }
    // ---- Resolução de saída ----
    // Só o que o monitor aceita. A automática é a do próprio monitor.
    function mhzTela(h) { return qsTr("%1 Hz").arg(Math.round(h)) }
    function resolucao() {
        const t = Telas, vezes = (r) => r.replace("x", " x ")
        const l = [titulo(qsTr("Monitor"))]
        if (!t.atual) return l.concat([{ tipo: "texto", nome: qsTr("Não consegui ler o monitor"), glifo: "info", desc: qsTr("A resolução continua a do sistema.") }])
        l.push({ tipo: "texto", nome: t.monitor, glifo: "tela", valor: vezes(t.nativa) + "  ·  " + t.proporcao, desc: qsTr("Resolução e proporção reconhecidas automaticamente.") })
        if (!t.podeMudar) return l.concat([{ tipo: "texto", nome: qsTr("Resolução de saída"), valor: vezes(t.atual), desc: qsTr("Neste ambiente, a troca é feita nas configurações do sistema.") }])
        l.push({ tipo: "acao", nome: qsTr("Resolução de saída"), glifo: "tela", valor: t.automatica ? qsTr("Automática (%1)").arg(vezes(t.atual)) : vezes(t.atual), dica: qsTr("Mudar"),
            desc: t.naProxima ? qsTr("No modo de jogo, muda quando você sair dele e entrar de novo.") : qsTr("Se a imagem sumir, espere %1 segundos: ela volta sozinha.").arg(15), acao: () => escolherResolucao() })
        if (t.taxas.length > 1) l.push({ tipo: "acao", nome: qsTr("Taxa de atualização"), glifo: "velocimetro", valor: mhzTela(t.taxa), dica: qsTr("Mudar"), acao: () =>
            pedirMenu(qsTr("Taxa de atualização"), qsTr("Em %1. Quanto maior, mais suave o movimento.").arg(vezes(t.atual)), t.taxas.map(h => ({ nome: mhzTela(h), glifo: Math.abs(h - t.taxa) < 0.2 ? "certo" : "tela", acao: () => t.usar(t.atual, h) })), Math.max(0, t.taxas.findIndex(h => Math.abs(h - t.taxa) < 0.2))) })
        return l
    }
    function escolherResolucao() {
        const t = Telas, l = t.resolucoes.filter(r => !r.nativa)
        pedirMenu(qsTr("Resolução de saída"), qsTr("%1 aceita estas. A automática é a mais nítida.").arg(t.monitor), [{ nome: qsTr("Automática (%1, %2)").arg(t.nativa.replace("x", " x ")).arg(t.proporcao), glifo: t.automatica ? "certo" : "tela", acao: () => t.usar("") }]
            .concat(l.map(r => ({ nome: r.res.replace("x", " x ") + "  ·  " + r.proporcao, glifo: !t.automatica && r.res === t.atual ? "certo" : "tela", acao: () => t.usar(r.res) }))), t.automatica ? 0 : 1 + l.findIndex(r => r.res === t.atual))
    }
    // ---- Medidor de desempenho ----
    function medidor() {
        const sim = !!Ajustes.valor("medidor", false), fps = Quadros.disponivel
        return [titulo(qsTr("Medidor do CronOS")),
            liga("medidor", qsTr("Mostrar durante o jogo"), qsTr("Também dá para ligar e desligar no Painel Rápido, com o jogo aberto."), false),
            lista("medidorLugar", qsTr("Lugar na tela"), "", [["esquerda", qsTr("Em cima, à esquerda")], ["direita", qsTr("Em cima, à direita")], ["embaixo", qsTr("Embaixo, à esquerda")], ["barra", qsTr("Barra no topo")]], "esquerda"),
            lista("medidorTamanho", qsTr("Tamanho"), "", [[80, qsTr("Pequeno")], [100, qsTr("Médio")], [130, qsTr("Grande")]], 100),
            lista("medidorFundo", qsTr("Fundo"), "", [[0, qsTr("Sem fundo")], [45, qsTr("Leve")], [75, qsTr("Médio")], [100, qsTr("Cheio")]], 75),
            titulo(qsTr("O que mostrar")),
            liga("medeFps", qsTr("FPS"), fps ? "" : qsTr("Só no modo de jogo."), true),
            liga("medeGpuUso", qsTr("Uso da GPU"), Hardware.bc250 ? qsTr("A média do último segundo inteiro.") : "", true), liga("medeGpuClock", qsTr("Frequência da GPU"), "", true), liga("medeGpuCalor", qsTr("Temperatura da GPU"), "", false),
            liga("medeCpuUso", qsTr("Uso da CPU"), qsTr("A média de todas as threads. Um jogo que ocupa 5 de 16 aparece com uns 30%."), true),
            liga("medeCpuPico", qsTr("Thread mais ocupada da CPU"), qsTr("Perto de 100%, é o processador que está segurando o jogo, mesmo com o uso geral baixo."), false), liga("medeCpuClock", qsTr("Frequência da CPU"), qsTr("A média dos núcleos que estão trabalhando. Com um jogo aberto, é normal ficar perto do máximo."), true), liga("medeCpuCalor", qsTr("Temperatura da CPU"), "", false),
            liga("medeMemoria", qsTr("Memória"), Hardware.bc250 ? qsTr("Sistema e vídeo somados, porque na BC-250 a memória é uma só. Não conta a swap.") : qsTr("A do sistema e a de vídeo."), true),
            liga("medeSwap", qsTr("Swap"), qsTr("O que saiu da memória, comprimido (zRAM) ou no disco."), true),
            liga("medeConsumo", qsTr("Consumo"), Hardware.bc250 ? qsTr("CPU e GPU juntas, em watts, medido pela própria placa.") : qsTr("O da placa de vídeo, em watts. O processador não informa o dele sem administrador."), true),
            titulo(qsTr("Outro medidor")),
            lista("mangohud", "MangoHud", qsTr("Roda dentro do jogo, se estiver instalado. Vale para os próximos jogos que abrirem, também os da Steam."), [["", qsTr("Não")], ["fps", qsTr("Só FPS")], ["completo", qsTr("Completo")]], "")]
    }
    function imagem() { if (modo === "medidor") return medidor(); return resolucao().concat([titulo(qsTr("Nos jogos"))], telaDoJogo(), fsr()) }
    function telaDoJogo() {
        const gs = Janelas.gamescope, fora = { inativo: !gs, desc: qsTr("Funciona no modo de jogo (Gamescope).") }
        return [
            lista("fps", qsTr("Limite de quadros por segundo"), qsTr("Vale na hora, para qualquer jogo. Um limite que o PC mantém deixa o jogo mais liso e mais frio."),
                  [[0, qsTr("Sem limite")], [30, "30"], [40, "40"], [45, "45"], [60, "60"], [90, "90"], [120, "120"], [144, "144"]], 0, gs ? {} : fora),
            lista("filtro", qsTr("Ampliar jogos em resolução menor"), qsTr("Diminua a resolução dentro do jogo e deixe o FSR ampliar: fica mais rápido e quase igual."),
                  [[0, qsTr("Suave")], [3, "FSR"], [4, "NIS"], [1, qsTr("Pixels nítidos")]], 0, gs ? {} : fora),
            lista("nitidez", qsTr("Nitidez do FSR"), "", [[15, qsTr("Baixa")], [10, qsTr("Média")], [5, qsTr("Alta")], [0, qsTr("Máxima")]], 5, gs && Ajustes.valor("filtro", 0) >= 3 ? {} : { inativo: true }),
            { tipo: "acao", nome: qsTr("Desempenho na tela"), glifo: "velocimetro", desc: qsTr("FPS, uso, frequência, memória e consumo por cima do jogo."), valor: Ajustes.valor("medidor", false) ? qsTr("Ligado") : Ajustes.valor("mangohud", "") ? "MangoHud" : qsTr("Desligado"), dica: qsTr("Abrir"), acao: () => irPara("medidor") }]
    }
    function som() {
        const sons = !!Ajustes.valor("sons", true)
        const nossos = [titulo(qsTr("Sons do launcher")), liga("sons", qsTr("Sons ao navegar"), qsTr("Ao se mover e ao selecionar. Nunca tocam durante um jogo."), true)]
            .concat(sons ? [{ tipo: "barra", nome: qsTr("Volume dos sons"), glifo: "som", valor: Ajustes.valor("volumeSons", 40), min: 5, max: 100, passo: 5, sufixo: "%", mudar: (v) => Ajustes.definir("volumeSons", v) }] : [])
        if (!Som.disponivel) return [{ tipo: "texto", nome: qsTr("O sistema de som não respondeu"), desc: qsTr("Falta o pactl (pacote pulseaudio-utils ou libpulse), ou nenhuma saída de som está ligada.") }].concat(nossos)
        return [{ tipo: "barra", nome: qsTr("Volume"), glifo: Som.mudo ? "mudo" : "som", valor: Som.volume, min: 0, max: 100, passo: 5, sufixo: "%", mudar: (v) => Som.definirVolume(v) },
                { tipo: "liga", nome: qsTr("Mudo"), valor: Som.mudo, mudar: () => Som.alternarMudo() }, titulo(qsTr("Saída"))]
            .concat(Som.saidas.map(s => ({ tipo: "acao", nome: s.nome, glifo: s.id === Som.saida ? "certo" : "som", corGlifo: s.id === Som.saida ? "" + Tema.verde : "", valor: s.id === Som.saida ? qsTr("Em uso") : "", bom: true, acao: () => Som.definirSaida(s.id) })), nossos)
    }
    function conexoes() { return [titulo(qsTr("Internet"))].concat(rede(), [titulo(qsTr("Bluetooth"))], bluetooth()) }
    function rede() {
        if (!RedeLocal.disponivel) return [{ tipo: "texto", nome: qsTr("O NetworkManager não respondeu"), desc: qsTr("A internet pode estar funcionando, mas não dá para configurá-la por aqui.") }]
        const l = [{ tipo: "texto", nome: qsTr("Cabo de rede"), glifo: "cabo", valor: RedeLocal.cabo ? qsTr("Conectado") : qsTr("Desconectado"), bom: !!RedeLocal.cabo }]
        if (!RedeLocal.temWifi) return l.concat([{ tipo: "texto", nome: qsTr("Wi-Fi"), glifo: "semrede", valor: qsTr("Nenhum adaptador"), desc: qsTr("A BC-250 não tem Wi-Fi na placa: é preciso um adaptador USB.") }])
        l.push({ tipo: "liga", nome: qsTr("Wi-Fi"), glifo: "wifi", valor: RedeLocal.wifiLigado, mudar: () => RedeLocal.ligarWifi(!RedeLocal.wifiLigado) })
        if (!RedeLocal.wifiLigado) return l
        l.push({ tipo: "acao", nome: RedeLocal.procurando ? qsTr("Procurando...") : qsTr("Procurar redes"), glifo: "atualizar", acao: () => RedeLocal.atualizar(true) })
        l.push(titulo(qsTr("Redes por perto")))
        return l.concat(RedeLocal.redes.map(r => ({ tipo: "acao", nome: r.nome, glifo: r.protegida ? "cadeado" : "wifi", corGlifo: r.conectada ? "" + Tema.verde : "",
            valor: RedeLocal.conectando === r.nome ? qsTr("Conectando...") : r.conectada ? qsTr("Conectada") : r.salva ? qsTr("Salva  •  %1%").arg(r.sinal) : r.sinal + "%", bom: r.conectada, acao: () => usarRede(r) })))
    }
    function usarRede(r) {
        if (RedeLocal.conectando) return
        const senha = () => pedirTexto({ titulo: qsTr("Senha de %1").arg(r.nome), texto: "", senha: true, aoConcluir: (t) => { if (t) RedeLocal.conectar(r, t) } })
        if (r.conectada || r.salva) {
            pedirMenu(r.nome, "", [r.conectada ? { nome: qsTr("Desconectar"), glifo: "sair", acao: () => RedeLocal.desconectar() } : { nome: qsTr("Conectar"), glifo: "wifi", acao: () => RedeLocal.conectar(r) },
                { nome: qsTr("Esquecer esta rede"), glifo: "lixeira", perigo: true, acao: () => RedeLocal.esquecer(r.nome) }], 0)
        } else if (r.empresa) avisar(qsTr("Redes com usuário e senha (de empresa ou universidade) precisam ser configuradas no modo desktop."), true)
        else if (r.protegida) senha()
        else RedeLocal.conectar(r)
    }
    function bluetooth() {
        if (!Bluetooth.disponivel) return [{ tipo: "texto", id: "bluetooth", nome: qsTr("Nenhum Bluetooth encontrado"), desc: qsTr("A BC-250 não tem Bluetooth na placa: é preciso um adaptador USB.") }]
        const l = [{ tipo: "liga", id: "bluetooth", nome: qsTr("Bluetooth"), glifo: "bluetooth", valor: Bluetooth.ligado, mudar: () => Bluetooth.ligar(!Bluetooth.ligado) }]
        if (!Bluetooth.ligado) return l
        l.push({ tipo: "acao", nome: Bluetooth.procurando ? qsTr("Procurando...") : qsTr("Procurar aparelhos"), desc: qsTr("Deixe o aparelho em modo de pareamento. DualSense: Create + PS. Xbox: botão de parear, atrás."), glifo: "busca", acao: () => Bluetooth.procurar(!Bluetooth.procurando) })
        const linha = (d) => ({ tipo: "acao", nome: d.nome, glifo: d.tipo === "controle" ? "controle" : d.tipo === "som" ? "som" : "bluetooth", corGlifo: d.conectado ? "" + Tema.verde : "", bom: d.conectado,
            valor: Bluetooth.ocupado === d.id ? qsTr("Conectando...") : d.conectado ? qsTr("Conectado") + (d.bateria >= 0 ? "  •  " + d.bateria + "%" : "") : d.pareado ? qsTr("Desconectado") : "", acao: () => usarAparelho(d) })
        const meus = Bluetooth.aparelhos.filter(d => d.pareado), novos = Bluetooth.aparelhos.filter(d => !d.pareado)
        if (meus.length) l.push(titulo(qsTr("Seus aparelhos")))
        for (const d of meus) l.push(linha(d))
        if (novos.length) l.push(titulo(qsTr("Encontrados")))
        for (const d of novos) l.push(linha(d))
        return l
    }
    function usarAparelho(d) {
        if (!d.pareado) { Bluetooth.conectar(d.id); return }
        pedirMenu(d.nome, "", [d.conectado ? { nome: qsTr("Desconectar"), glifo: "sair", acao: () => Bluetooth.desconectar(d.id) } : { nome: qsTr("Conectar"), glifo: "bluetooth", acao: () => Bluetooth.conectar(d.id) },
            { nome: qsTr("Esquecer este aparelho"), glifo: "lixeira", perigo: true, acao: () => Bluetooth.esquecer(d.id) }], 0)
    }
    function controles() {
        const c = Controle.lista
        return (c.length ? c.map(x => ({ tipo: "acao", nome: x.nome, glifo: "controle", desc: qsTr("Selecione para fazer o controle vibrar."), dica: qsTr("Vibrar"), valor: x.bateria >= 0 ? qsTr("Bateria: %1").arg([qsTr("vazia"), qsTr("baixa"), qsTr("média"), qsTr("cheia"), qsTr("cheia")][x.bateria]) : qsTr("Conectado"), bom: x.bateria !== 0 && x.bateria !== 1, acao: () => Controle.vibrar() }))
                         : [{ tipo: "texto", nome: qsTr("Nenhum controle conectado"), glifo: "controle" }]).concat([
            { tipo: "acao", nome: qsTr("Conectar um controle sem fio"), glifo: "bluetooth", acao: () => { abrir("conexoes"); indice = Math.max(0, linhas.findIndex(l => l.id === "bluetooth")) } },
            liga("trocarAB", qsTr("Trocar os botões de confirmar e voltar"), qsTr("Só dentro do launcher. Use em controles com A e B na posição da Nintendo."), false),
            titulo(qsTr("Controle como mouse"))], Janelas.semMouse ? [{ tipo: "texto", nome: qsTr("O sistema não liberou o mouse virtual"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: qsTr("Falta permissão em /dev/uinput. Ela vem com o pacote steam-devices. Depois de instalar, reinicie o PC.") }] : [], [
            lista("velocidadeMouse", qsTr("Velocidade do ponteiro"), qsTr("Com o analógico no limite. Segure LT para andar mais devagar e acertar alvos pequenos."),
                  [[350, qsTr("Bem lenta")], [550, qsTr("Lenta")], [750, qsTr("Normal")], [1050, qsTr("Rápida")], [1500, qsTr("Bem rápida")]], 750)])
    }
    // ---- Desempenho ----
    // Tudo que muda o sistema passa pelo serviço de ajustes (Ajudante), que aplica, salva e faz valer ao ligar o PC.
    // O que a pessoa mudou e ainda não aplicou fica em sessao.pendentes: não some ao trocar de página nem ao voltar de um jogo.
    property var sessao: ({ pendentes: {} })
    signal pedirAjuste(var pedido, string titulo)
    signal pedirVersao()
    signal pedirAutorizacao()
    signal pedirInstalador()
    signal verPergunta()
    function pendente(k, padrao) { const v = sessao.pendentes[k]; return v === undefined ? padrao : v }
    function mudar(k, v) { const p = Object.assign({}, sessao.pendentes); p[k] = v; sessao.pendentes = p }
    function esquecer(chaves) { const p = Object.assign({}, sessao.pendentes); for (const k of chaves) delete p[k]; sessao.pendentes = p }
    readonly property var partesDoAjuste: ({ swap: ["swArquivo", "swZram", "swUso", "swComp"], cpu: ["cMhz", "cMv", "cGraus"], "cu-": ["cuAlvo"], "gpu-tensao": ["tPontos"] })
    Connections {
        target: Ajudante
        function onTerminou(op, ok) {
            if (ok) for (const k in partesDoAjuste) if (op.startsWith(k)) raiz.esquecer(partesDoAjuste[k])
            if (raiz.visible && raiz.atual === "desempenho") raiz.pontosGpu = Overclock.pontosSalvos()
        }
    }
    function perto(l, v) { return l.reduce((a, x, i) => Math.abs(x - v) < Math.abs(l[a] - v) ? i : a, 0) }

    // O que vem no começo de cada parte: o que está em andamento, o que falhou e o que voltou atrás.
    function situacao(ops) {
        const a = Ajudante, l = [], meu = (o) => !!o && ops.some(x => o.startsWith(x))
        if (a.titulo && meu(a.op)) l.push(a.pergunta.tipo
            ? { tipo: "acao", nome: qsTr("Em experiência: falta decidir se fica"), glifo: "relogio", corGlifo: "" + Tema.aviso, alerta: true, desc: qsTr("Já está valendo, mas ainda não foi salvo."), dica: qsTr("Decidir"), acao: () => verPergunta() }
            : /testar|continuar/.test(a.op) ? { tipo: "acao", nome: a.titulo, glifo: "girando", desc: qsTr("O andamento aparece embaixo. Você pode sair desta página."), dica: qsTr("Cancelar"), acao: () =>
                pedirMenu(qsTr("Cancelar o teste?"), qsTr("Tudo volta ao que era antes."), [{ nome: qsTr("Continuar testando"), glifo: "certo" }, { nome: qsTr("Cancelar o teste"), glifo: "sair", perigo: true, acao: () => a.cancelar() }], 0) }
            : { tipo: "texto", nome: a.titulo, glifo: "girando" })
        if (meu(a.erro.op)) l.push({ tipo: "acao", nome: qsTr("O último ajuste não deu certo"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: a.erro.texto, dica: qsTr("Entendi"), acao: () => a.limparErro() })
        return l
    }
    function voltaram(lista, chave, nome, dizer, acao) {
        return Ajudante.ocupado && Ajudante.titulo ? [] : lista.filter(d => d.chave === chave).map(d => ({ tipo: "acao", nome: nome, glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true,
            valor: qsTr("Salvo: %1  •  Valendo: %2").arg(dizer(d.salvo)).arg(dizer(d.real)), desc: d.motivo, dica: qsTr("Aplicar de novo"), acao: () => acao(d) }))
    }
    // O botão de aplicar de cada parte. "falta" = o que mudou, em palavras; vazio = nada a aplicar.
    function botaoAplicar(nome, falta, depois, acao, voltou) {
        const espera = Ajudante.ocupado && !!Ajudante.titulo
        return { tipo: "acao", nome: nome, glifo: "certo", inativo: !falta.length || espera, alerta: falta.length > 0 && !espera,
                 desc: espera ? (Ajudante.pergunta.tipo ? qsTr("Primeiro decida sobre o ajuste em experiência.") : qsTr("Espere o ajuste atual terminar.")) : falta.length ? qsTr("Ainda não aplicado: %1.").arg(falta.join(", ")) + (depois ? " " + depois : "") : voltou ? qsTr("O que está salvo não está valendo. Use Aplicar de novo, acima.") : qsTr("O que está acima já está aplicado."), acao: acao }
    }
    function pendencias() {
        const t = [], tem = (k) => partesDoAjuste[k].some(x => sessao.pendentes[x] !== undefined)
        if (mhz >= 0 || grau >= 0) t.push(qsTr("o clock da GPU"))
        if (tem("cu-")) t.push(qsTr("as unidades da GPU"))
        if (tem("gpu-tensao")) t.push(qsTr("a tensão da GPU"))
        if (tem("cpu")) t.push(qsTr("o clock da CPU"))
        if (tem("swap")) t.push(qsTr("a swap"))
        return t
    }
    function sairDoDesempenho() {
        const t = pendencias()
        if (!t.length) { indice = -1; return }
        pedirMenu(qsTr("Você mudou e não aplicou"), qsTr("Falta aplicar: %1. Sem aplicar, nada muda no PC.").arg(t.join(", ")), [
            { nome: qsTr("Voltar e aplicar"), glifo: "certo" },
            { nome: qsTr("Descartar as mudanças"), glifo: "lixeira", acao: () => { sessao.pendentes = ({}); mhz = -1; grau = -1; indice = -1 } },
            { nome: qsTr("Deixar para depois"), glifo: "relogio", acao: () => { indice = -1 } }], 0)
    }

    // O que serve para qualquer computador fica depois do que é da BC-250.
    function desempenho() {
        const a = Ajudante, l = []
        if (a.estado === "ausente") l.push({ tipo: "acao", nome: qsTr("Autorizar os ajustes deste PC"), glifo: "cadeado", corGlifo: "" + Tema.destaque, dica: qsTr("Autorizar"), acao: () => pedirAutorizacao(),
            desc: qsTr("Digite a senha uma única vez. Depois, os botões desta página aplicam direto, sem Terminal e sem senha, e o que você salvar vale sempre que o PC ligar.") })
        else if (a.estado === "antigo") l.push({ tipo: "acao", nome: qsTr("Atualizar o serviço de ajustes"), glifo: "atualizar", corGlifo: "" + Tema.destaque, desc: qsTr("Esta versão do launcher traz um serviço mais novo. Pede a senha mais uma vez."), acao: () => pedirAutorizacao() })
        return l.concat(placa(), swap(), memoriaDaSteam())
    }
    function placa() {
        const o = Overclock, e = o.estado
        if (e === "outra") return [{ tipo: "texto", nome: qsTr("Overclock só na BC-250"), glifo: "chip", desc: qsTr("Este computador tem outra placa. O monitor acima funciona normalmente.") }]
        return clockDaGpu().concat(cus(), e === "pronto" || e === "parado" ? avancado() : [], cpu())
    }
    // Só mudam quando o valor muda, e não a cada medição: a lista não é refeita à toa.
    readonly property bool clockErrado: !!Hardware.leituras.clockErrado
    readonly property bool clockCorrigido: !!Hardware.leituras.clockCorrigido
    property int mhz: -1             // clock e temperatura da GPU, no perfil manual, ainda não aplicados
    property int grau: -1
    property var pontosGpu: []       // a tabela de tensão que está no arquivo do governador
    function clockDaGpu() {
        const o = Overclock, e = o.estado, s = Ajudante.salvos.gpu || ({}), l = [titulo(qsTr("Clock da GPU"))]
        if (o.aviso) l.push({ tipo: "acao", nome: qsTr("Aviso"), desc: o.aviso, alerta: true, glifo: "alerta", corGlifo: "" + Tema.aviso, dica: qsTr("Entendi"), acao: () => o.limparAviso() })
        l.push(...situacao(["gpu-perfil", "gpu-reaplicar", "gpu-clock", "governador"]))
        if (e === "procurando") return l.concat([{ tipo: "texto", nome: qsTr("Procurando o governador da GPU...") }])
        if (e === "ausente") {
            const cmd = o.comandoInstalar()
            return l.concat([{ tipo: "texto", nome: qsTr("Falta o governador da GPU"), glifo: "alerta", desc: qsTr("Sem ele a GPU fica presa em uma frequência baixa, e não dá para ajustar nada. O programa é o cyan-skillfish-governor-smu.") },
                cmd === "servico" ? { tipo: "acao", nome: qsTr("Instalar o governador"), glifo: "baixar", desc: qsTr("Baixa do repositório do autor. No Bazzite leva alguns minutos e pede para reiniciar."), acao: () => pedirAjuste({ op: "governador-instalar" }, qsTr("Instalando o governador da GPU")) }
                : cmd ? { tipo: "acao", nome: qsTr("Instalar pelo Terminal"), desc: qsTr("Nesta distro, o pacote vem do AUR e precisa ser instalado pelo Terminal."), glifo: "terminal", acao: () => pedirTerminal(cmd) }
                      : { tipo: "texto", nome: qsTr("Como instalar"), valor: "github.com/filippor/cyan-skillfish-governor" }])
        }
        if (e === "parado") return l.concat([{ tipo: "acao", nome: qsTr("Ligar o governador da GPU"), glifo: "certo", alerta: true, desc: qsTr("Ele está instalado, mas não responde. Sem ele não dá para ajustar a GPU."), acao: () => pedirAjuste({ op: "governador-ligar" }, qsTr("Ligando o governador da GPU")) },
            { tipo: "acao", nome: qsTr("Procurar de novo"), glifo: "atualizar", acao: () => o.atualizar() }])
        l.push(...voltaram(o.divergencias, "gpu", qsTr("O clock da GPU voltou atrás"), x => x + " MHz", () => pedirAjuste({ op: "gpu-reaplicar" }, qsTr("Aplicando o clock da GPU"))))
        if (clockErrado) l.push(clockCorrigido
            ? { tipo: "texto", nome: qsTr("O clock da GPU não pôde ser lido"), glifo: "alerta", desc: qsTr("A correção do governador está ligada, mas a placa ainda informa um valor impossível. Tente atualizar o cyan-skillfish-governor-smu.") }
            : { tipo: "acao", nome: qsTr("Corrigir a leitura do clock da GPU"), glifo: "ferramenta", desc: qsTr("Com os 8 núcleos ligados, o driver lê o clock no lugar errado. O governador sabe corrigir, e vale também para o MangoHud."), acao: () => pedirAjuste({ op: "gpu-clock" }, qsTr("Corrigindo a leitura do clock da GPU")) })
        l.push(s.max ? { tipo: "texto", nome: qsTr("Ao ligar o PC"), glifo: "certo", corGlifo: "" + Tema.verde, bom: true, valor: qsTr("Até %1 MHz").arg(s.max) }
             : Ajudante.estado === "ausente" && o.perfil !== "padrao" ? { tipo: "texto", nome: qsTr("Ao ligar o PC"), glifo: "alerta", alerta: true, valor: qsTr("Padrão"), desc: qsTr("Sem autorizar os ajustes, este perfil só vale depois que o launcher abre.") }
             : { tipo: "texto", nome: qsTr("Ao ligar o PC"), glifo: "chip", valor: qsTr("Padrão do governador") })
        const perfis = [["silencioso", qsTr("Silencioso"), qsTr("Até 1500 MHz e 75 graus. Mais frio e quieto.")], ["padrao", qsTr("Padrão"), qsTr("Como o governador vem configurado.")],
                        ["desempenho", qsTr("Desempenho"), qsTr("Até %1 MHz. Pede boa refrigeração.").arg(Math.min(2000, o.permitidoMax))], ["manual", qsTr("Manual"), qsTr("Você escolhe a frequência e a temperatura.")]]
        for (const p of perfis) l.push({ tipo: "acao", nome: p[1], desc: p[2], glifo: o.perfil === p[0] ? "certo" : "velocimetro", corGlifo: o.perfil === p[0] ? "" + Tema.verde : "", bom: true, valor: o.perfil === p[0] ? qsTr("Em uso, até %1 MHz").arg(o.maximo) : "", dica: qsTr("Aplicar"),
                                          acao: () => p[0] === "manual" ? o.testar("manual", o.maximo, o.limiteTemp || 80) : o.testar(p[0]) })
        if (o.perfil === "manual") {
            const m = mhz >= 0 ? mhz : o.maximo, g = grau >= 0 ? grau : (o.limiteTemp || 80)
            l.push({ tipo: "barra", nome: qsTr("Frequência máxima"), valor: m, min: o.permitidoMin, max: o.permitidoMax, passo: 25, sufixo: " MHz", mudar: (v) => { mhz = v } })
            l.push({ tipo: "barra", nome: qsTr("Reduzir ao chegar em"), valor: g, min: 65, max: 85, passo: 1, sufixo: " °C", mudar: (v) => { grau = v } })
            l.push(botaoAplicar(qsTr("Aplicar clock da GPU"), m !== o.maximo || g !== o.limiteTemp ? [qsTr("até %1 MHz e %2 graus").arg(m).arg(g)] : [], "", () => o.testar("manual", m, g), o.divergencias.some(d => d.chave === "gpu")))
        }
        return l
    }

    // ---- Unidades da GPU ----
    readonly property int cuTempo: { Ajustes.revisao; return Ajustes.valor("cuTempo", 60) }
    function tempoCu(s) { return s < 90 ? qsTr("1 minuto") : qsTr("%1 minutos").arg(Math.round(s / 60)) }
    function cus() {
        const u = Unidades, ligadas = u.lidas || Hardware.gpu.unidades || 24, l = [titulo(qsTr("Unidades da GPU (CUs)"))]
        if (u.peloKernel) return l.concat([{ tipo: "texto", nome: qsTr("Todas ligadas pelo kernel"), glifo: "certo", corGlifo: "" + Tema.verde, valor: qsTr("%1 de 40").arg(ligadas), bom: true, desc: qsTr("O kernel deste sistema já libera as unidades sozinho. Não há o que mudar aqui.") }])
        l.push(...situacao(["cu-"]))
        if (u.interrompido && !(Ajudante.ocupado && Ajudante.titulo)) l.push({ tipo: "acao", nome: qsTr("Continuar o teste interrompido"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: qsTr("O PC desligou durante o teste das unidades. O par que estava em teste fica marcado como ruim, e a procura segue com os outros."), acao: () => pedirAjuste({ op: "cu-continuar", segundos: cuTempo }, qsTr("Testando as unidades da GPU")) })
        l.push(...voltaram(u.divergencias, "cus", qsTr("As unidades da GPU voltaram atrás"), x => qsTr("%1 CUs").arg(x), () => pedirAjuste({ op: "cu-reaplicar" }, qsTr("Ligando as unidades da GPU"))))
        l.push({ tipo: "texto", nome: qsTr("Ligadas agora"), glifo: "chip", valor: qsTr("%1 de 40").arg(ligadas), bom: ligadas > 24 })
        // O driver conta as unidades uma vez só, quando o PC liga. É esse número que o LACT e os outros programas mostram.
        const contadas = Hardware.gpu.contadas || 0
        if (contadas && ligadas > 24) l.push({ tipo: "texto", nome: qsTr("Contadas pelo driver"), glifo: contadas === ligadas ? "certo" : "info", corGlifo: contadas === ligadas ? "" + Tema.verde : "", bom: contadas === ligadas, valor: qsTr("%1 de 40").arg(contadas),
            desc: contadas === ligadas ? qsTr("É o número que o LACT e outros programas mostram.") : qsTr("É o número que o LACT mostra. O driver conta só ao ligar o PC, antes de as outras entrarem.") + (u.salvoNoKernel ? " " + qsTr("Depois de reiniciar, ele conta %1.").arg(u.salvas) : "") })
        if (u.ganho && u.aprovadas > 24) l.push({ tipo: "texto", nome: qsTr("Velocidade medida"), glifo: u.rendeu ? "velocimetro" : "alerta", corGlifo: u.rendeu ? "" : "" + Tema.aviso, alerta: !u.rendeu, bom: u.rendeu, valor: qsTr("%1 vez a das 24").arg(u.ganho.toFixed(2).replace(".", ",")),
            desc: u.rendeu ? qsTr("Em cálculo puro, com %1 unidades, no último teste. Nos jogos o ganho é menor.").arg(u.aprovadas) : qsTr("As %1 unidades aceitaram ligar, mas a placa quase não ficou mais rápida. Para voltar, escolha 24 abaixo e aplique.").arg(u.aprovadas) })
        l.push({ tipo: "texto", nome: qsTr("Ao ligar o PC"), glifo: u.salvas ? "certo" : "chip", corGlifo: u.salvas ? "" + Tema.verde : "", valor: u.salvas ? qsTr("%1 de 40").arg(u.salvas) : qsTr("24, de fábrica"), bom: u.salvas > 0 })
        const ops = [], tempos = [60, 180, 600]
        for (let i = 24; i <= u.maximo; i += 2) ops.push(i)
        const n = Math.min(pendente("cuAlvo", u.salvas || u.maximo), u.maximo)
        l.push({ tipo: "lista", nome: qsTr("Quantas unidades"), desc: qsTr("Menos unidades gastam menos energia e esquentam menos."), valor: ops.indexOf(n), opcoes: ops.map(x => x === 24 ? qsTr("24, de fábrica") : qsTr("%1 CUs").arg(x)), escolher: (i) => mudar("cuAlvo", ops[i]) })
        l.push({ tipo: "lista", nome: qsTr("Duração do teste"), desc: qsTr("Um teste mais longo acha defeitos que só aparecem com a placa quente."), valor: Math.max(0, tempos.indexOf(cuTempo)), opcoes: tempos.map(tempoCu), escolher: (i) => Ajustes.definir("cuTempo", tempos[i]) })
        const testar = (quantas, todas) => pedirMenu(qsTr("Ligar %1 CUs e testar?").arg(quantas), qsTr("Mede a velocidade com as 24 de fábrica, liga as outras e ocupa a placa com contas conferidas por %1. No fim, mostra o ganho. Se alguma errar, procura sozinho quais pares têm defeito (até 8 minutos) e deixa só os bons.\n\nA tela pode piscar e o PC pode travar. Feche os jogos e salve o que estiver aberto. Se travar, desligue e ligue: nada fica salvo, e o teste continua de onde parou.").arg(tempoCu(cuTempo)) + (u.ferramenta ? "" : "\n\n" + qsTr("Na primeira vez, baixa o programa que liga as unidades (bc250-cu-live-manager), do GitHub do autor.")), [
            { nome: qsTr("Agora não"), glifo: "certo" }, { nome: qsTr("Desbloquear e testar"), glifo: "velocimetro", acao: () => pedirAjuste({ op: "cu-testar", cus_: quantas, segundos: cuTempo, todas: !!todas }, qsTr("Testando %1 CUs").arg(quantas)) }], 1)
        if (u.salvas > 24 && !u.ganho && !Ajudante.ocupado) l.splice(1, 0, { tipo: "acao", nome: qsTr("Meça o ganho das unidades"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, dica: qsTr("Testar"), acao: () => testar(u.salvas),
            desc: qsTr("Elas passaram em um teste antigo, que não media a velocidade.") + (u.podeKernel ? " " + qsTr("O novo mede, e passa a ligá-las pelo kernel, para o LACT também mostrar %1.").arg(u.salvas) : "") })
        const igual = n === ligadas && n === (u.salvas || 24)
        l.push(n === 24 ? botaoAplicar(qsTr("Aplicar unidades da GPU"), igual ? [] : [qsTr("voltar às 24 de fábrica")], "", () => pedirAjuste({ op: "cu-fabrica" }, qsTr("Voltando às 24 CUs de fábrica")))
                        : botaoAplicar(qsTr("Desbloquear unidades da GPU"), igual ? [] : [qsTr("%1 CUs").arg(n)], qsTr("Testa antes e avisa se algum par tiver defeito."), () => testar(n)))
        if (igual && n > 24 && u.ganho && !Ajudante.ocupado) l.push({ tipo: "acao", nome: qsTr("Testar de novo"), glifo: "velocimetro", desc: qsTr("Repete o teste com as %1 e mede a velocidade outra vez.").arg(n), acao: () => testar(n) })
        // Ninguém mexeu ainda: é um convite, e não uma mudança esquecida.
        if (!igual && !u.salvas && sessao.pendentes.cuAlvo === undefined) Object.assign(l[l.length - 1], { alerta: false, desc: n === ligadas ? qsTr("Estão ligadas só até reiniciar. Teste de novo para usar sempre.") : qsTr("De %1 para %2 CUs. Testa antes e avisa se algum par tiver defeito.").arg(ligadas).arg(n) })
        if (u.ruins.length) l.push({ tipo: "acao", nome: qsTr("Pares com defeito nesta placa"), glifo: "alerta", corGlifo: "" + Tema.aviso, desc: u.ruins.join(", ") + ".", dica: qsTr("Testar todas de novo"), acao: () => testar(40, true) })
        return l
    }

    // ---- GPU: tensão ----
    readonly property string modoTensao: { Ajustes.revisao; return Ajustes.valor("tensaoModo", "maximo") }
    function curva(pontos) { return pontos.map(p => p.mhz + ": " + p.mv).join("  •  ") }
    function avancado() {
        const l = [titulo(qsTr("Tensão da GPU"))], salvos = pontosGpu, o = Overclock
        if (!salvos.length) return []
        const p = pendente("tPontos", salvos), fim = p[p.length - 1], soMax = modoTensao === "maximo", guardada = Ajudante.salvos.tensao || ({}), lidas = guardada.lidas || ({})
        const mesma = (a, b) => JSON.stringify(a) === JSON.stringify(b), opcoes = (de, atual) => { const t = []; for (let v = de; v <= 1125; v += 5) t.push(v); if (t.indexOf(atual) < 0) { t.push(atual); t.sort((a, b) => a - b) } return t }
        l.push(...situacao(["gpu-tensao"]), ...voltaram(o.divergencias, "tensao", qsTr("A tensão da GPU voltou atrás"), x => x + " mV", () => mudar("tPontos", (guardada.pontos || []).map(x => ({ mhz: x[0], mv: x[1] })))))
        const baixos = salvos.filter(x => x.mv < o.padrao(x.mhz))
        if (baixos.length && !Ajudante.ocupado) l.push({ tipo: "acao", nome: qsTr("A tensão está abaixo da padrão"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, dica: qsTr("Voltar à padrão"), acao: voltarTensao,
            desc: qsTr("%1 pontos usam menos do que a tabela do governador. É a causa mais comum de artefatos na tela.").arg(baixos.length) })
        l.push({ tipo: "lista", nome: qsTr("Como ajustar"), valor: soMax ? 0 : 1, opcoes: [qsTr("Só a máxima"), qsTr("Ponto a ponto")], escolher: (i) => Ajustes.definir("tensaoModo", i ? "pontos" : "maximo"),
            desc: soMax ? qsTr("Você escolhe a tensão da frequência máxima, e as outras acompanham a curva padrão.") : qsTr("Cada safe point do config.toml, separado.") })
        const topos = [2000, 2050, 2100, 2150, 2200, 2230], topoSalvo = salvos[salvos.length - 1].mhz
        for (const t of [topoSalvo, fim.mhz]) if (topos.indexOf(t) < 0) topos.push(t)
        topos.sort((a, b) => a - b)
        const refazer = (lista) => mudar("tPontos", lista)
        l.push({ tipo: "lista", nome: qsTr("Frequência máxima"), desc: fim.mhz > 2000 ? qsTr("Acima de 2000 MHz o calor cresce muito. 2230 MHz é o limite do que a comunidade recomenda no ar.") : "", alerta: fim.mhz > 2000, valor: topos.indexOf(fim.mhz), opcoes: topos.map(x => x + " MHz"), escolher: (i) => {
            const base = topos[i] <= topoSalvo ? o.comTopo(salvos, topos[i]) : o.comTopo(p, topos[i])
            refazer(soMax ? o.soMaximo(base, Math.max(o.padrao(topos[i]), base[base.length - 1].mv)) : base) } })
        const alta = qsTr("Acima de 1085 mV o chip se desgasta mais depressa, e esquenta bem mais.")
        if (soMax) {
            const vs = opcoes(o.padrao(fim.mhz), fim.mv)
            l.push({ tipo: "lista", nome: qsTr("Tensão em %1 MHz").arg(fim.mhz), desc: fim.mv > 1085 ? alta : qsTr("A padrão é %1 mV.").arg(o.padrao(fim.mhz)) + (lidas[fim.mhz] ? " " + qsTr("No último teste, a placa usou %1 mV.").arg(lidas[fim.mhz]) : ""), alerta: fim.mv > 1085,
                valor: vs.indexOf(fim.mv), opcoes: vs.map(x => x + " mV"), escolher: (i) => refazer(o.soMaximo(p, vs[i])) })
            l.push({ tipo: "texto", nome: qsTr("Todos os pontos"), glifo: "info", desc: curva(p) })
        } else p.forEach((x, n) => {
            const vs = opcoes(700, x.mv), pad = o.padrao(x.mhz)
            l.push({ tipo: "lista", nome: x.mhz + " MHz", alerta: x.mv < pad || x.mv > 1085, desc: x.mv > 1085 ? alta : (x.mv < pad ? qsTr("Abaixo da padrão, que é %1 mV: pode dar artefatos.").arg(pad) : qsTr("Padrão: %1 mV.").arg(pad)) + (lidas[x.mhz] ? " " + qsTr("Lida no último teste: %1 mV.").arg(lidas[x.mhz]) : ""),
                valor: vs.indexOf(x.mv), opcoes: vs.map(v => v + " mV"), escolher: (i) => refazer(o.trocar(p, n, vs[i])) })
        })
        const tempos = [10, 20, 60], iT = Math.max(0, tempos.indexOf(Ajustes.valor("tensaoTempo", 20))), total = Math.max(1, Math.round((p.length + 2) * (tempos[iT] + 2) / 60))
        l.push({ tipo: "lista", nome: qsTr("Tempo em cada ponto"), desc: qsTr("O último fica o triplo. Ao todo, uns %1 min.").arg(total), valor: iT, opcoes: tempos.map(x => qsTr("%1 segundos").arg(x)), escolher: (i) => Ajustes.definir("tensaoTempo", tempos[i]) })
        const testar = () => pedirMenu(qsTr("Testar a tensão?"), qsTr("Prende a GPU em cada frequência, com carga, e confere contas e desenhos para achar artefatos. Se um ponto falhar, sobe de 5 em 5 mV até passar. No fim, mostra a tensão lida e a recomendada.\n\nA tela pode piscar, e o PC pode travar: feche os jogos e salve o que estiver aberto. Se travar, desligue e ligue. Nada fica salvo antes de você confirmar."), [
            { nome: qsTr("Agora não"), glifo: "certo" }, { nome: qsTr("Testar"), glifo: "velocimetro", acao: () => pedirAjuste({ op: "gpu-tensao", modo: modoTensao, pontos: p.map(x => [x.mhz, x.mv]), segundos: tempos[iT] }, qsTr("Testando a tensão da GPU")) }], 1)
        const igual = mesma(p, salvos)
        l.push(botaoAplicar(qsTr("Testar e aplicar a tensão"), igual ? [] : [qsTr("%1 mV em %2 MHz").arg(fim.mv).arg(fim.mhz)], qsTr("Testa antes."), testar, o.divergencias.some(d => d.chave === "tensao")))
        if (igual && !Ajudante.ocupado) l.push({ tipo: "acao", nome: qsTr("Testar a tensão de agora"), glifo: "velocimetro", desc: qsTr("Confere a tabela em uso e mostra a recomendada para esta placa."), acao: testar })
        if (!Ajudante.ocupado && !mesma(salvos, o.soMaximo(o.comTopo(salvos, 2000), 960))) l.push({ tipo: "acao", nome: qsTr("Voltar à tensão padrão"), glifo: "atualizar", desc: qsTr("A tabela do governador, até 2000 MHz. Não precisa de teste."), acao: voltarTensao })
        return l
    }
    function voltarTensao() {
        pedirMenu(qsTr("Voltar à tensão padrão?"), qsTr("A GPU passa a usar a tabela que vem com o governador, até 2000 MHz com 960 mV. Vale agora e ao ligar o PC."), [{ nome: qsTr("Cancelar"), glifo: "certo" },
            { nome: qsTr("Voltar à padrão"), glifo: "atualizar", acao: () => pedirAjuste({ op: "gpu-tensao-padrao" }, qsTr("Voltando à tensão padrão")) }], 1)
    }

    // ---- CPU ----
    function cpu() {
        const p = Processador, a = p.ajuste, s = Ajudante.salvos.cpu || ({}), faixa = (de, ate, passo) => { const l = []; for (let i = de; i <= ate; i += passo) l.push(i); return l }
        const mhzs = faixa(3500, 4200, 50), mvs = faixa(950, 1300, 25), graus = faixa(70, 90, 5)
        const mhzSalvo = mhzs[perto(mhzs, a.mhz || 3500)], mvSalvo = mvs[perto(mvs, s.mv || 1275)], grausSalvo = graus[perto(graus, a.graus || 85)]
        const m = pendente("cMhz", mhzSalvo), v = pendente("cMv", mvSalvo), g = pendente("cGraus", grausSalvo)
        const l = [titulo(qsTr("Clock da CPU"))]
        if (p.aviso) l.push({ tipo: "acao", nome: qsTr("Aviso"), desc: p.aviso, alerta: true, glifo: "alerta", corGlifo: "" + Tema.aviso, dica: qsTr("Entendi"), acao: () => p.limparAviso() })
        l.push(...situacao(["cpu"]), ...voltaram(p.divergencias, "cpu", qsTr("O clock da CPU voltou atrás"), x => x + " MHz", (d) => d.salvo === a.mhz ? pedirAjuste({ op: "cpu-reaplicar" }, qsTr("Aplicando o clock da CPU")) : mudar("cMhz", mhzs[perto(mhzs, d.salvo)])))
        // Até a 1.5.0, a carga do teste era leve demais: o que passou nela não prova que o clock é estável.
        const fraco = a.mhz > 3500 && s.mhz === a.mhz && !s.teste && !Ajudante.ocupado
        l.push(a.mhz ? { tipo: "texto", nome: qsTr("Ao ligar o PC"), glifo: "certo", corGlifo: "" + Tema.verde, bom: true, valor: a.mhz + " MHz", desc: qsTr("Tensão estimada em %1 mV e limite de %2 graus.").arg(a.mv).arg(a.graus) }
                     : { tipo: "texto", nome: qsTr("Ao ligar o PC"), glifo: "chip", valor: qsTr("Padrão, 3500 MHz") })
        l.push({ tipo: "lista", nome: qsTr("Clock máximo"), desc: m > 4000 ? qsTr("Acima de 4000 MHz poucas placas ficam estáveis.") : "", alerta: m > 4000, valor: mhzs.indexOf(m), opcoes: mhzs.map(x => x + " MHz"), escolher: (i) => mudar("cMhz", mhzs[i]) })
        l.push({ tipo: "lista", nome: qsTr("Tensão máxima"), desc: v > 1275 ? qsTr("O recomendado é 1275 mV. Tensão alta desgasta e pode queimar o processador.") : qsTr("O teste para antes de passar deste valor."), alerta: v > 1275, valor: mvs.indexOf(v), opcoes: mvs.map(x => x + " mV"), escolher: (i) => mudar("cMv", mvs[i]) })
        l.push({ tipo: "lista", nome: qsTr("Temperatura máxima"), desc: qsTr("O teste para se chegar nela, e depois a CPU reduz o clock sozinha nesse ponto."), valor: graus.indexOf(g), opcoes: graus.map(x => x + " °C"), escolher: (i) => mudar("cGraus", graus[i]) })
        const duracoes = [1, 5, 15, 30], iD = Math.max(0, duracoes.indexOf(Ajustes.valor("cpuMinutos", 5)))
        l.push({ tipo: "lista", nome: qsTr("Duração do teste"), desc: qsTr("Tempo com todos os núcleos no clock máximo, em carga total, depois da subida. Quanto mais longo, mais confiável."), valor: iD, opcoes: duracoes.map(x => qsTr("%1 min").arg(x)), escolher: (i) => Ajustes.definir("cpuMinutos", duracoes[i]) })
        const cargas = ["normal", "maxima"], iC = Math.max(0, cargas.indexOf(Ajustes.valor("cpuCarga", "normal"))), carga = cargas[iC]
        l.push({ tipo: "lista", nome: qsTr("Carga do teste"), desc: iC ? qsTr("Contas vetoriais pesadas, como as do Prime95. Esquenta bem mais do que qualquer jogo.") : qsTr("A mesma conta do teste do BC-250 Control Center, em todos os núcleos."), valor: iC, opcoes: [qsTr("Normal"), qsTr("Máxima")], escolher: (i) => Ajustes.definir("cpuCarga", cargas[i]) })
        const minutos = duracoes[iD] + Math.max(1, Math.round((Math.ceil((m - 3400) / 100) * 11 + 15) / 60))
        const testar = () => pedirMenu(qsTr("Testar e aplicar %1 MHz?").arg(m), qsTr("Sobe de 100 em 100 MHz com no máximo %1 mV e %2 graus. Depois, fica %3 min com todos os núcleos no máximo. Ao todo, uns %4 min. O PC pode travar durante o teste: feche os jogos e salve o que estiver aberto. Se travar, desligue e ligue.").arg(v).arg(g).arg(duracoes[iD]).arg(minutos) + (carga === "maxima" ? "\n\n" + qsTr("Com a carga máxima, a CPU esquenta bem mais do que em qualquer jogo. Um clock bom para jogar pode não passar.") : ""), [
                { nome: qsTr("Agora não"), glifo: "certo" }, { nome: qsTr("Testar e aplicar"), glifo: "velocimetro", acao: () => pedirAjuste({ op: "cpu-testar", mhz: m, mv: v, graus: g, minutos: duracoes[iD], carga: carga }, qsTr("Testando a CPU até %1 MHz").arg(m)) }], 1)
        if (fraco) l.splice(1, 0, { tipo: "acao", nome: qsTr("Refaça o teste da CPU"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: qsTr("Os %1 MHz passaram em um teste de uma versão antiga, que exigia pouco do processador. O novo ocupa todos os núcleos de verdade.").arg(a.mhz), dica: qsTr("Testar"), acao: testar })
        l.push(botaoAplicar(qsTr("Aplicar clock da CPU"), m !== mhzSalvo || v !== mvSalvo || g !== grausSalvo ? [qsTr("%1 MHz, até %2 mV e %3 graus").arg(m).arg(v).arg(g)] : [], qsTr("Testa antes, em carga máxima."), testar, p.divergencias.length > 0))
        if (a.mhz && m === mhzSalvo && v === mvSalvo && g === grausSalvo && !Ajudante.ocupado) l.push({ tipo: "acao", nome: qsTr("Testar de novo"), glifo: "velocimetro", desc: qsTr("Repete o teste em %1 MHz, com a duração escolhida.").arg(m), acao: testar })
        if (a.mhz) l.push({ tipo: "acao", nome: qsTr("Voltar a CPU ao padrão de fábrica"), glifo: "atualizar", desc: qsTr("Tira o ajuste agora e ao ligar o PC, mesmo se ele foi feito em outro programa."), acao: () => pedirAjuste({ op: "cpu-fabrica" }, qsTr("Voltando a CPU ao padrão de fábrica")) })
        return l
    }

    property bool opcoesNaSteam: OpcoesSteam.ativo()
    // ---- Memória da Steam ----
    function memoriaDaSteam() {
        if (!Steam.instalada) return []
        const s = SteamLeve, m = s.medida, l = [titulo(qsTr("Memória da Steam"))], mb = (b) => Math.round(b / 1048576) + " MB"
        const nomes = { parado: qsTr("Automático"), ativo: qsTr("Ligado"), semSwap: qsTr("Falta swap"), misturada: qsTr("Na próxima vez"), semSuporte: qsTr("Não disponível") }
        const textos = { parado: qsTr("Com a Steam em segundo plano, o que ela não está usando vai para a swap sozinho."), ativo: qsTr("O que a Steam não está usando está na swap. O jogo não é tocado."),
            semSwap: qsTr("Não há swap ligada, então não existe para onde mandar a memória da Steam."), misturada: qsTr("A Steam foi aberta junto com outros programas. Começa a valer quando ela for fechada e aberta de novo."),
            semSuporte: qsTr("O kernel ou a sessão deste sistema não permite separar a memória da Steam.") }
        if (s.estado === "semSwap") l.push({ tipo: "acao", nome: qsTr("Ligar a memória compactada"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: textos.semSwap, dica: qsTr("Ligar"), acao: () => pedirAjuste({ op: "swap", zram: 50 }, qsTr("Aplicando a swap")) })
        else l.push({ tipo: "texto", nome: qsTr("Steam em segundo plano"), glifo: "chip", desc: textos[s.estado], valor: nomes[s.estado], bom: s.estado === "ativo", corGlifo: s.estado === "ativo" ? "" + Tema.verde : "" })
        if (m.antes) l.push({ tipo: "texto", nome: qsTr("Última medição"), glifo: "relogio", bom: m.ganho > 0, valor: qsTr("%1 a menos na RAM").arg(mb(m.ganho)),
            desc: qsTr("A Steam ocupava %1 e ficou com %2. Foram %3 para a swap, que ocupam %4 já compactados.").arg(mb(m.antes)).arg(mb(m.agora)).arg(mb(m.guardado)).arg(mb(m.ocupa)) })
        return l
    }

    // ---- Memória swap ----
    function swap() {
        const m = Memoria, gb = (b) => (b / 1073741824).toFixed(1).replace(".", ",") + " GB"
        const nomes = { zram: qsTr("Memória compactada (zram)"), arquivo: qsTr("Arquivo de swap"), particao: qsTr("Partição de swap") }
        const l = [titulo(qsTr("Memória swap"))].concat(situacao(["swap"]))
        const enviar = (a, z, u, c) => { const p = { op: "swap" }; if (c) p.compressao = c; if (a >= 0) p.arquivo = a; if (z >= 0) p.zram = z; if (u >= 0) p.uso = u; pedirAjuste(p, qsTr("Aplicando a swap")) }
        const dizer = { zram: x => x ? x + "%" : qsTr("desligada"), uso: x => x, arquivo: x => x > 0 ? x + " GB" : x < 0 ? qsTr("ligado") : qsTr("desligado") }
        const quem = { zram: qsTr("A memória compactada voltou atrás"), uso: qsTr("O uso da swap voltou atrás"), arquivo: qsTr("O arquivo de swap não ligou") }
        for (const k of ["zram", "uso", "arquivo"]) l.push(...voltaram(m.divergencias, k, quem[k], dizer[k], (d) => k === "arquivo" && d.salvo <= 0 ? avisar(qsTr("Escolha o tamanho do arquivo abaixo e aplique."), false) : enviar(k === "arquivo" ? d.salvo : -1, k === "zram" ? d.salvo : -1, k === "uso" ? d.salvo : -1)))
        if (!m.swaps.length) l.push({ tipo: "texto", nome: qsTr("Nenhuma swap ligada"), glifo: "chip", desc: qsTr("Se a memória acabar, o sistema fecha programas. Com a swap ele ganha uma folga.") })
        for (const s of m.swaps) l.push({ tipo: "texto", nome: nomes[s.tipo], glifo: s.tipo === "zram" ? "chip" : "disco", desc: s.nosso ? qsTr("Criado pelo launcher.") : s.tipo === "zram" ? "" : s.nome, valor: qsTr("%1 em uso de %2").arg(gb(s.usado)).arg(gb(s.total)) })
        if (m.zswap) l.push({ tipo: "texto", nome: qsTr("Zswap ligado"), glifo: "info", desc: qsTr("O sistema já compacta o que vai para o arquivo de swap. Se você ligar a memória compactada, ele é desligado, porque os dois fazem o mesmo trabalho.") })
        const arqs = [0, 4, 8, 16, 24, 32], zs = [0, 25, 50, 75, 100], usos = [10, 60, 100, 150, 180]
        const aqui = { a: perto(arqs, m.arquivoGb), z: perto(zs, m.zram), u: perto(usos, m.uso) }
        const iA = arqs.indexOf(pendente("swArquivo", arqs[aqui.a])), iZ = zs.indexOf(pendente("swZram", zs[aqui.z])), iU = usos.indexOf(pendente("swUso", usos[aqui.u]))
        if (m.temGerador) l.push({ tipo: "lista", nome: qsTr("Memória compactada"), desc: qsTr("Guarda na própria RAM, compactado, o que está parado. É rápida e a melhor opção para jogos."), valor: iZ, opcoes: zs.map(x => x ? qsTr("%1% da RAM").arg(x) : qsTr("Desligada")), escolher: (i) => mudar("swZram", zs[i]) })
        const cs = m.compressoes, iC = Math.max(0, cs.indexOf(pendente("swComp", m.compressao))), nomeC = { lz4: qsTr("LZ4, mais rápido"), zstd: qsTr("Zstd, guarda mais") }
        if (cs.length > 1 && iZ > 0) l.push({ tipo: "lista", nome: qsTr("Tipo de compactação"), valor: iC, opcoes: cs.map(x => nomeC[x]), inativo: Executor.ativo, escolher: (i) => mudar("swComp", cs[i]),
            desc: Executor.ativo ? qsTr("Feche o jogo para mudar.") : cs[iC] === "zstd" ? qsTr("Cabe mais na memória, e a volta demora um pouco mais. Bom se você deixa muita coisa aberta.") : qsTr("Devolve a memória mais rápido, com menos chance de engasgo. O melhor para a maioria dos jogos.") })
        l.push({ tipo: "lista", nome: qsTr("Arquivo de swap no disco"), desc: qsTr("Folga extra para jogos que usam muita memória. É bem mais lento que a RAM e ocupa esse espaço no disco."), valor: iA, opcoes: arqs.map(x => x ? x + " GB" : qsTr("Nenhum")), escolher: (i) => mudar("swArquivo", arqs[i]) })
        l.push({ tipo: "lista", nome: qsTr("Quando usar a swap"), desc: qsTr("Com memória compactada, 150 costuma dar mais folga aos jogos. Só com arquivo no disco, prefira 10 ou 60."), valor: iU, opcoes: [qsTr("Só no limite (10)"), qsTr("Padrão (60)"), qsTr("Cedo (100)"), qsTr("Bem cedo (150)"), qsTr("O quanto antes (180)")], escolher: (i) => mudar("swUso", usos[i]) })
        if (Enxuto.pode) l.push(liga("enxuto", qsTr("Guardar o launcher durante o jogo"), qsTr("Com o jogo na tela, o launcher vai para a memória compactada. O controle e o medidor continuam, e o resto volta ao ser usado.")
            + (Enxuto.medida.guardado ? " " + qsTr("Na última vez: %1 MB guardados, %2 MB em uso.").arg(Math.round(Enxuto.medida.guardado / 1048576)).arg(Math.round(Enxuto.medida.agora / 1048576)) : ""), true))
        const a = iA !== aqui.a ? arqs[iA] : -1, z = iZ !== aqui.z ? zs[iZ] : -1, u = iU !== aqui.u ? usos[iU] : -1, co = cs.length > 1 && iZ > 0 && cs[iC] !== m.compressao ? cs[iC] : ""
        const falta = (z >= 0 ? [z ? qsTr("memória compactada em %1%").arg(z) : qsTr("desligar a memória compactada")] : []).concat(a >= 0 ? [a ? qsTr("arquivo de %1 GB").arg(a) : qsTr("remover o arquivo")] : [], u >= 0 ? [qsTr("uso em %1").arg(u)] : [], co ? [qsTr("compactação %1").arg(co)] : [])
        l.push(botaoAplicar(qsTr("Aplicar configurações de swap"), falta, "", () => enviar(a, z, u, co), m.divergencias.length > 0))
        return l
    }

    // ---- Armazenamento ----
    readonly property var nomesLimpeza: ({
        orfaos: [qsTr("Shaders de jogos que você já removeu"), qsTr("Sobras da Steam. Não fazem falta.")],
        miniaturas: [qsTr("Miniaturas de fotos e vídeos"), qsTr("São refeitas quando você abre a pasta.")],
        capas: [qsTr("Capas baixadas pelo launcher"), qsTr("São baixadas de novo quando aparecem na tela.")],
        steam: [qsTr("Shaders dos jogos da Steam"), qsTr("Os jogos podem engasgar nas primeiras partidas, até refazer.")],
        mesa: [qsTr("Shaders do driver de vídeo"), qsTr("Os jogos podem engasgar nas primeiras partidas, até refazer.")],
        lixeira: [qsTr("Lixeira"), qsTr("Arquivos que você apagou no modo desktop. Não dá para recuperar depois.")] })
    property var marcadas: ({ orfaos: true, miniaturas: true })
    function tam(b) { return painelDisco.tam(b) }
    function armazenamento() {
        const s = Armazenamento, mud = s.mudanca
        if (modo === "limpar") {
            const l = s.limpezas.filter(x => x.bytes >= 1e6), soma = l.reduce((t, x) => t + (marcadas[x.id] ? x.bytes : 0), 0)
            if (!l.length) return [{ tipo: "acao", nome: s.medindo ? qsTr("Calculando...") : qsTr("Nada para limpar"), glifo: "certo", dica: qsTr("Voltar"), acao: () => { modo = "" } }]
            return l.map(x => ({ tipo: "liga", nome: nomesLimpeza[x.id][0] + "  •  " + tam(x.bytes), desc: nomesLimpeza[x.id][1], alerta: x.id === "lixeira", valor: !!marcadas[x.id],
                                 mudar: () => { const m = Object.assign({}, marcadas); m[x.id] = !m[x.id]; marcadas = m } })).concat([
                { tipo: "acao", nome: s.limpando ? qsTr("Limpando...") : qsTr("Limpar %1").arg(tam(soma)), glifo: "lixeira", inativo: soma <= 0 || s.limpando || s.medindo, desc: qsTr("Nunca apaga jogos nem saves."), acao: () => {
                    const ids = l.filter(x => marcadas[x.id]).map(x => x.id), limpar = () => { s.limpar(ids); modo = "" }
                    if (ids.includes("lixeira")) pedirMenu(qsTr("Esvaziar a lixeira também?"), qsTr("O que está nela não poderá ser recuperado."), [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Limpar tudo que marquei"), glifo: "lixeira", perigo: true, acao: limpar }], 0)
                    else limpar() } }])
        }
        if (modo === "mover") {
            const meus = s.jogos.filter(j => j.origem !== "steam"), l = []
            if (Steam.instalada && s.jogos.some(j => j.origem === "steam")) l.push({ tipo: "acao", nome: qsTr("Jogos da Steam"), glifo: "marca-steam", desc: qsTr("A própria Steam move os jogos dela, em Configurações > Armazenamento."), dica: qsTr("Abrir a Steam"), acao: () => pedirSteam("steam://settings/storage") })
            if (!meus.length) return l.concat([{ tipo: "acao", nome: s.medindo ? qsTr("Calculando...") : qsTr("Nenhum jogo da Epic ou da GOG instalado"), dica: qsTr("Voltar"), acao: () => { modo = "" } }])
            return l.concat(meus.map(j => ({ tipo: "acao", nome: j.nome, glifo: j.origem === "epic" ? "marca-epicgames" : "marca-gogdotcom", desc: j.pasta, valor: tam(j.bytes), dica: qsTr("Escolher o disco"), acao: () => escolherDisco(j) })))
        }
        const l = []
        if (mud.nome) l.push({ tipo: "acao", nome: qsTr("Movendo %1").arg(mud.nome), glifo: "girando", dica: qsTr("Opções"), bom: true,
            valor: mud.fase === "copiando" && mud.total > 0 ? qsTr("%1%  •  %2 de %3").arg(Math.floor(100 * mud.feito / mud.total)).arg(tam(mud.feito)).arg(tam(mud.total)) : mud.fase === "terminando" ? qsTr("Terminando...") : qsTr("Preparando..."),
            desc: qsTr("Pode sair desta tela. O jogo só some do disco antigo depois que tudo for copiado."),
            acao: () => pedirMenu(qsTr("Movendo %1").arg(mud.nome), "", [{ nome: qsTr("Continuar"), glifo: "certo" }, { nome: qsTr("Cancelar a mudança"), glifo: "sair", perigo: true, acao: () => s.cancelarMudanca() }], 0) })
        const cache = s.limpezas.reduce((t, x) => t + (x.id === "lixeira" ? 0 : x.bytes), 0)
        l.push({ tipo: "acao", nome: qsTr("Mover jogos"), glifo: "disco", desc: qsTr("Passa um jogo para outro disco sem baixar de novo."), inativo: !!mud.nome, acao: () => { modo = "mover" } },
               { tipo: "acao", nome: qsTr("Limpar cache"), glifo: "lixeira", desc: qsTr("Mostra o que pode sair e quanto libera, antes de apagar."), valor: s.limpando ? qsTr("Limpando...") : cache >= 1e6 ? tam(cache) : "", inativo: s.limpando, acao: () => { modo = "limpar" } })
        for (const d of s.discos) if (d.externo)
            l.push(d.montado ? { tipo: "acao", nome: qsTr("Remover %1 com segurança").arg(d.nome), glifo: "usb", inativo: !!mud.nome, desc: d.windows ? qsTr("Formato %1: bom para guardar arquivos. Para jogar nele, ext4 ou btrfs dão menos problema.").arg(d.formato) : "", acao: () => s.ejetar(d.bloco) }
                             : { tipo: "acao", nome: qsTr("Abrir %1").arg(d.nome), glifo: "usb", desc: qsTr("Deixa o disco pronto para usar no launcher."), acao: () => s.montar(d.bloco) })
        const limites = [10, 20, 50, 100, 200, 500]
        return l.concat([titulo(qsTr("Otimização de armazenamento")),
            liga("limpezaAutomatica", qsTr("Limpar sozinho quando faltar espaço"), qsTr("Apaga só shaders de jogos removidos e miniaturas. Confere de tempos em tempos, nunca durante um jogo."), false),
            lista("limpezaGb", qsTr("Quando o espaço livre ficar abaixo de"), "", limites.map(x => [x, x + " GB"]), 50, Ajustes.valor("limpezaAutomatica", false) ? {} : { inativo: true })])
    }
    function escolherDisco(j) {
        const aqui = j.pasta.substring(0, j.pasta.lastIndexOf("/")), l = Downloads.lugares().filter(x => x.pasta !== aqui)
        if (!l.length) { avisar(qsTr("Não há outro disco para onde mover. Conecte um, ou abra-o em Armazenamento."), true); return }
        pedirMenu(qsTr("Mover %1").arg(j.nome), qsTr("%1. Ele não pode ser aberto enquanto muda.").arg(tam(j.bytes)), l.map(x => ({ nome: x.nome + "  •  " + qsTr("%1 livres").arg(tam(x.livre)), glifo: "disco",
            acao: () => { const e = Armazenamento.mover(j.id, x.pasta); if (e) avisar(e, true); else modo = "" } })).concat([{ nome: qsTr("Cancelar"), glifo: "sair" }]), 0)
    }
    Connections { target: Armazenamento; function onAvisou(t, erro) { raiz.avisar(t, erro) } }
    Connections { target: Overclock; function onContagem() { if (Overclock.faltam <= 0) { raiz.mhz = -1; raiz.grau = -1 } } function onAvisou(t, erro) { raiz.avisar(t, erro) } }
    function jogos() {
        const lugares = Downloads.lugares(), onde = Downloads.pastaPadrao()
        Downloads.fila
        return [
            { tipo: "acao", nome: qsTr("Onde instalar jogos"), glifo: "disco", valor: onde, dica: qsTr("Trocar"), acao: () => pedirMenu(qsTr("Instalar em"), "", lugares.map(x => ({ nome: x.nome + "  •  " + qsTr("%1 GB livres").arg(Math.round(x.livre / 1e9)), glifo: x.pasta === onde ? "certo" : "disco", acao: () => { Downloads.definirPasta(x.pasta); avisar(qsTr("Os próximos jogos vão para %1.").arg(x.pasta), false) } })), Math.max(0, lugares.findIndex(x => x.pasta === onde))) },
            liga("pausarDownloads", qsTr("Pausar downloads enquanto jogo"), qsTr("Deixa a internet, o disco e o processador livres para o jogo."), true),
            liga("saves", qsTr("Saves na nuvem da Epic e da GOG"), qsTr("Confere ao abrir e envia ao fechar cada jogo."), true),
            liga("fecharSteam", qsTr("Fechar a Steam depois do jogo"), qsTr("Libera memória. Só quando foi o launcher que a abriu, e depois que ela envia os saves."), false),
            liga("gamemode", qsTr("GameMode"), qsTr("Prioriza o jogo no processador, se o GameMode estiver instalado."), true)].concat(duranteOJogo())
    }
    // ---- Durante o jogo ----
    function duranteOJogo() {
        const o = Otimizacao, u = o.ultima, ligada = !!Ajustes.valor("otimizar", true), ficam = Ajustes.valor("manterNoJogo", [])
        const l = [titulo(qsTr("Durante o jogo")),
            liga("fecharProgramas", qsTr("Fechar os outros programas ao abrir um jogo"), qsTr("Como ao clicar no X. Se um deles tiver algo por salvar, ele pergunta, e não é derrubado."), true)]
        if (Ajustes.valor("fecharProgramas", true) || ligada) l.push({ tipo: "acao", nome: qsTr("Programas que continuam abertos"), glifo: "apps", valor: ficam.length ? ficam.map(a => a.nome).join(", ") : qsTr("Nenhum"),
            desc: qsTr("Para o Discord ou um gravador, por exemplo. Escolha em Apps, nas opções de cada um."), dica: ficam.length ? qsTr("Mudar") : qsTr("Ir para Apps"),
            acao: () => ficam.length ? pedirMenu(qsTr("Continuam abertos durante os jogos"), qsTr("Selecione um para tirar da lista."), ficam.map(a => ({ nome: a.nome, glifo: "lixeira", acao: () => sessao.mudarFicaNoJogo(a) })).concat([{ nome: qsTr("Adicionar outro, em Apps"), glifo: "mais", acao: () => pedirApps() }]), 0) : pedirApps() })
        if (Ajudante.estado === "ausente" || Ajudante.estado === "antigo") return l.concat([{ tipo: "acao", nome: qsTr("Pausar o sistema durante o jogo"), glifo: "cadeado", corGlifo: "" + Tema.destaque, valor: qsTr("Desligado"), dica: qsTr("Autorizar"), acao: () => pedirAutorizacao(),
            desc: qsTr("Atualizações, índices e programas em segundo plano param, e voltam sozinhos. Precisa da senha de administrador uma vez.") }])
        l.push(liga("otimizar", qsTr("Pausar o sistema durante o jogo"), qsTr("Atualizações, índices e programas em segundo plano param, e voltam sozinhos. Segurança, rede, som e controles nunca são tocados."), true))
        const servicos = (u.parados || []).map(x => x.replace(/\.(timer|service|socket|path)$/, "")).filter((x, i, t) => t.indexOf(x) === i), n = u.pausados ? u.pausados.length + servicos.length : 0
        if (ligada && u.quando) l.push({ tipo: "acao", nome: o.estado === "ativa" ? qsTr("Agora") : qsTr("No último jogo"), glifo: "chip", bom: n > 0, dica: qsTr("Ver a lista"),
            valor: !n ? qsTr("Não havia nada a pausar") : (n === 1 ? qsTr("1 coisa pausada") : qsTr("%1 coisas pausadas").arg(n)) + (u.liberado > 20e6 ? "  •  " + qsTr("%1 MB a mais para o jogo").arg(Math.round(u.liberado / 1048576)) : ""), acao: () =>
                pedirMenu(qsTr("O que ficou pausado"), [u.pausados.length ? qsTr("Programas: %1.").arg(u.pausados.join(", ")) : "", servicos.length ? qsTr("Serviços: %1.").arg(servicos.join(", ")) : ""].filter(x => x).join("\n") || qsTr("Nada estava rodando à toa."), [{ nome: qsTr("Fechar"), glifo: "certo" }], 0) })
        return l
    }
    // ---- Wine e Proton ----
    function bytes(b) { return b >= 1e9 ? (b / 1e9).toFixed(1).replace(".", ",") + " GB" : Math.round(b / 1e6) + " MB" }
    function dia(d) { return d ? d.slice(8, 10) + "/" + d.slice(5, 7) + "/" + d.slice(0, 4) : "" }
    function baixaDoProton() {
        const b = Protons.baixa
        if (!b.nome) return []
        const fase = { preparando: qsTr("Preparando..."), pausado: qsTr("Em pausa durante o jogo"), conferindo: qsTr("Conferindo e instalando...") }[b.fase]
        return [{ tipo: "acao", nome: b.nome, glifo: b.fase === "pausado" ? "relogio" : "girando", bom: true, valor: fase || (b.pct >= 0 && b.total ? qsTr("%1%  •  %2 de %3").arg(b.pct).arg(bytes(b.feito)).arg(bytes(b.total)) : bytes(b.feito)), desc: qsTr("Você pode sair desta página."), dica: qsTr("Cancelar"), acao: () =>
            pedirMenu(qsTr("Cancelar o download?"), "", [{ nome: qsTr("Continuar baixando"), glifo: "certo" }, { nome: qsTr("Cancelar"), glifo: "sair", perigo: true, acao: () => Protons.cancelar() }], 0) }]
    }
    function wineProton() {
        const p = Protons, de = { steam: qsTr("Da Steam"), sistema: qsTr("Do sistema"), voce: "" }
        p.revisao
        const l = [titulo(qsTr("Instalados"))].concat(baixaDoProton())
        if (!p.instalados.length) l.push({ tipo: "texto", nome: qsTr("Nenhum Proton instalado"), glifo: "alerta", desc: qsTr("Sem ele, jogos de Windows não abrem. Escolha um abaixo.") })
        p.instalados.forEach(v => l.push({ tipo: "acao", nome: v.nome, glifo: "camadas", valor: [de[v.de], v.bytes >= 1e6 ? bytes(v.bytes) : ""].filter(x => x).join("  •  "), dica: qsTr("Opções"),
            bom: !!v.padrao, desc: !v.proton ? qsTr("Só para jogos da Steam.") : v.padrao ? qsTr("É a versão padrão: a dos jogos em Automático.") : "", acao: () => opcoesDoProton(v) }))
        l.push(...antiCheat())
        const fonte = (f) => ({ tipo: "acao", nome: f.nome, glifo: "baixar", desc: f.desc, dica: qsTr("Ver versões"), acao: () => { irPara("proton:" + f.id); Protons.carregar(f.id) } })
        return l.concat([titulo(qsTr("Baixar Proton"))], p.fontes.filter(f => f.proton).map(fonte), [titulo(qsTr("Outras ferramentas para a Steam"))], p.fontes.filter(f => !f.proton).map(fonte))
    }
    function opcoesDoProton(v) {
        const usam = Biblioteca.jogos("todos", "").filter(j => j.versaoProton === v.id).map(j => j.nome)
        const quem = usam.length ? qsTr("Usado por: %1.").arg(usam.slice(0, 6).join(", ") + (usam.length > 6 ? "..." : "")) : ""
        const porque = v.padrao ? qsTr("É a versão padrão, e por isso não pode ser removida. Para remover, escolha outra como padrão antes.") : v.de === "sistema" ? qsTr("Veio com o sistema, e é atualizado junto com ele. Não dá para remover.") : v.de === "steam" ? qsTr("Foi a Steam que instalou.") : ""
        const l = [], nota = [v.bytes >= 1e6 && !v.padrao && v.de !== "sistema" ? qsTr("Ocupa %1.").arg(bytes(v.bytes)) : "", porque, quem].filter(x => x).join(" ")
        if (v.proton && !v.padrao) l.push({ nome: qsTr("Usar como padrão"), glifo: "certo", acao: () => { Ajustes.definir("protonPadrao", v.id); avisar(qsTr("%1 agora é o Proton padrão.").arg(v.nome), false) } })
        if (!v.padrao && v.de !== "sistema") l.push({ nome: qsTr("Remover"), glifo: "lixeira", perigo: true, acao: () => Qt.callLater(() => pedirMenu(qsTr("Remover %1?").arg(v.nome),
            (usam.length ? qsTr("Os jogos que usam esta versão passam para a padrão. Os saves não são tocados.") : qsTr("Dá para baixar de novo quando quiser.")) + (v.de === "steam" ? " " + qsTr("Se um jogo da Steam precisar dele, ela baixa de novo.") : ""), [
            { nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Remover"), glifo: "lixeira", perigo: true, acao: () => Executor.ativo ? avisar(qsTr("Feche o jogo antes de remover um Proton."), true) : Protons.remover(v.id) }], 0)) })
        pedirMenu(v.nome, nota, l.concat([{ nome: qsTr("Fechar"), glifo: "sair" }]), 0)
    }
    // ---- EasyAntiCheat ----
    function antiCheat() {
        const a = AntiCheat, e = a.estado, l = [titulo(qsTr("Anti-cheat"))]
        const pedir = () => pedirMenu(qsTr("Instalar o suporte ao EasyAntiCheat?"), qsTr("É um componente da Valve que o Proton usa para jogos com EasyAntiCheat. Só funciona nos jogos em que o estúdio liberou o Linux."), [{ nome: qsTr("Baixar agora"), glifo: "baixar", acao: () => a.baixar() }].concat(
            Steam.instalada ? [{ nome: qsTr("Instalar pela Steam"), glifo: "marca-steam", acao: () => Executor.abrirSteam("steam://install/1826330") }] : [], [{ nome: qsTr("Agora não"), glifo: "sair" }]), 0)
        l.push(e === "baixando" ? { tipo: "texto", nome: qsTr("Proton EasyAntiCheat"), glifo: "girando", valor: qsTr("Baixando...") }
            : e ? { tipo: "texto", nome: qsTr("Proton EasyAntiCheat"), glifo: "certo", corGlifo: "" + Tema.verde, bom: true, valor: qsTr("Instalado"), desc: (e === "steam" ? qsTr("O da Steam.") + " " : "") + qsTr("Entra sozinho nos jogos de Windows.") }
            : { tipo: "acao", nome: qsTr("Proton EasyAntiCheat"), glifo: "baixar", dica: qsTr("Instalar"), desc: qsTr("Necessário para jogos online com EasyAntiCheat que aceitam Linux."), acao: pedir })
        for (const j of a.jogos) l.push({ tipo: "texto", nome: j.nome, glifo: "cadeado", bom: j.linux === "sim", alerta: j.linux === "nao", valor: j.linux === "sim" ? qsTr("Aceita Linux") : j.linux === "nao" ? qsTr("Não aceita Linux") : qsTr("Sem informação"),
            desc: j.linux === "nao" ? qsTr("O estúdio não liberou. A partida online não abre em nenhum launcher, com nenhum Proton.") : "" })
        return l
    }
    function versoesDoProton(id) {
        const p = Protons, f = p.fontes.find(x => x.id === id)
        p.revisao
        const a = p.lista(id), l = [titulo(f.nome)].concat(baixaDoProton())
        for (const v of a.versoes) l.push({ tipo: "acao", nome: v.nome, glifo: v.instalada ? "certo" : "baixar", corGlifo: v.instalada ? "" + Tema.verde : "", bom: v.instalada, dica: v.instalada ? qsTr("Opções") : qsTr("Instalar"),
            valor: v.instalada ? qsTr("Instalado") : [v.teste ? qsTr("Teste") : "", v.bytes > 0 ? bytes(v.bytes) : "", dia(v.data)].filter(x => x).join("  •  "), acao: () => v.instalada ? opcoesDoProton(p.instalados.find(x => x.id === v.idInstalada)) : confirmarProton(f, v) })
        if (a.carregando) l.push({ tipo: "texto", nome: qsTr("Buscando as versões..."), glifo: "girando" })
        else if (a.erro) l.push({ tipo: "acao", nome: qsTr("Não deu para buscar as versões"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: a.erro, dica: qsTr("Tentar de novo"), acao: () => p.carregar(id) })
        else if (a.temMais) l.push({ tipo: "acao", nome: qsTr("Mostrar versões mais antigas"), glifo: "relogio", dica: qsTr("Mostrar"), acao: () => p.carregar(id, true) })
        else if (!a.versoes.length) l.push({ tipo: "texto", nome: qsTr("Nenhuma versão para este computador"), glifo: "info" })
        return l
    }
    function confirmarProton(f, v) {
        const t = [v.bytes > 0 ? qsTr("Baixa %1 e, depois de aberto, ocupa cerca de quatro vezes isso.").arg(bytes(v.bytes)) : qsTr("Baixa cerca de 500 MB."), v.teste ? qsTr("É uma versão de teste: pode falhar.") : "",
            v.semSoma ? qsTr("Quem publicou não informou a soma deste arquivo, então só o tamanho é conferido.") : "", Steam.aberta ? qsTr("Para aparecer também na Steam, ela precisa ser fechada e aberta de novo.") : ""]
        pedirMenu(qsTr("Instalar %1?").arg(v.nome), t.filter(x => x).join(" "), [{ nome: qsTr("Instalar"), glifo: "baixar", acao: () => Protons.instalar(f.id, v.tag) }, { nome: qsTr("Agora não"), glifo: "certo" }], 0)
    }
    function contas() {
        const conta = (l, g) => ({ tipo: "acao", nome: l.nome, glifo: g, valor: l.conectada ? (l.usuario || qsTr("Conectado")) : qsTr("Entrar"), bom: l.conectada, acao: () => pedirConta(l) })
        return [conta(Epic, "marca-epicgames"), conta(Gog, "marca-gogdotcom"),
            Object.assign(conta(ContaSteam, "marca-steam"), { valor: !Steam.instalada && !ContaSteam.conectada ? qsTr("Não encontrada") : ContaSteam.usuario || qsTr("Entrar"), bom: !!ContaSteam.usuario, desc: Steam.instalada ? ContaSteam.usuario ? qsTr("Usa a conta do programa da Steam. Nada a configurar.") : qsTr("Entre uma vez no programa da Steam. É o único login.") : qsTr("O programa da Steam não está instalado.") }),
            { tipo: "acao", nome: "RecompLauncher", glifo: "marca-recomplauncher", valor: Recomp.usuario || (Recomp.instalado ? qsTr("Sem conta") : qsTr("Não encontrado")), bom: !!Recomp.usuario, dica: Recomp.instalado ? qsTr("Abrir o RecompLauncher") : qsTr("Instalar"),
              desc: Recomp.instalado ? (Recomp.total === 1 ? qsTr("1 jogo na Biblioteca. A conta e os saves na nuvem são os dele: entre na conta por lá.") : qsTr("%1 jogos na Biblioteca. A conta e os saves na nuvem são os dele: entre na conta por lá.").arg(Recomp.total)) : Recomp.baixa.fase ? qsTr("Baixando: %1%").arg(Recomp.baixa.pct) : Recomp.parado ? qsTr("O arquivo já está neste PC. Falta ativar.") : qsTr("Baixe por aqui, ou use um AppImage que você já tem, em qualquer pasta."), acao: () => { if (!Recomp.instalado) Recomp.atualizar(); pedirRecomp() } },
            liga("lembrarSites", qsTr("Continuar conectado nos sites"), qsTr("Vale para os outros sites: a Epic e a GOG já abrem com a sua conta. Guarda os logins em uma pasta que só o seu usuário lê. Desligado, tudo se apaga ao fechar."), false, { mudar: () => {
                const estava = !!Ajustes.valor("lembrarSites", false)
                if (estava && !Site.apagarDados()) avisar(qsTr("Não foi possível apagar todos os dados dos sites."), true)
                Ajustes.definir("lembrarSites", !estava)
            } }),
            { tipo: "acao", nome: "SteamGridDB", glifo: "imagem", desc: qsTr("Mais opções de capa para os jogos que você adiciona."), valor: Capas.temChave ? qsTr("Conectado") : qsTr("Conectar"), bom: Capas.temChave, acao: () => { if (Capas.temChave) pedirMenu("SteamGridDB", "", [{ nome: qsTr("Continuar conectado"), glifo: "certo" }, { nome: qsTr("Desconectar"), glifo: "sair", perigo: true, acao: () => Capas.removerChave() }], 0); else pedirChaveCapas() } }]
    }
    function energia() {
        const p = Energia.pode, l = []
        if (p.includes("suspender")) l.push({ tipo: "acao", nome: qsTr("Suspender"), glifo: "lua", desc: Hardware.bc250 ? qsTr("Na BC-250 a suspensão nem sempre volta. Teste sem nada importante aberto.") : "", alerta: Hardware.bc250, acao: () => pedirEnergia("suspender") })
        if (p.includes("reiniciar")) l.push({ tipo: "acao", nome: qsTr("Reiniciar"), glifo: "atualizar", acao: () => pedirEnergia("reiniciar") })
        if (p.includes("desligar")) l.push({ tipo: "acao", nome: qsTr("Desligar"), glifo: "sair", acao: () => pedirEnergia("desligar") })
        l.push({ tipo: "acao", nome: Sistema.console ? qsTr("Ir para o modo desktop") : qsTr("Fechar o launcher"), glifo: "janela", desc: Sistema.console ? qsTr("Fecha o modo de jogo e abre o KDE. Lá, o ícone \"Modo de Jogo\" traz você de volta.") : qsTr("Volta para o desktop ou para a tela de login."), acao: () => pedirSaida() })
        return l
    }
    // ---- Atualizações do CronOS ----
    property var achadas: null           // { total, bc250, nomes, anterior }; null = ainda não procurou
    Connections {
        target: Ajudante
        function onDados(op, d) { if (op === "procurar") raiz.achadas = Object.assign({ total: d.pacotes + (d.bc250.length ? 1 : 0) }, d) }
        function onTerminou(op, ok) { if (op === "atualizar" || op === "voltar") { if (ok) raiz.achadas = null; Atualizador.mudou() } }
    }
    property bool esperaVersao: false
    Connections {
        target: Atualizador
        function onProcurou(ok) { if (!raiz.esperaVersao) return; raiz.esperaVersao = false; if (!ok) raiz.avisar(qsTr("O GitHub não respondeu. Confira a internet e tente de novo."), true); else if (!Atualizador.nova.versao) raiz.avisar(qsTr("O launcher está em dia."), false) }
    }
    function atualizacoes() {
        const a = achadas, ocupado = Ajudante.ocupado && Ajudante.titulo !== "", l = [titulo(qsTr("Sistema"))]
        l.push({ tipo: "texto", nome: "CronOS " + Atualizador.versao, glifo: "marca", desc: qsTr("Kernel %1").arg(Sistema.kernel) })
        if (!a) l.push({ tipo: "acao", nome: qsTr("Procurar atualizações"), glifo: "atualizar", inativo: ocupado, desc: qsTr("Dos programas do Arch e do CachyOS, e do kernel e do Mesa da BC-250."), acao: () => pedirAjuste({ op: "procurar" }, qsTr("Procurando atualizações")) })
        else if (!a.total) l.push({ tipo: "acao", nome: qsTr("O sistema está em dia"), glifo: "certo", corGlifo: "" + Tema.verde, dica: qsTr("Procurar de novo"), inativo: ocupado, acao: () => pedirAjuste({ op: "procurar" }, qsTr("Procurando atualizações")) })
        else l.push({ tipo: "acao", nome: qsTr("Atualizar o sistema"), glifo: "baixar", bom: true, inativo: ocupado, valor: a.pacotes === 1 ? qsTr("1 programa") : a.pacotes ? qsTr("%1 programas").arg(a.pacotes) : "",
            desc: (a.bc250.length ? qsTr("Inclui o kernel e o Mesa da BC-250.") + " " : "") + qsTr("Antes, guardo o sistema como está. Jogos, contas e ajustes não mudam."), acao: () =>
                pedirMenu(qsTr("Atualizar o sistema?"), qsTr("Leva alguns minutos e precisa reiniciar no fim. Não desligue o PC no meio. Se algo der errado, dá para voltar à versão de agora."), [
                    { nome: qsTr("Atualizar"), glifo: "baixar", acao: () => pedirAjuste({ op: "atualizar" }, qsTr("Atualizando o CronOS")) },
                    { nome: qsTr("Ver a lista"), glifo: "info", acao: () => pedirMenu(qsTr("O que será atualizado"), a.bc250.concat(a.nomes).join(", "), [{ nome: qsTr("Fechar"), glifo: "certo" }], 0) }, { nome: qsTr("Agora não"), glifo: "sair" }], 0) })
        if (Atualizador.anterior) l.push({ tipo: "acao", nome: qsTr("Voltar à versão anterior"), glifo: "camadas", inativo: ocupado, desc: qsTr("Desfaz a última atualização do sistema. Os seus arquivos, jogos e saves continuam como estão."), acao: () =>
            pedirMenu(qsTr("Voltar à versão anterior?"), qsTr("O sistema volta a ser o de antes da última atualização. Precisa reiniciar."), [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Voltar"), glifo: "camadas", perigo: true, acao: () => pedirAjuste({ op: "voltar" }, qsTr("Voltando à versão anterior")) }], 0) })
        l.push(titulo(qsTr("Launcher")), { tipo: "texto", nome: "CronOS Launcher " + Sistema.versao, glifo: "controle" })
        const at = Atualizador, n = at.nova
        l.push(at.baixado >= 0 ? { tipo: "acao", nome: qsTr("Baixando o launcher %1").arg(n.versao || ""), glifo: "girando", valor: at.baixado + "%", bom: true, dica: qsTr("Cancelar"), acao: () => at.cancelarDownload() }
            : n.versao ? { tipo: "acao", nome: qsTr("Atualizar o launcher para a versão %1").arg(n.versao), glifo: "baixar", bom: true, inativo: at.trocando, desc: qsTr("Do GitHub do projeto. O arquivo é conferido antes de ser usado."), acao: () => raiz.pedirVersao() }
            : { tipo: "acao", nome: at.procurando ? qsTr("Procurando no GitHub...") : qsTr("Procurar versão nova do launcher"), glifo: at.procurando ? "girando" : "atualizar", inativo: at.procurando, desc: qsTr("O launcher também confere sozinho, uma vez por dia."), acao: () => { esperaVersao = true; at.procurarNaInternet() } })
        l.push(Atualizador.arquivo ? { tipo: "acao", nome: Atualizador.trocando ? qsTr("Conferindo o launcher novo...") : qsTr("Usar o launcher que está em Downloads"), glifo: Atualizador.trocando ? "girando" : "baixar", bom: true, inativo: Atualizador.trocando,
                                       desc: Atualizador.arquivo.split("/").pop(), acao: () => Atualizador.trocar() }
                                   : { tipo: "acao", nome: qsTr("Procurar em Downloads"), glifo: "pasta", desc: qsTr("Para atualizar o launcher, deixe o arquivo CronOS-Launcher-x86_64.AppImage na pasta Downloads."), acao: () => { Atualizador.procurar(); if (!Atualizador.arquivo) avisar(qsTr("Não achei o arquivo em Downloads."), true) } })
        return l
    }
    // ---- Proteções ----
    function protecoes() {
        const t = Temperatura, l = [titulo(qsTr("Proteção")),
            { tipo: "liga", nome: qsTr("Proteção de temperatura"), valor: t.ligada, desc: qsTr("No limite, avisa. Se continuar por 2 minutos, diminui o clock e começa uma contagem de mais 2. Se não baixar, desliga o PC."),
              mudar: () => pedirAjuste({ op: "temperatura", ligada: !t.ligada }, qsTr("Mudando a proteção de temperatura")) }]
        const g = [80, 85, 90, 95]
        if (t.ligada) l.push({ tipo: "lista", nome: qsTr("Limite de temperatura"), glifo: "", valor: Math.max(0, g.indexOf(t.limite)), opcoes: g.map(x => qsTr("%1 graus").arg(x)),
            desc: Hardware.bc250 ? qsTr("Em jogos pesados a BC-250 pode passar de 85 com um cooler simples. Se os avisos incomodarem sem motivo, suba para 90.") : "", escolher: (i) => pedirAjuste({ op: "temperatura", ligada: true, limite: g[i] }, qsTr("Mudando o limite")) })
        if (Atualizador.instalado) {
            const fora = Ajudante.salvos.protecoes === false
            l.push({ tipo: "liga", nome: qsTr("Proteções de segurança da CPU"), valor: !fora, alerta: fora, desc: (fora ? qsTr("Desligadas: um programa ou site mal-intencionado pode ler a memória de outros.") : qsTr("Protegem contra falhas dos processadores. Desligar pode dar alguns quadros a mais, com risco para as suas contas e senhas."))
                    + (fora !== Atualizador.semProtecoes ? " " + qsTr("Muda quando o PC reiniciar.") : ""), mudar: () => fora ? pedirAjuste({ op: "protecoes", ligadas: true }, qsTr("Ligando as proteções da CPU"))
                    : pedirMenu(qsTr("Desligar as proteções da CPU?"), qsTr("O ganho costuma ser pequeno. Sem elas, um programa ou site mal-intencionado pode ler senhas e contas da memória. Não faça isso se você usa o banco ou guarda senhas neste PC."), [
                        { nome: qsTr("Manter ligadas"), glifo: "certo" }, { nome: qsTr("Desligar"), glifo: "alerta", perigo: true, acao: () => Qt.callLater(() => pedirTexto({ titulo: qsTr("Senha de administrador deste PC"), texto: "", senha: true, aoConcluir: (s) => { if (s) pedirAjuste({ op: "protecoes", ligadas: false, senha: s }, qsTr("Desligando as proteções da CPU")) } })) }], 0) })
        }
        return l
    }
    // ---- Personalização ----
    function personalizar() {
        const escolha = (chave, nome, desc, ids, nomes, padrao) => ({ tipo: "lista", nome: nome, desc: desc, valor: Math.max(0, ids.indexOf(Ajustes.valor(chave, padrao))), opcoes: nomes, escolher: (i) => Ajustes.definir(chave, ids[i]) })
        const t = Object.keys(Tema.temas), c = Tema.cores
        return [titulo(qsTr("Aparência")),
            Object.assign(escolha("tema", qsTr("Tema"), Tema.paleta.epoca ? qsTr("Inspirado nos consoles daquele ano: cores, fundo, formas e sons.") : qsTr("Preto total economiza energia em TVs OLED."), t, t.map(x => Tema.temas[x].nome), "noite"),
                { escolher: (i) => { Ajustes.definir("tema", t[i]); Ajustes.definir("corDestaque", "tema") } }),   // o tema novo chega com a cor dele
            ].concat(Tema.paleta.vivo ? [liga("fundoVivo", qsTr("Fundo em movimento"), qsTr("Para sozinho durante os jogos e quando ninguém está usando."), true)] : [],
                     Tema.paleta.sons ? [liga("sonsDoTema", qsTr("Sons do tema"), qsTr("Desligado, valem os sons normais do launcher."), true)] : [], [
            Object.assign(escolha("corDestaque", qsTr("Cor de destaque"), qsTr("Seleção, botões e títulos."), c.map(x => x.id), c.map(x => x.nome), "tema"), { glifo: "estrelacheia", corGlifo: "" + Tema.destaque }),
            escolha("tamanhoCartoes", qsTr("Tamanho dos jogos na Biblioteca"), "", ["pequeno", "medio", "grande"], [qsTr("Pequeno"), qsTr("Médio"), qsTr("Grande")], "medio"),
            liga("arteDeFundo", qsTr("Arte do jogo no fundo do Início"), "", true), titulo(qsTr("Perfil")),
            { tipo: "texto", nome: qsTr("Nome"), glifo: "conta", valor: Sistema.usuario, desc: qsTr("É o nome da sua conta neste computador.") },
            Object.assign(escolha("corPerfil", qsTr("Cor do perfil"), qsTr("Aparece quando não há foto."), c.slice(1).map(x => x.id), c.slice(1).map(x => x.nome), "azul"), { glifo: "estrelacheia", corGlifo: "" + Tema.perfil }),
            { tipo: "acao", nome: qsTr("Foto do perfil"), glifo: "imagem", valor: Tema.semFoto ? qsTr("Sem foto") : Sistema.foto() ? qsTr("Com foto") : qsTr("Nenhuma"), acao: () => pedirMenu(qsTr("Foto do perfil"), "", [
                { nome: qsTr("Escolher uma imagem"), glifo: "imagem", acao: () => pedirImagem((f) => { if (Sistema.guardarFoto(f)) Ajustes.definir("semFoto", false); else avisar(qsTr("Não consegui abrir essa imagem."), true) }) },
                { nome: qsTr("Usar a foto da conta do sistema"), glifo: "conta", acao: () => { Sistema.guardarFoto(""); Ajustes.definir("semFoto", false) } },
                { nome: qsTr("Sem foto, só a inicial"), glifo: "certo", acao: () => Ajustes.definir("semFoto", true) }], 0) },
            { tipo: "acao", nome: qsTr("Voltar ao visual padrão"), glifo: "atualizar", acao: () => { for (const [k, v] of [["tema", "noite"], ["corDestaque", "tema"], ["fundoVivo", true], ["sonsDoTema", true], ["corPerfil", "azul"], ["tamanhoCartoes", "medio"], ["arteDeFundo", true]]) Ajustes.definir(k, v) } }])
    }
    function sistema() {
        if (modo === "tema") return personalizar()
        if (modo === "proton") return wineProton()
        if (modo === "atualizar") return atualizacoes()
        if (modo.startsWith("proton:")) return versoesDoProton(modo.slice(7))
        const o = Overclock, clock = o.estado === "pronto" ? [{ tipo: "texto", nome: qsTr("Clock da GPU"), valor: qsTr("%1 a %2 MHz").arg(o.minimo).arg(o.maximo) }] : []
        const inst = Atualizador.aoVivo ? [{ tipo: "acao", nome: qsTr("Instalar o CronOS"), glifo: "baixar", bom: true, desc: qsTr("Você está testando sem instalar: nada do que fizer agora fica guardado."), dica: qsTr("Começar"), acao: () => pedirInstalador() }]
            : Atualizador.instalado ? [{ tipo: "acao", nome: qsTr("Atualizações"), glifo: "atualizar", desc: qsTr("Do sistema e do launcher, sem reinstalar nada."), valor: Atualizador.nova.versao ? qsTr("Launcher %1").arg(Atualizador.nova.versao) : Atualizador.arquivo ? qsTr("Launcher novo em Downloads") : achadas && achadas.total ? qsTr("%1 para instalar").arg(achadas.total) : "", acao: () => { Atualizador.procurar(); irPara("atualizar") } }] : []
        return inst.concat([{ tipo: "acao", nome: qsTr("Personalização"), glifo: "estrela", desc: qsTr("Tema, cores, foto do perfil e tamanho dos jogos."), acao: () => irPara("tema") },
            ...(Atualizador.instalado ? [{ tipo: "liga", nome: qsTr("Animação de inicialização"), valor: Ajudante.salvos.animacao !== false, desc: qsTr("O logo do CronOS, enquanto o PC liga."),
                mudar: () => { const l = Ajudante.salvos.animacao === false; Ajustes.definir("abertura", l); pedirAjuste({ op: "animacao", ligada: l }, qsTr("Mudando a animação de inicialização")) } }] : []),
            { tipo: "acao", nome: qsTr("Wine/Proton"), glifo: "camadas", desc: qsTr("O que faz os jogos de Windows rodarem: veja os instalados e baixe outras versões."), valor: Protons.instalados.length === 1 ? qsTr("1 instalado") : qsTr("%1 instalados").arg(Protons.instalados.length), acao: () => irPara("proton") }, titulo(qsTr("Este computador"))].concat(Hardware.ficha.map(f => ({ tipo: "texto", nome: f.nome, valor: f.valor }))).concat(clock, [{ tipo: "texto", nome: qsTr("%1 Launcher").arg(Sistema.nome), valor: Sistema.versao }, titulo(qsTr("Manutenção"))],
            Terminal.atalhos().map(a => ({ tipo: "acao", nome: a.nome, glifo: a.glifo, desc: a.comando, dica: qsTr("Abrir no Terminal"), acao: () => pedirTerminal(a.comando) })),
            !Steam.instalada ? [] : [opcoesNaSteam ? { tipo: "acao", nome: qsTr("Tirar o CronOS das opções dos jogos da Steam"), glifo: "lixeira", desc: qsTr("GameMode e MangoHud deixam de valer nos jogos da Steam. O que você escreveu nas opções continua."), acao: () =>
                pedirMenu(qsTr("Tirar o CronOS das opções da Steam?"), qsTr("A Steam precisa estar fechada. Dá para voltar atrás aqui mesmo."), [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Tirar"), glifo: "lixeira", perigo: true, acao: () => { avisar(OpcoesSteam.retirarDeTodos(), false); opcoesNaSteam = OpcoesSteam.ativo() } }], 0) }
                : { tipo: "acao", nome: qsTr("Voltar a aplicar os ajustes nos jogos da Steam"), glifo: "atualizar", desc: qsTr("GameMode e MangoHud."), acao: () => { OpcoesSteam.religar(); opcoesNaSteam = OpcoesSteam.ativo(); avisar(qsTr("Pronto. Vale na próxima vez que a Steam abrir."), false) } }],
            Ajudante.estado === "ausente" ? [] : [{ tipo: "acao", nome: qsTr("Remover a autorização dos ajustes"), glifo: "cadeado", desc: qsTr("Tira o serviço que aplica os ajustes de desempenho sem senha. O que já foi aplicado continua."), acao: () => pedirMenu(qsTr("Remover a autorização?"), qsTr("Para mudar algo em Desempenho de novo, será preciso digitar a senha."), [{ nome: qsTr("Cancelar"), glifo: "certo" }, { nome: qsTr("Remover"), glifo: "lixeira", perigo: true, acao: () => pedirAjuste({ op: "remover" }, qsTr("Removendo a autorização")) }], 0) }], protecoes()))
    }

    // ---- Navegação ----
    function proxima(de, passo) {   // pula os títulos
        let i = de + passo
        while (i >= 0 && i < linhas.length && linhas[i].tipo === "titulo") i += passo
        return i < 0 || i >= linhas.length ? -1 : i
    }
    function mostrar() {
        const it = repetidor.itemAt(indice)
        if (!it) return
        const topo = coluna.y + it.y - 70, base = coluna.y + it.y + it.height + 30 + folga
        if (topo < rolagem.contentY) rolagem.contentY = Math.max(0, topo)
        else if (base > rolagem.contentY + rolagem.height) rolagem.contentY = Math.min(Math.max(0, rolagem.contentHeight - rolagem.height), base - rolagem.height)
    }
    property int folga: 0            // a faixa de andamento cobre este tanto, embaixo
    onFolgaChanged: if (folga && indice >= 0) mostrar()
    // Linhas entram e saem acima da escolhida (um teste que começou, um aviso): a escolha acompanha a linha, e não a posição.
    property string escolhida
    onIndiceChanged: { escolhida = indice >= 0 && linhas[indice] ? linhas[indice].nome : ""; mostrar() }
    function mexer(d, passo) {
        if (d.inativo) return
        if (d.tipo === "lista") { const n = T.limitar(d.valor + passo, 0, d.opcoes.length - 1); if (n !== d.valor) { Efeitos.focou(); d.escolher(n) } }
        else if (d.tipo === "barra") { const n = T.limitar(d.valor + passo * d.passo, d.min, d.max); if (n !== d.valor) { Efeitos.focou(); d.mudar(n) } }
        else if (d.tipo === "liga" && (passo > 0) !== !!d.valor) { Efeitos.focou(); d.mudar() }
    }
    function acionar(d) {
        if (d.inativo) return
        if (d.tipo === "liga") d.mudar()
        else if (d.tipo === "acao") d.acao()
        else if (d.tipo === "lista") pedirMenu(d.nome, "", d.opcoes.map((o, i) => ({ nome: o, glifo: i === d.valor ? "certo" : "", acao: () => d.escolher(i) })), d.valor)
    }
    Keys.onPressed: (e) => {
        e.accepted = true
        if (indice < 0) {
            if (e.key === Qt.Key_Up) { if (categoria === 0) subir(); else categoria-- }
            else if (e.key === Qt.Key_Down) categoria = Math.min(categoria + 1, categorias.length - 1)
            else if (T.confirma(e.key) || e.key === Qt.Key_Right) indice = proxima(-1, 1)
            else if (T.volta(e.key)) subir()
            else e.accepted = false
            return
        }
        if (e.key === Qt.Key_Up) { const i = proxima(indice, -1); if (i >= 0) indice = i; else rolagem.contentY = 0 }
        else if (e.key === Qt.Key_Down) { const i = proxima(indice, 1); if (i >= 0) indice = i }
        else if (e.key === Qt.Key_Right) mexer(dado, 1)
        else if (e.key === Qt.Key_Left) { if (dado.tipo === "lista" || dado.tipo === "barra" || dado.tipo === "liga") mexer(dado, -1); else indice = -1 }
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) acionar(dado) }
        else if (T.volta(e.key)) { if (modo) voltarModo(); else if (atual === "desempenho") sairDoDesempenho(); else indice = -1 }
        else e.accepted = false
    }

    Text {
        x: Tema.margem; y: 34; text: qsTr("CONFIGURAÇÕES"); color: Tema.texto
        font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 }
    }
    Column {
        id: menuLado
        x: Tema.margem; y: 112; width: 400; spacing: 5
        Repeater {
            model: raiz.categorias
            Rectangle {
                id: cat
                required property int index
                required property var modelData
                readonly property bool ativa: index === raiz.categoria
                width: menuLado.width; height: 62; radius: Tema.curva(18)
                color: ativa ? Tema.selecionado : "transparent"
                Contorno { raio: Tema.curva(18); ativo: cat.ativa && raiz.indice < 0 && raiz.activeFocus }
                Glifo { x: 22; anchors.verticalCenter: parent.verticalCenter; nome: cat.modelData.glifo; tamanho: 28; cor: cat.ativa ? Tema.destaque : Tema.textoFraco }
                Text {
                    x: 70; anchors.verticalCenter: parent.verticalCenter
                    text: cat.modelData.nome; color: cat.ativa ? Tema.texto : Tema.textoFraco
                    font { family: Tema.fonte; pixelSize: 24; weight: cat.ativa ? Font.DemiBold : Font.Medium }
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { raiz.forceActiveFocus(); raiz.categoria = cat.index; raiz.indice = -1 } }
            }
        }
    }
    Flickable {
        id: rolagem
        anchors { left: menuLado.right; leftMargin: 40; right: parent.right; rightMargin: Tema.margem - 20; top: parent.top; topMargin: 104; bottom: parent.bottom }
        contentHeight: coluna.y + coluna.height + 40 + raiz.folga
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Behavior on contentY { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }
        Column {
            id: paineis
            x: 14; y: 12; width: rolagem.width - 34; spacing: 14
            PainelSensores { visible: raiz.atual === "desempenho"; width: parent.width }
            PainelConsumo { visible: raiz.atual === "desempenho"; width: parent.width }
            Item {
                visible: raiz.atual === "imagem" && raiz.modo === "medidor"
                width: parent.width; height: amostra.height * amostra.scale
                Medidor {
                    id: amostra
                    readonly property real quero: { Ajustes.revisao; return Ajustes.valor("medidorTamanho", 100) / 100 }
                    scale: Math.min(quero, parent.width / width); transformOrigin: Item.TopLeft
                    comFps: true; fps: 60
                }
            }
            PainelArmazenamento { id: painelDisco; visible: raiz.atual === "armazenamento" && !raiz.modo; width: parent.width }
        }
        Column {
            id: coluna
            x: 14; y: paineis.height > 0 ? paineis.y + paineis.height + 14 : 10
            width: rolagem.width - 34
            spacing: 6
            Repeater {
                id: repetidor
                model: raiz.linhas.length
                LinhaAjuste {
                    required property int index
                    width: coluna.width
                    dado: raiz.linhas[index] || ({})
                    focado: index === raiz.indice && raiz.activeFocus
                    onAcionado: { raiz.forceActiveFocus(); raiz.indice = index; raiz.acionar(dado) }
                    onMexido: (p) => { raiz.forceActiveFocus(); raiz.indice = index; raiz.mexer(dado, p) }
                    onArrastado: (p) => { const d = dado; d.mudar(Math.round((d.min + p * (d.max - d.min)) / d.passo) * d.passo) }
                }
            }
        }
    }
}
