import QtQuick
import QtQuick.Window
import CronOS.Nucleo
import "Teclas.js" as T

// Janela transparente desenhada por cima do jogo.
Window {
    id: raiz
    signal voltar()
    signal inicio()
    signal encerrar()
    signal teclado()
    signal energia(string acao)
    title: qsTr("Painel Rápido")
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    width: Screen.width; height: Screen.height
    visible: false

    signal irParaJogo()
    signal irParaApp(string id)
    property var contexto: null
    property bool quente: false                 // o aviso de temperatura está na tela
    property bool aliviou: false
    readonly property var item: contexto ? contexto.item : ({})
    readonly property bool app: !!contexto && contexto.tipo === "app"
    readonly property bool fechando: !app && Executor.estado === "fechando"
    property string pergunta                    // o que está esperando o "sim": fechar, desligar, reiniciar ou desktop
    readonly property bool confirmando: pergunta !== ""
    property bool embaixo: false                // na linha de energia
    property int indice: 0
    Component.onCompleted: energias.preparar()
    readonly property var nomesDaPergunta: ({ fechar: qsTr("Fechar agora"), desligar: qsTr("Desligar o PC"), reiniciar: qsTr("Reiniciar o PC"), desktop: Sistema.console ? qsTr("Ir para o desktop") : qsTr("Fechar o launcher") })
    function perguntar(o) { pergunta = o; embaixo = false; indice = 0 }
    function desistir() { const o = pergunta; pergunta = ""; embaixo = o !== "fechar"; indice = opcoes.length - 1 }
    // O que mais está aberto, para trocar direto por aqui.
    readonly property var outros: (app && Executor.ativo ? [{ nome: qsTr("Ir para %1").arg(Executor.atual.nome), glifo: "controle", f: () => irParaJogo() }] : [])
        .concat(Aplicativos.abertos.filter(a => !(app && a.id === item.id)).slice(0, 4).map(a => ({ nome: qsTr("Ir para %1").arg(a.nome), glifo: "janela", f: () => irParaApp(a.id) })))
    readonly property bool medidor: { Ajustes.revisao; return !!Ajustes.valor("medidor", false) }
    readonly property var opcoes: confirmando
        ? [{ nome: app ? qsTr("Continuar usando") : qsTr("Continuar jogando"), glifo: "jogar", f: () => { pergunta = ""; indice = 0; voltar() } },
           { nome: nomesDaPergunta[pergunta], glifo: "sair", perigo: true, f: () => pergunta === "fechar" ? encerrar() : energia(pergunta) }]
        : [{ nome: app ? qsTr("Voltar ao aplicativo") : qsTr("Voltar ao jogo"), glifo: "jogar", f: () => voltar() }]
            .concat(outros, [{ nome: qsTr("Ir para o início"), glifo: "inicio", f: () => inicio() }],
                    app && Controle.conectado ? [{ nome: qsTr("Teclado na tela"), glifo: "maiuscula", f: () => teclado() }] : [],
                    app ? [] : [{ nome: medidor ? qsTr("Esconder o desempenho") : qsTr("Mostrar o desempenho"), glifo: "velocimetro", f: () => { Ajustes.definir("medidor", !medidor); voltar() } }],
                    [{ nome: app ? qsTr("Fechar o aplicativo") : qsTr("Fechar o jogo"), glifo: "sair", perigo: true, f: () => perguntar("fechar") }])
    // Se outra janela roubar a frente, o painel não pode ficar preso na tela.
    onActiveChanged: if (!active && visible) sumiu.restart(); else sumiu.stop()
    Timer { id: sumiu; interval: 400; onTriggered: if (!raiz.active && !raiz.fechando) raiz.voltar() }

    Item {
        id: area
        width: raiz.width / Tema.escala; height: raiz.height / Tema.escala
        scale: Tema.escala
        transformOrigin: Item.TopLeft
        focus: true
        Keys.onPressed: (e) => {
            if (raiz.fechando) { e.accepted = true; return }
            const n = raiz.opcoes.length
            if (e.key === Qt.Key_Up) { if (raiz.embaixo) raiz.embaixo = false; else raiz.indice = T.limitar(raiz.indice - 1, 0, n - 1) }
            else if (e.key === Qt.Key_Down) { if (raiz.indice < n - 1) raiz.indice++; else if (!raiz.confirmando) raiz.embaixo = true }
            else if (e.key === Qt.Key_Left || e.key === Qt.Key_Right) { if (raiz.embaixo) energias.mover(e.key === Qt.Key_Right ? 1 : -1) }
            else if (T.confirma(e.key)) { if (!e.isAutoRepeat) { if (raiz.embaixo) energias.escolher(energias.indice); else raiz.opcoes[raiz.indice].f() } }
            else if (T.volta(e.key)) { if (raiz.confirmando) raiz.desistir(); else raiz.voltar() }
            else if (T.menu(e.key)) raiz.voltar()
            e.accepted = true
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#66040810" }
                GradientStop { position: 0.55; color: "#99040810" }
                GradientStop { position: 1; color: "#d9040810" }
            }
        }
        MouseArea { anchors.fill: parent; onClicked: if (!raiz.fechando) raiz.voltar() }

        CaixaCalor { visible: raiz.quente; aliviou: raiz.aliviou; y: 48; x: Math.max(24, (parent.width - painel.width - width) / 2) }

        Rectangle {
            id: painel
            width: 640; height: parent.height
            color: Tema.opaco
            x: parent.width - width
            NumberAnimation on x { from: area.width; to: area.width - painel.width; duration: 180; easing.type: Easing.OutCubic }
            MouseArea { anchors.fill: parent }
            Rectangle { width: 2; height: parent.height; color: Tema.borda }

            Text {
                anchors { right: parent.right; rightMargin: 44; top: parent.top; topMargin: 44 }
                text: Sistema.hora; color: Tema.texto
                font { family: Tema.fonte; pixelSize: 30; weight: Font.DemiBold }
            }
            Row {
                x: 44; y: 40; spacing: 14
                Glifo { nome: "marca"; tamanho: 42; cor: Tema.destaque; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    text: qsTr("Painel Rápido"); color: Tema.texto; anchors.verticalCenter: parent.verticalCenter
                    font { family: Tema.fonte; pixelSize: 28; weight: Font.Bold }
                }
            }
            Image {
                id: capa
                x: 44; y: 132; width: 150; height: 200
                visible: !!raiz.item.arte && !raiz.app
                asynchronous: true
                sourceSize: Tema.nitido(width, height)
                source: raiz.item.arte ? "image://arte/capa/" + raiz.item.arte + "/90" : ""
            }
            Image {
                id: icone
                x: 44; y: 132; width: 96; height: 96
                visible: raiz.app && !!raiz.item.icone
                sourceSize: Tema.nitido(width, height)
                source: visible ? "image://icone/" + encodeURIComponent(raiz.item.icone) : ""
            }
            Column {
                x: capa.visible ? 220 : icone.visible ? 164 : 44
                width: parent.width - x - 40
                y: 132
                spacing: 12
                Text {
                    width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight
                    text: raiz.item.nome || ""; textFormat: Text.PlainText; color: Tema.texto
                    font { family: Tema.fonte; pixelSize: 32; weight: Font.Bold }
                }
                Text {
                    visible: !raiz.app
                    property int s: Executor.segundos()
                    Timer { interval: 1000; repeat: true; running: raiz.visible; onTriggered: parent.s = Executor.segundos() }
                    text: s < 60 ? qsTr("Começou agora") : qsTr("Aberto há %1").arg(Sistema.duracao(s)); color: Tema.textoFraco
                    font { family: Tema.fonte; pixelSize: 22 }
                }
            }
            Text {
                x: 44; y: 372; width: parent.width - 88; wrapMode: Text.WordWrap
                visible: raiz.confirmando || raiz.fechando
                text: raiz.fechando ? qsTr("Fechando...") : qsTr("O que não foi salvo será perdido.")
                color: raiz.fechando ? Tema.texto : Tema.aviso
                font { family: Tema.fonte; pixelSize: 23; weight: Font.Medium }
            }
            ListView {
                id: lista
                readonly property bool cheia: raiz.opcoes.length > 5
                // A folga em volta é para a borda de quem está selecionado não ser cortada.
                x: 26; y: raiz.confirmando ? 402 : 382; width: parent.width - 52; height: energias.y - y - 26
                topMargin: 18; bottomMargin: 18
                spacing: cheia ? 10 : 12
                visible: !raiz.fechando
                clip: true
                interactive: contentHeight + 36 > height
                boundsBehavior: Flickable.StopAtBounds
                model: raiz.opcoes
                currentIndex: raiz.indice
                highlightRangeMode: ListView.ApplyRange
                preferredHighlightBegin: 18; preferredHighlightEnd: height - 18
                highlightMoveDuration: 120; highlightMoveVelocity: -1
                delegate: Rectangle {
                    id: linha
                    required property int index
                    required property var modelData
                    readonly property color cor: modelData.perigo ? Tema.perigo : Tema.texto
                    readonly property bool sel: index === raiz.indice && !raiz.embaixo
                    x: 18; width: lista.width - 36; height: lista.cheia ? 68 : 76; radius: Tema.curva(20)
                    color: sel ? Tema.tecla2 : Tema.linha
                    Contorno { raio: linha.radius; ativo: linha.sel }
                    Glifo { x: 26; anchors.verticalCenter: parent.verticalCenter; nome: linha.modelData.glifo; cor: linha.cor; tamanho: 32 }
                    Text {
                        x: 80; width: parent.width - 100; elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter
                        text: linha.modelData.nome; textFormat: Text.PlainText; color: linha.cor
                        font { family: Tema.fonte; pixelSize: 25; weight: Font.Medium }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { raiz.embaixo = false; raiz.indice = linha.index; linha.modelData.f() } }
                }
            }
            OpcoesEnergia {
                id: energias
                x: 44; width: parent.width - 88
                anchors { bottom: parent.bottom; bottomMargin: 104 }
                grande: false
                visible: !raiz.fechando && !raiz.confirmando
                focado: raiz.embaixo
                // Aqui sempre há um jogo ou um programa aberto, então sempre pergunta. O controle, não.
                onEscolhido: (a) => a === "controle" ? raiz.energia(a) : raiz.perguntar(a)
            }
            Row {
                x: 44
                anchors { bottom: parent.bottom; bottomMargin: 36 }
                spacing: 30
                visible: !raiz.fechando
                Repeater {
                    model: [{ b: "a", t: qsTr("Selecionar") }, { b: "b", t: qsTr("Voltar") }]
                    Row {
                        id: dica
                        required property var modelData
                        spacing: 11
                        Tecla { botao: dica.modelData.b; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: dica.modelData.t; color: Tema.dica; anchors.verticalCenter: parent.verticalCenter; font { family: Tema.fonte; pixelSize: 20 } }
                    }
                }
            }
        }
    }
}
