pragma Singleton
import QtQuick
import CronOS.Nucleo

// Cores, tamanhos e tempos em um lugar só. As medidas são para 1920x1080;
// a janela inteira é ampliada ou reduzida para a resolução real.
QtObject {
    property real escala: 1          // definida pela janela
    property real densidade: 1

    // ---- Personalização (Configurações > Sistema > Personalização) ----
    readonly property var temas: ({
        noite:    { nome: qsTr("Meia-noite"), fundo: "#070d15", painel: "#111b25", superficie: "#99182430", forte: "#e61a2733", ativo: "#e6233444", tecla: "#1c2a37", tecla2: "#263849", linha: "#16222d", linhaAtiva: "#1f2f3d", trilho: "#33495a", opaco: "#f7101a24" },
        grafite:  { nome: qsTr("Grafite"),    fundo: "#121315", painel: "#1d1f22", superficie: "#99292b2f", forte: "#e62c2f34", ativo: "#e63a3e45", tecla: "#2b2e33", tecla2: "#3a3e45", linha: "#26282c", linhaAtiva: "#33363c", trilho: "#4a4f57", opaco: "#f71b1d20" },
        preto:    { nome: qsTr("Preto total"), fundo: "#000000", painel: "#0c0d0f", superficie: "#b3141518", forte: "#e6181a1d", ativo: "#e6272a2f", tecla: "#1b1d20", tecla2: "#2a2d32", linha: "#131417", linhaAtiva: "#22252a", trilho: "#3a3e44", opaco: "#fa08090a" },
        violeta:  { nome: qsTr("Violeta"),    fundo: "#0e091a", painel: "#1c1430", superficie: "#992a1f42", forte: "#e62f2349", ativo: "#e6423264", tecla: "#2c2145", tecla2: "#3d2f5e", linha: "#231a38", linhaAtiva: "#35284f", trilho: "#54437a", opaco: "#f7180f2a" },
        floresta: { nome: qsTr("Floresta"),   fundo: "#06100d", painel: "#10201a", superficie: "#99192e26", forte: "#e61c3329", ativo: "#e6274839", tecla: "#1b3229", tecla2: "#274638", linha: "#152820", linhaAtiva: "#1f3a2e", trilho: "#375c4b", opaco: "#f70d1a15" },
        vinho:    { nome: qsTr("Vinho"),      fundo: "#14080d", painel: "#25121a", superficie: "#99351b26", forte: "#e63b1e2a", ativo: "#e6552c3c", tecla: "#391d29", tecla2: "#4e2a39", linha: "#2d1720", linhaAtiva: "#43232f", trilho: "#6b3e50", opaco: "#f71e0e15" },
        // Inspirados na época de cada geração. Desenhos, nomes e sons são nossos.
        nucleo:   { nome: qsTr("Núcleo (2001)"), epoca: true, vivo: true, sons: true, destaque: "#a6e22e", curva: 0.4, brilho: 1.9, borda: "#3da6e22e",
                    fundo: "#030703", painel: "#0b150b", superficie: "#99112011", forte: "#e6132413", ativo: "#e6203f1d", tecla: "#162a15", tecla2: "#24471f", linha: "#101f10", linhaAtiva: "#1c361a", trilho: "#375c30", opaco: "#f7081108" },
        laminas:  { nome: qsTr("Lâminas (2005)"), epoca: true, vivo: true, sons: true, claro: true, destaque: "#4f9a12", curva: 1.3, brilho: 0.8,
                    fundo: "#e4e8eb", painel: "#f6f8f9", superficie: "#ccffffff", forte: "#eeffffff", ativo: "#ffffff", tecla: "#e3e8ec", tecla2: "#d3e3c0", linha: "#ebeff2", linhaAtiva: "#dcebca", trilho: "#b7c1c9", opaco: "#f7fafbfc" },
        cinza:    { nome: qsTr("Cinza (1994)"), epoca: true, sons: true, claro: true, destaque: "#2d57b0", curva: 0.12, brilho: 0, borda: "#4d3a3a38",
                    fundo: "#c4c3bf", painel: "#d9d8d4", superficie: "#ccdeddda", forte: "#f0e2e1dd", ativo: "#f0efea", tecla: "#c9c8c3", tecla2: "#b4bccb", linha: "#cecdc8", linhaAtiva: "#b9c1d0", trilho: "#97968f", opaco: "#f7dcdbd7" },
        cristal:  { nome: qsTr("Cristal (2000)"), epoca: true, vivo: true, sons: true, destaque: "#7fb4ff", curva: 0.3, brilho: 1.3, borda: "#337fb4ff",
                    fundo: "#02040f", painel: "#0a1130", superficie: "#990f1a44", forte: "#e6111d4c", ativo: "#e61d2f70", tecla: "#152155", tecla2: "#21347a", linha: "#0e1840", linhaAtiva: "#1a2a63", trilho: "#33478a", opaco: "#f7070c24" },
        onda:     { nome: qsTr("Onda (2006)"), epoca: true, vivo: true, sons: true, destaque: "#e9ddf2", curva: 0.65, brilho: 0.7, borda: "#2effffff",
                    fundo: "#150d1e", painel: "#241a30", superficie: "#99362a45", forte: "#e63a2d4a", ativo: "#e64f3f63", tecla: "#362a45", tecla2: "#4d3d61", linha: "#2b203a", linhaAtiva: "#413353", trilho: "#6b5a80", opaco: "#f71c1427" } })
    readonly property var cores: [
        { id: "tema", nome: qsTr("A do tema"), cor: "#4fcbe2" },
        { id: "ciano", nome: qsTr("Ciano"), cor: "#4fcbe2" }, { id: "azul", nome: qsTr("Azul"), cor: "#5b9dff" }, { id: "roxo", nome: qsTr("Roxo"), cor: "#b18cff" }, { id: "rosa", nome: qsTr("Rosa"), cor: "#ff7eb6" },
        { id: "vermelho", nome: qsTr("Vermelho"), cor: "#ff7a6b" }, { id: "laranja", nome: qsTr("Laranja"), cor: "#ff9d4d" }, { id: "amarelo", nome: qsTr("Amarelo"), cor: "#f2cc4d" }, { id: "verde", nome: qsTr("Verde"), cor: "#5fd993" }, { id: "branco", nome: qsTr("Branco"), cor: "#e8eef3" }]
    function ajuste(chave, padrao) { Ajustes.revisao; return Ajustes.valor(chave, padrao) }
    function corDe(id) { const c = cores.find(x => x.id === id); return c ? c.cor : cores[0].cor }
    // Letra escura ou clara, conforme o fundo.
    function textoSobre(c) { return c.r * 0.299 + c.g * 0.587 + c.b * 0.114 > 0.55 ? textoEscuro : "#ffffff" }
    readonly property string temaAtual: temas[ajuste("tema", "noite")] ? ajuste("tema", "noite") : "noite"
    readonly property var paleta: temas[temaAtual]
    readonly property color perfil: corDe(ajuste("corPerfil", "azul"))
    readonly property bool semFoto: ajuste("semFoto", false)
    readonly property real cartao: ({ pequeno: 0.8, grande: 1.25 })[ajuste("tamanhoCartoes", "medio")] || 1

    // Em fundo claro, uma cor clara some: escurece até dar para ler.
    function legivel(c) { let k = Qt.color(c); for (let i = 0; claro && i < 8 && k.r * 0.299 + k.g * 0.587 + k.b * 0.114 > 0.5; ++i) k = Qt.darker(k, 1.15); return k }
    readonly property color destaque: { const c = ajuste("corDestaque", "tema"); return c === "tema" ? paleta.destaque || "#4fcbe2" : legivel(corDe(c)) }
    readonly property bool claro: !!paleta.claro
    readonly property real brilho: paleta.brilho === undefined ? 1 : paleta.brilho
    function curva(n) { return Math.round(n * (paleta.curva || 1)) }
    readonly property color fundo: paleta.fundo
    readonly property color painel: paleta.painel
    readonly property color superficie: paleta.superficie
    readonly property color superficieForte: paleta.forte
    readonly property color selecionado: paleta.ativo
    readonly property color tecla: paleta.tecla
    readonly property color tecla2: paleta.tecla2
    readonly property color linha: paleta.linha
    readonly property color linhaAtiva: paleta.linhaAtiva
    readonly property color trilho: paleta.trilho
    readonly property color opaco: paleta.opaco
    readonly property color borda: paleta.borda || (claro ? "#26101820" : "#26ffffff")
    readonly property color borda2: claro ? "#40101820" : "#40ffffff"
    readonly property color divisor: claro ? "#24101820" : "#1fffffff"
    readonly property color texto: claro ? "#161d24" : "#ffffff"
    readonly property color sobreArte: "#ffffff"         // em cima de uma imagem ou de uma cor fixa
    readonly property color textoMedio: claro ? "#36424d" : "#cbd6df"
    readonly property color dica: claro ? "#3b4752" : "#c3ced8"
    readonly property color glifo: claro ? "#33404b" : "#d6e2ea"
    readonly property color textoMudo: claro ? "#75818c" : "#7d8c99"
    readonly property color botao: claro ? "#1d262e" : "#ffffff"
    readonly property color botaoTexto: claro ? "#ffffff" : textoEscuro
    readonly property color veu: claro ? "#99202a33" : "#cc040810"
    readonly property color textoFraco: claro ? "#52606c" : "#a3b1be"
    readonly property color textoEscuro: "#0a121a"
    readonly property color verde: claro ? "#1c7f48" : "#4bd488"
    readonly property color azul: "#3f8fe0"
    readonly property color perigo: claro ? "#bf2f2f" : "#ff7b7b"
    readonly property color aviso: claro ? "#8f5a00" : "#f4c04f"

    readonly property string fonte: "Inter"
    readonly property int margem: 60
    readonly property int alturaBarra: 124
    readonly property int alturaRodape: 62
    readonly property int raio: curva(22)
    readonly property int rapido: 130
    readonly property int suave: 260

    // Pede as imagens no tamanho real da tela: nítidas em 4K sem gastar memória em 720p.
    function nitido(l, a) { return Qt.size(Math.max(1, Math.ceil(l * escala * densidade)), Math.max(1, Math.ceil(a * escala * densidade))) }
    function textoDownload(d) {
        const tam = (b) => b >= 1e9 ? (b / 1e9).toFixed(1).replace(".", ",") + " GB" : Math.round(b / 1e6) + " MB"
        const pct = Math.floor(d.pct || 0) + "%"
        if (d.estado === "erro") return d.erro || ""
        if (d.estado === "pausado") return qsTr("Pausado em %1").arg(pct)
        if (d.estado === "jogo") return qsTr("Espera você fechar o jogo  •  %1").arg(pct)
        if (d.externo && d.estado === "fila") return d.pct > 0 ? qsTr("Parado em %1. Continua quando a Steam estiver aberta.").arg(pct) : qsTr("Espera a Steam começar")
        if (d.estado === "fila") return d.pct > 0 ? qsTr("Na fila  •  %1").arg(pct) : qsTr("Na fila")
        if (!(d.pct > 0) && !(d.velocidade > 0)) return qsTr("Preparando o download...")
        const m = d.falta > 0 ? (d.falta >= 3600 ? qsTr("%1 h %2 min").arg(Math.floor(d.falta / 3600)).arg(Math.floor(d.falta % 3600 / 60)) : d.falta >= 60 ? qsTr("%1 min").arg(Math.ceil(d.falta / 60)) : qsTr("menos de 1 min")) : ""
        return pct + (d.velocidade > 0 ? "  •  " + (d.velocidade / 1e6).toFixed(1).replace(".", ",") + " MB/s" : "") + (m ? "  •  " + qsTr("falta %1").arg(m) : "") + (d.tamanho > 0 ? "  •  " + qsTr("de %1").arg(tam(d.tamanho)) : "")
    }
    function hex(c) { return ("" + Qt.color(c)).slice(-6) }
}
