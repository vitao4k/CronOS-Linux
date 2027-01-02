import QtQuick
import CronOS.Nucleo

// O desempenho do jogo, com as cores do tema. Aparece por cima do jogo (JanelaMedidor) e de amostra nas Configurações.
Rectangle {
    id: raiz
    function quer(chave, padrao) { Ajustes.revisao; return !!Ajustes.valor(chave, padrao) }
    readonly property bool barra: { Ajustes.revisao; return Ajustes.valor("medidorLugar", "esquerda") === "barra" }
    readonly property real opacidade: { Ajustes.revisao; return Ajustes.valor("medidorFundo", 75) / 100 }
    property var h: Hardware.leituras
    property int fps: Quadros.fps
    property bool comFps: Quadros.disponivel
    readonly property int letra: 22

    function gb(b) { return (b / 1073741824).toFixed(1).replace(".", ",") }
    function parte(chave, padrao, valor, unidade, larg, alto) {
        return quer(chave, padrao) ? [{ v: valor === undefined || valor < 0 ? "--" : "" + Math.round(valor), u: unidade, l: larg, alto: !!alto }] : []
    }
    // Um grupo por linha: { nome, partes: [{ v: valor, u: unidade, l: largura reservada, para nada dançar }] }
    readonly property var grupos: {
        const l = [], por = (nome, partes) => { if (partes.length) l.push({ nome: nome, partes: partes }) }
        if (comFps) por("FPS", quer("medeFps", true) ? [{ v: fps < 0 ? "--" : "" + fps, u: "", l: 46, destaque: true }] : [])
        por("GPU", parte("medeGpuUso", true, h.gpuUso, "%", 46).concat(parte("medeGpuClock", true, h.gpuMhz, "MHz", 58), parte("medeGpuCalor", false, h.gpuTemp, "°C", 34, h.gpuTemp >= 85)))
        por("CPU", parte("medeCpuUso", true, h.cpuUso, "%", 46).concat(parte("medeCpuPico", false, h.cpuPico, qsTr("% máx"), 46), parte("medeCpuClock", true, h.cpuMhz, "MHz", 58), parte("medeCpuCalor", false, h.cpuTemp, "°C", 34, h.cpuTemp >= 85)))
        if (quer("medeMemoria", true)) {
            const junto = h.unificadaTotal !== undefined, usa = junto ? h.unificadaUsada : h.memUsada, tem = junto ? h.unificadaTotal : h.memTotal
            if (tem) por(junto ? qsTr("Memória") : "RAM", [{ v: gb(usa), u: "/ " + gb(tem) + " GB", l: 46, alto: usa / tem > 0.95 }])
            if (!junto && h.vramTotal) por("VRAM", [{ v: gb(h.vramUsada), u: "/ " + gb(h.vramTotal) + " GB", l: 46 }])
        }
        if (quer("medeSwap", true) && h.swapTotal) por("Swap", [{ v: gb(h.swapUsada), u: "GB", l: 46 }])
        if (quer("medeConsumo", true) && h.gpuW !== undefined) por(Hardware.bc250 ? qsTr("Consumo") : qsTr("Consumo GPU"), [{ v: "" + h.gpuW, u: "W", l: 46 }])
        return l
    }
    visible: grupos.length > 0
    implicitWidth: conteudo.width + 32
    implicitHeight: conteudo.height + (barra ? 16 : 24)
    width: implicitWidth; height: implicitHeight
    radius: Tema.curva(14)
    color: Qt.rgba(Tema.fundo.r, Tema.fundo.g, Tema.fundo.b, opacidade)
    border { width: opacidade > 0.05 ? 1 : 0; color: Tema.borda }

    // Sem fundo, a letra precisa de um contorno para aparecer em qualquer cena.
    component Letra: Text {
        style: raiz.opacidade < 0.4 ? Text.Outline : Text.Normal
        styleColor: Tema.claro ? "#b0ffffff" : "#b0000000"
        font { family: Tema.fonte; pixelSize: raiz.letra; weight: Font.DemiBold }
    }
    Grid {
        id: conteudo
        anchors.centerIn: parent
        columns: raiz.barra ? raiz.grupos.length : 1
        columnSpacing: 26; rowSpacing: 5
        Repeater {
            model: raiz.grupos.length
            Row {
                id: grupo
                required property int index
                readonly property var d: raiz.grupos[index] || ({ nome: "", partes: [] })
                spacing: 10
                Letra { text: grupo.d.nome; color: Tema.textoFraco; width: raiz.barra ? implicitWidth : Math.max(Hardware.bc250 ? 104 : 142, implicitWidth); font.weight: Font.Medium }
                Repeater {
                    model: grupo.d.partes.length
                    Row {
                        id: dado
                        required property int index
                        readonly property var p: grupo.d.partes[index] || ({})
                        spacing: 4
                        Letra { text: dado.p.v || ""; width: Math.max(dado.p.l || 0, implicitWidth); horizontalAlignment: Text.AlignRight; color: dado.p.alto ? Tema.aviso : dado.p.destaque ? Tema.destaque : Tema.texto }
                        Letra { text: dado.p.u || ""; visible: text !== ""; color: Tema.textoFraco; font.pixelSize: raiz.letra - 5; anchors.baseline: parent.children[0].baseline; font.weight: Font.Medium }
                    }
                }
            }
        }
    }
}
