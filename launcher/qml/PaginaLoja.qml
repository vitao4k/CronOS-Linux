import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    signal subir()
    signal abrirLoja(string id)
    signal abrirResultado(var item)
    signal abrirDownloads()
    signal pedirBusca()

    readonly property bool buscando: Vitrine.texto !== ""
    property string zona: "lojas"        // downloads | filtros | lojas | gratis | resultados
    property int filtro: 0
    property int loja: 0
    onVisibleChanged: if (visible) Vitrine.carregarGratis()
    onBuscandoChanged: { filtro = 0; grade.currentIndex = 0; zona = buscando ? "resultados" : "lojas" }

    function estado(l) {
        return { estado: l.ocupada && !l.conectada ? qsTr("Entrando...") : !l.conectada ? qsTr("Entrar") : l.erro ? qsTr("Precisa de atenção")
                       : l.ocupada && !l.total ? qsTr("Carregando...") : l.usuario ? qsTr("%1  •  %2 jogos").arg(l.usuario).arg(l.total) : qsTr("%1 jogos").arg(l.total),
                 ligada: l.conectada && !l.erro, problema: !!l.erro }
    }
    readonly property var lojas: [
        Object.assign({ acao: "entrada", id: "steam", nome: "Steam", glifo: "marca-steam", descricao: qsTr("Seus jogos, instalados ou não") }, Steam.instalada && !ContaSteam.usuario ? { estado: qsTr("Falta entrar na Steam"), problema: true } : estado(ContaSteam)),
        Object.assign({ acao: "entrada", id: "epic", nome: "Epic Games", glifo: "marca-epicgames", descricao: qsTr("Seus jogos e grátis da semana") }, estado(Epic)),
        Object.assign({ acao: "entrada", id: "gog", nome: "GOG", glifo: "marca-gogdotcom", descricao: qsTr("Jogos sem DRM") }, estado(Gog)),
        Object.assign({ acao: "entrada", id: "recomp", nome: "RecompLauncher", glifo: "marca-recomplauncher", descricao: qsTr("Clássicos refeitos para PC") }, Recomp.instalado ? estado(LojaRecomp) : Recomp.baixa.fase ? { estado: qsTr("Baixando %1%").arg(Recomp.baixa.pct), ligada: true } : { estado: Recomp.parado ? qsTr("Falta ativar") : qsTr("Instalar"), problema: !!Recomp.parado }),
        { acao: "entrada", id: "apps", nome: qsTr("Aplicativos"), glifo: "apps", descricao: qsTr("Programas para o sistema"), estado: qsTr("Abrir") }]
    readonly property var filtros: [{ id: "", nome: qsTr("Todas") }, { id: "meus", nome: qsTr("Meus jogos") }, { id: "steam", nome: "Steam" }, { id: "epic", nome: "Epic" }, { id: "gog", nome: "GOG" }, { id: "recomp", nome: "Recomp" }]
    readonly property var resultados: {
        const f = filtros[filtro].id
        return Vitrine.resultados.filter(r => !f || (f === "meus" ? r.adquirido : r.loja === f))
    }
    readonly property var gratis: Vitrine.gratis
    readonly property var atual: zona === "resultados" ? resultados[grade.currentIndex] : zona === "gratis" ? gratis[fila.currentIndex] : zona === "lojas" ? lojas[loja] : null
    readonly property var dicas: [{ b: "a", t: zona === "downloads" ? qsTr("Ver downloads") : zona === "filtros" ? qsTr("Ver resultados") : zona === "gratis" ? qsTr("Ver na Epic")
                                       : zona === "lojas" ? qsTr("Abrir") : atual && atual.instalado ? qsTr("Jogar") : atual && (atual.adquirido || atual.loja === "recomp") ? qsTr("Instalar") : qsTr("Ver na loja") }]
        .concat(buscando ? [{ b: "b", t: qsTr("Limpar busca") }] : [], [{ b: "y", t: qsTr("Buscar") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }])
    readonly property bool temDownloads: Downloads.quantos > 0
    onTemDownloadsChanged: if (!temDownloads && zona === "downloads") zona = buscando ? "filtros" : "lojas"
    onGratisChanged: if (!gratis.length && zona === "gratis") zona = "lojas"
    onResultadosChanged: if (grade.currentIndex >= resultados.length) grade.currentIndex = Math.max(0, resultados.length - 1)

    function ativar() {
        if (zona === "downloads") abrirDownloads()
        else if (zona === "filtros") zona = "resultados"
        else if (zona === "lojas") abrirLoja(lojas[loja].id)
        else if (atual) abrirResultado(atual)
    }
    function acima() {   // de baixo para cima: resultados/lojas > filtros > downloads > barra
        if (zona === "gratis") zona = "lojas"
        else if (zona === "resultados") zona = "filtros"
        else if (zona !== "downloads" && temDownloads) zona = "downloads"
        else { if (zona === "downloads") zona = buscando ? "filtros" : "lojas"; subir() }
    }
    Keys.onPressed: (e) => {
        const c = grade.colunas, i = grade.currentIndex, n = resultados.length
        const d = e.key === Qt.Key_Right ? 1 : e.key === Qt.Key_Left ? -1 : 0
        if (T.busca(e.key)) pedirBusca()
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) ativar() }
        else if (T.volta(e.key)) { if (buscando) Vitrine.limpar(); else if (zona === "gratis") zona = "lojas"; else subir() }
        else if (d) {
            if (zona === "lojas") loja = T.limitar(loja + d, 0, lojas.length - 1)
            else if (zona === "filtros") filtro = T.limitar(filtro + d, 0, filtros.length - 1)
            else if (zona === "gratis") fila.currentIndex = T.limitar(fila.currentIndex + d, 0, gratis.length - 1)
            else if (zona === "resultados" && (d > 0 ? i % c < c - 1 && i < n - 1 : i % c > 0)) grade.currentIndex = i + d
        }
        else if (e.key === Qt.Key_Up) { if (zona === "resultados" && i >= c) grade.currentIndex = i - c; else acima() }
        else if (e.key === Qt.Key_Down) {
            if (zona === "downloads") zona = buscando ? "filtros" : "lojas"
            else if (zona === "filtros") zona = "resultados"
            else if (zona === "lojas") { if (gratis.length) zona = "gratis" }
            else if (zona === "resultados" && Math.floor(i / c) < Math.floor((n - 1) / c)) grade.currentIndex = Math.min(i + c, n - 1)
        }
        else return
        e.accepted = true
    }

    Text {
        x: Tema.margem; y: 34; width: 1000; elide: Text.ElideRight; textFormat: Text.PlainText
        text: raiz.buscando ? qsTr("RESULTADOS PARA \"%1\"").arg(Vitrine.texto.toLocaleUpperCase()) : qsTr("LOJA"); color: Tema.texto
        font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 }
    }
    Text {
        x: Tema.margem; y: 94
        text: !raiz.buscando ? qsTr("Suas lojas e seus jogos em um só lugar")
            : Vitrine.ocupado ? qsTr("Procurando nas lojas...") : Vitrine.aviso || ((n) => n === 1 ? qsTr("1 encontrado") : qsTr("%1 encontrados").arg(n))(raiz.resultados.filter(r => !r.atalho).length)
        color: Vitrine.aviso && raiz.buscando ? Tema.aviso : Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
    CampoBusca {
        id: campo
        anchors { right: parent.right; rightMargin: Tema.margem }
        y: 44
        texto: Vitrine.texto; dica: qsTr("Buscar em todas as lojas")
        onAcionado: raiz.pedirBusca()
    }
    Botao {
        visible: raiz.temDownloads
        anchors { right: campo.left; rightMargin: 20; verticalCenter: campo.verticalCenter }
        glifo: "baixar"
        texto: Downloads.ativo ? qsTr("Baixando %1%").arg(Math.floor(Downloads.pct)) : qsTr("Downloads (%1)").arg(Downloads.quantos)
        focado: raiz.zona === "downloads" && raiz.activeFocus
        onAcionado: raiz.abrirDownloads()
    }

    // ---- Lojas ----
    Row {
        visible: !raiz.buscando
        x: Tema.margem; y: 158
        spacing: 26
        Repeater {
            model: raiz.lojas
            CartaoLoja {
                required property int index
                required property var modelData
                width: (raiz.width - 2 * Tema.margem - (raiz.lojas.length - 1) * 26) / raiz.lojas.length; height: 300
                dado: modelData
                focado: raiz.zona === "lojas" && index === raiz.loja && raiz.activeFocus
                onAcionado: { raiz.zona = "lojas"; raiz.loja = index; raiz.ativar() }
            }
        }
    }
    Text {
        visible: !raiz.buscando && raiz.gratis.length > 0
        x: Tema.margem; y: 500
        text: qsTr("Grátis na Epic"); color: Tema.texto
        font { family: Tema.fonte; pixelSize: 28; weight: Font.Bold }
    }
    ListView {
        id: fila
        visible: !raiz.buscando
        anchors { left: parent.left; right: parent.right }
        y: 548; height: 340
        orientation: ListView.Horizontal
        model: raiz.gratis
        spacing: 26
        leftMargin: Tema.margem; rightMargin: Tema.margem
        interactive: false
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: Tema.margem; preferredHighlightEnd: width - Tema.margem
        highlightMoveDuration: Tema.suave; highlightMoveVelocity: -1
        delegate: Item {
            id: g
            required property int index
            required property var modelData
            width: 430; height: 340
            z: ListView.isCurrentItem ? 2 : 1
            CartaoLoja {
                anchors { fill: parent; topMargin: 12; bottomMargin: 14 }
                dado: g.modelData
                focado: raiz.zona === "gratis" && g.ListView.isCurrentItem && raiz.activeFocus
                onAcionado: { raiz.zona = "gratis"; fila.currentIndex = g.index; raiz.ativar() }
            }
        }
    }

    // ---- Resultados ----
    Row {
        visible: raiz.buscando
        x: Tema.margem; y: 144
        spacing: 14
        Repeater {
            model: raiz.filtros
            Chip {
                required property int index
                required property var modelData
                texto: modelData.nome
                marcado: index === raiz.filtro
                focado: marcado && raiz.zona === "filtros" && raiz.activeFocus
                onAcionado: raiz.filtro = index
            }
        }
    }
    GridView {
        id: grade
        readonly property int colunas: Math.max(1, Math.floor((width - 2) / 430))
        visible: raiz.buscando
        x: Tema.margem - 14
        anchors { top: parent.top; topMargin: 206; bottom: parent.bottom }
        width: parent.width - 2 * (Tema.margem - 14)
        clip: true
        model: raiz.buscando ? raiz.resultados : []
        cellWidth: Math.floor(width / colunas)
        cellHeight: 350
        topMargin: 6; bottomMargin: 10
        interactive: false
        highlightMoveDuration: Tema.suave
        highlightRangeMode: GridView.ApplyRange
        preferredHighlightBegin: 8; preferredHighlightEnd: Math.max(cellHeight, height - 20)
        delegate: Item {
            id: celula
            required property int index
            required property var modelData
            width: grade.cellWidth; height: grade.cellHeight
            z: GridView.isCurrentItem ? 2 : 1
            CartaoLoja {
                anchors { fill: parent; margins: 14 }
                dado: celula.modelData
                focado: raiz.zona === "resultados" && celula.GridView.isCurrentItem && raiz.activeFocus
                onAcionado: { raiz.zona = "resultados"; grade.currentIndex = celula.index; raiz.ativar() }
            }
        }
        WheelHandler { onWheel: (w) => grade.currentIndex = T.limitar(grade.currentIndex + (w.angleDelta.y < 0 ? grade.colunas : -grade.colunas), 0, raiz.resultados.length - 1) }
    }
}
