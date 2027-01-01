import QtQuick
import CronOS.Nucleo

// Como o computador está agora. Só mostra o que os sensores realmente informam.
Flow {
    id: raiz
    readonly property var l: Hardware.leituras
    readonly property var itens: {
        const s = [], gb = (b) => (b / 1073741824).toFixed(1).replace(".", ",")
        const calor = (t) => t >= 85 ? "" + Tema.perigo : t >= 75 ? "" + Tema.aviso : "" + Tema.texto
        if (l.gpuTemp) s.push({ nome: qsTr("GPU"), valor: l.gpuTemp + "°", cor: calor(l.gpuTemp), sub: [l.gpuMhz ? l.gpuMhz + " MHz" : l.clockErrado ? qsTr("sem clock") : "", l.gpuUso !== undefined ? l.gpuUso + "%" : ""].filter(x => x).join("  •  "), parte: l.gpuTemp / 100 })
        if (l.cpuTemp || l.cpuUso !== undefined) s.push({ nome: qsTr("Processador"), valor: l.cpuTemp ? l.cpuTemp + "°" : l.cpuUso + "%", cor: calor(l.cpuTemp || 0), sub: [l.cpuMhz ? (l.cpuMhz / 1000).toFixed(1).replace(".", ",") + " GHz" : "", l.cpuTemp && l.cpuUso !== undefined ? l.cpuUso + "%" : ""].filter(x => x).join("  •  "), parte: (l.cpuTemp || l.cpuUso || 0) / 100 })
        if (l.gpuW) s.push({ nome: qsTr("Consumo"), valor: l.gpuW + " W", cor: "" + Tema.texto, sub: qsTr("medido pela GPU"), parte: l.gpuW / (Hardware.bc250 ? 250 : 600) })
        if (l.memTotal) s.push({ nome: qsTr("Memória"), valor: gb(l.memUsada) + " GB", cor: "" + Tema.texto, sub: qsTr("de %1 GB").arg(gb(l.memTotal)), parte: l.memUsada / l.memTotal })
        if (l.vramTotal) s.push({ nome: qsTr("Vídeo"), valor: gb(l.vramUsada) + " GB", cor: "" + Tema.texto, sub: (Hardware.bc250 ? qsTr("de %1 GB reservados") : qsTr("de %1 GB")).arg(gb(l.vramTotal)), parte: l.vramUsada / l.vramTotal })
        if (l.ventoinhas && l.ventoinhas.length) s.push({ nome: qsTr("Ventoinhas"), valor: "" + Math.max(...l.ventoinhas), cor: "" + Tema.texto, sub: "RPM", parte: Math.max(...l.ventoinhas) / 4000 })
        // Núcleos: só números, para caber de uma BC-250 a um Xeon com dezenas deles.
        const n = l.nucleos || [], g = Hardware.gpu, media = (c) => n.reduce((t, x) => t + x[c], 0) / Math.max(1, n.length)
        const ghz = (m) => (m / 1000).toFixed(2).replace(".", ",")
        if (n.length) {
            const mhz = Math.max(...n.map(x => x.mhz)), uso = Math.max(...n.map(x => x.uso))
            s.push({ nome: qsTr("Núcleos da CPU"), valor: "" + n.length, cor: "" + Tema.texto, sub: qsTr("%1 threads").arg(l.threads || n.length) })
            if (mhz > 0) s.push({ nome: qsTr("Clock mais alto"), valor: ghz(mhz) + " GHz", cor: "" + Tema.texto, sub: qsTr("média de %1 GHz").arg(ghz(media("mhz"))) })
            s.push({ nome: qsTr("Núcleo mais usado"), valor: l.cpuUso === undefined ? "—" : uso + "%", cor: "" + Tema.texto, sub: l.cpuUso === undefined ? qsTr("medindo...") : qsTr("média de %1%").arg(Math.round(media("uso"))), parte: uso / 100 })
        }
        if (g.unidades > 0) s.push({ nome: qsTr("Unidades da GPU"), valor: "" + g.unidades, cor: "" + Tema.texto, sub: g.total > g.unidades ? qsTr("ligadas, de %1").arg(g.total) : qsTr("%1 shaders").arg(g.unidades * 64), parte: g.total ? g.unidades / g.total : undefined })
        else if (g.nucleos > 0) s.push({ nome: qsTr("Núcleos CUDA"), valor: Number(g.nucleos).toLocaleString(Qt.locale("pt_BR"), "f", 0), cor: "" + Tema.texto, sub: qsTr("na GPU") })
        return s
    }
    // Com muitos cartões, divide em linhas do mesmo tamanho em vez de deixar um sozinho embaixo.
    readonly property int porLinha: itens.length <= 6 ? Math.max(1, itens.length) : Math.ceil(itens.length / 2)
    spacing: 14
    Repeater {
        model: raiz.itens.length
        Rectangle {
            id: c
            required property int index
            readonly property var d: raiz.itens[index] || ({})
            width: Math.floor((raiz.width - 14 * (raiz.porLinha - 1)) / raiz.porLinha); height: 138; radius: Tema.curva(18)
            color: Tema.superficie; border { width: 2; color: Tema.borda }
            Text { x: 20; y: 14; text: c.d.nome || ""; color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 18; weight: Font.Medium } }
            Text { x: 20; y: 38; text: c.d.valor || ""; color: c.d.cor || Tema.texto; font { family: Tema.fonte; pixelSize: 34; weight: Font.Bold } }
            Text { x: 20; y: 84; width: parent.width - 30; elide: Text.ElideRight; text: c.d.sub || ""; color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 17 } }
            Rectangle {
                visible: c.d.parte !== undefined
                x: 20; width: parent.width - 40; height: 6; radius: 3; color: Tema.trilho
                anchors { bottom: parent.bottom; bottomMargin: 16 }
                Rectangle { width: parent.width * Math.max(0, Math.min(1, c.d.parte || 0)); height: 6; radius: 3; color: c.d.cor === "" + Tema.texto || !c.d.cor ? Tema.destaque : c.d.cor }   // sem animação: redesenharia a tela o tempo todo
            }
        }
    }
}
