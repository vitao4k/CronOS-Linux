import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    property bool aberto: false
    property string filtro: "executavel"
    property string pasta
    property string raizLugar          // B fecha quando chega aqui
    property bool tudo: false
    property var aoEscolher: null
    property bool nosLugares: false
    property int lugar: 0
    property var lugares: []
    readonly property var itens: aberto && pasta ? Arquivos.listar(pasta, filtro, tudo) : []
    readonly property var atual: itens[lista.currentIndex]
    readonly property var dicas: [{ b: "a", t: nosLugares || !atual || atual.pasta ? qsTr("Abrir") : qsTr("Escolher") }, { b: "b", t: pasta === raizLugar ? qsTr("Fechar") : qsTr("Pasta anterior") },
        { b: "x", t: tudo ? qsTr("Só compatíveis") : qsTr("Mostrar tudo") }, { b: "ombros", t: qsTr("Rolar rápido") }]
    signal fechar()
    signal avisar(string t)
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    function preparar(f, inicio, cb) {
        filtro = f; aoEscolher = cb; tudo = false; nosLugares = false
        lugares = Arquivos.lugares(); lugar = 0
        raizLugar = lugares[0].caminho
        if (inicio && Arquivos.existe(inicio)) {
            pasta = inicio
            // Lugar mais específico que contém a pasta
            let melhor = -1
            lugares.forEach((l, i) => { if ((inicio + "/").startsWith(l.caminho.replace(/\/$/, "") + "/") && (melhor < 0 || l.caminho.length > lugares[melhor].caminho.length)) melhor = i })
            lugar = Math.max(0, melhor); raizLugar = lugares[lugar].caminho
        } else pasta = raizLugar
        lista.currentIndex = 0
    }
    function irPara(p, selecionar) {
        pasta = p
        const n = selecionar ? itens.findIndex(i => i.caminho === selecionar) : 0
        lista.currentIndex = Math.max(0, n)
        lista.positionViewAtIndex(lista.currentIndex, ListView.Contain)
    }
    function subir() { if (pasta === raizLugar) { fechar(); return } const de = pasta; irPara(Arquivos.pai(pasta), de) }
    function abrirLugar(n) { lugar = n; raizLugar = lugares[n].caminho; irPara(raizLugar); nosLugares = false }
    function ativar() {
        if (!atual) return
        if (atual.pasta) { irPara(atual.caminho); return }
        if (atual.tipo === "outro") {
            avisar(filtro === "imagem" ? qsTr("Este arquivo não é uma imagem compatível.") : qsTr("Este arquivo não é um executável."))
            return
        }
        const f = aoEscolher, c = atual.caminho
        fechar()
        if (f) f(c)
    }

    Keys.onPressed: (e) => {
        const n = itens.length - 1
        if (T.volta(e.key)) subir()
        else if (T.opcoes(e.key)) { if (!e.isAutoRepeat) { tudo = !tudo; lista.currentIndex = 0 } }
        else if (nosLugares) {
            if (e.key === Qt.Key_Up) lugar = T.limitar(lugar - 1, 0, lugares.length - 1)
            else if (e.key === Qt.Key_Down) lugar = T.limitar(lugar + 1, 0, lugares.length - 1)
            else if (e.key === Qt.Key_Right) nosLugares = false
            else if (T.confirma(e.key)) abrirLugar(lugar)
        }
        else if (e.key === Qt.Key_Left) nosLugares = true
        else if (e.key === Qt.Key_Up) lista.currentIndex = T.limitar(lista.currentIndex - 1, 0, n)
        else if (e.key === Qt.Key_Down) lista.currentIndex = T.limitar(lista.currentIndex + 1, 0, n)
        else if (e.key === Qt.Key_PageUp) lista.currentIndex = T.limitar(lista.currentIndex - 8, 0, n)
        else if (e.key === Qt.Key_PageDown) lista.currentIndex = T.limitar(lista.currentIndex + 8, 0, n)
        else if (T.confirma(e.key)) ativar()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Text {
        x: Tema.margem; y: 44
        text: raiz.filtro === "imagem" ? qsTr("Escolher imagem") : qsTr("Escolher arquivo")
        color: Tema.texto
        font { family: Tema.fonte; pixelSize: 42; weight: Font.Bold }
    }
    Text {
        x: Tema.margem; y: 104; width: parent.width - 2 * Tema.margem
        text: raiz.pasta; color: Tema.textoFraco; elide: Text.ElideMiddle; textFormat: Text.PlainText
        font { family: Tema.fonte; pixelSize: 21 }
    }
    Column {
        x: Tema.margem; y: 168; width: 340; spacing: 12
        Repeater {
            model: raiz.lugares
            Rectangle {
                id: lg
                required property int index
                required property var modelData
                width: 340; height: 68; radius: Tema.curva(18)
                color: index === raiz.lugar ? Tema.tecla2 : Tema.linha
                Contorno { raio: Tema.curva(18); ativo: raiz.nosLugares && lg.index === raiz.lugar }
                Glifo { x: 20; anchors.verticalCenter: parent.verticalCenter; nome: lg.modelData.icone; tamanho: 28; cor: Tema.textoFraco }
                Text {
                    x: 64; width: parent.width - 80; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                    text: lg.modelData.nome; color: Tema.texto; textFormat: Text.PlainText
                    font { family: Tema.fonte; pixelSize: 22; weight: Font.Medium }
                }
                MouseArea { anchors.fill: parent; onClicked: raiz.abrirLugar(lg.index) }
            }
        }
    }
    Rectangle {
        id: caixa
        anchors { left: parent.left; leftMargin: 440; right: parent.right; rightMargin: Tema.margem + (previa.visible ? 460 : 0); top: parent.top; topMargin: 168; bottom: parent.bottom; bottomMargin: Tema.alturaRodape + 24 }
        radius: Tema.curva(24); color: Tema.painel
        border { width: 2; color: Tema.borda }
        ListView {
            id: lista
            anchors { fill: parent; margins: 16 }
            clip: true
            model: raiz.itens
            spacing: 6
            highlightMoveDuration: 120
            highlightMoveVelocity: -1
            boundsBehavior: Flickable.StopAtBounds
            delegate: Rectangle {
                id: arq
                required property int index
                required property var modelData
                readonly property bool sel: ListView.isCurrentItem
                width: lista.width; height: 62; radius: Tema.curva(14)
                color: sel ? (raiz.nosLugares ? Tema.linhaAtiva : Tema.tecla2) : "transparent"
                border { width: sel && !raiz.nosLugares ? 3 : 0; color: Tema.destaque }
                opacity: modelData.tipo === "outro" ? 0.55 : 1
                Glifo {
                    x: 18; anchors.verticalCenter: parent.verticalCenter; tamanho: 28
                    cor: arq.modelData.pasta ? Tema.destaque : Tema.textoFraco
                    nome: ({ pasta: "pasta", imagem: "imagem", exe: "janela", sh: "script", appimage: "camadas", elf: "terminal" })[arq.modelData.tipo] || "arquivo"
                }
                Text {
                    anchors { left: parent.left; leftMargin: 62; right: tam.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    text: arq.modelData.nome; color: Tema.texto; elide: Text.ElideMiddle; textFormat: Text.PlainText
                    font { family: Tema.fonte; pixelSize: 22 }
                }
                Text {
                    id: tam
                    anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                    text: arq.modelData.detalhe; color: Tema.textoFraco
                    font { family: Tema.fonte; pixelSize: 19 }
                }
                MouseArea { anchors.fill: parent; onClicked: { raiz.nosLugares = false; lista.currentIndex = arq.index; raiz.ativar() } }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: raiz.itens.length === 0
            width: parent.width - 120; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: raiz.tudo ? qsTr("Esta pasta está vazia ou não pode ser lida.")
                : raiz.filtro === "imagem" ? qsTr("Nenhuma pasta ou imagem aqui.") : qsTr("Nenhuma pasta ou executável aqui.")
            color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 23 }
        }
    }
    Image {
        id: previa
        visible: raiz.filtro === "imagem"
        anchors { right: parent.right; rightMargin: Tema.margem; top: caixa.top }
        width: 420; height: 655
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        sourceSize.width: Tema.nitido(420, 1).width
        source: visible && raiz.atual && raiz.atual.tipo === "imagem" ? "file://" + raiz.atual.caminho.split("/").map(encodeURIComponent).join("/") : ""
    }
}
