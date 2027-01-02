import QtQuick
import QtQuick.Window
import CronOS.Nucleo
import "Teclas.js" as T

// Teclado na tela por cima de outro programa (Steam, navegador, aplicativos). O foco continua no programa:
// o controle manda os botões para cá (Controle.alvo) e as letras vão para ele (Janelas.digitar).
// Em modo "dica", mostra só o que cada botão faz.
Window {
    id: raiz
    property bool dica: false
    property bool bFecha: false
    property bool emCima: false          // para não tapar o campo que está sendo preenchido
    property bool maiuscula: false
    property bool travada: false         // dois toques em maiúscula: fica até outro toque
    property bool simbolos: false
    property int linha: 1
    property int coluna: 0
    signal fechar()
    readonly property int altura: dica ? 84 : 428
    readonly property real tamanho: dica && discreta ? 0.68 : 1
    title: dica ? qsTr("Dicas do controle") : qsTr("Teclado na tela")
    color: "transparent"
    visible: false
    // No Gamescope, uma janela por cima ocupa a tela toda; os cliques precisam atravessá-la.
    // Qt.Tool faria dela uma acompanhante do launcher, e os dois viriam para a frente juntos.
    flags: (Janelas.semBorda ? Qt.Window : Qt.Tool) | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | (Janelas.gamescope || dica ? Qt.WindowTransparentForInput : 0)
    width: Janelas.gamescope ? Screen.width : Math.round((dica ? dicas.width + 70 : 1330) * Tema.escala)
    height: Janelas.gamescope ? Screen.height : Math.round(altura * Tema.escala)
    x: Janelas.gamescope ? 0 : Screen.virtualX + Math.round((Screen.width - width) / 2)
    y: Janelas.gamescope ? 0 : Screen.virtualY + (emCima ? Math.round(30 * Tema.escala) : Screen.height - height - Math.round(40 * Tema.escala))

    readonly property var letras: ["1234567890-", "qwertyuiop@", "asdfghjklç_", "zxcvbnm,./:"]
    readonly property var outros: ["áàâãéêíóôõú", "üñ!?@#$%&*+", "()[]{}=<>|\\", "\";'~^`°ª€£§"]
    readonly property var especiais: [
        { id: "maiuscula", texto: "", glifo: "maiuscula", l: 2 }, { id: "simbolos", texto: simbolos ? "abc" : "áã#", glifo: "", l: 1 },
        { id: "lugar", texto: emCima ? "↓" : "↑", glifo: "", l: 1 }, { id: "espaco", texto: qsTr("espaço"), glifo: "", l: 3 },
        { id: "apagar", texto: "", glifo: "apagar", l: 2 }, { id: "enter", texto: "Enter", glifo: "", l: 2 }]
    onLinhaChanged: Efeitos.tocar(0)
    onColunaChanged: Efeitos.tocar(0)

    function escrever(c) { Janelas.digitar(maiuscula ? c.toLocaleUpperCase() : c); maiuscula = travada }
    function especialEm(c) { let s = 0; for (let i = 0; i < especiais.length; i++) { s += especiais[i].l; if (c < s) return i } return especiais.length - 1 }
    function inicioDe(i) { let s = 0; for (let k = 0; k < i; k++) s += especiais[k].l; return s }
    function acionarEspecial(id) {
        if (id === "maiuscula") { if (maiuscula && !travada) travada = true; else { maiuscula = !maiuscula; travada = false } }
        else if (id === "simbolos") simbolos = !simbolos
        else if (id === "lugar") emCima = !emCima
        else if (id === "espaco") Janelas.digitar(" ")
        else Janelas.tecla(id)
    }
    function acionar() {
        Efeitos.tocar(1)
        if (linha < 4) escrever((simbolos ? outros : letras)[linha].charAt(coluna))
        else acionarEspecial(especiais[especialEm(coluna)].id)
    }
    function lado(d) {
        if (linha < 4) coluna = (coluna + d + 11) % 11
        else coluna = inicioDe((especialEm(coluna) + d + especiais.length) % especiais.length)
    }
    // Botões do controle, mandados por Controle.alvo.
    function receber(k) {
        if (k === Qt.Key_Up) linha = (linha + 4) % 5
        else if (k === Qt.Key_Down) linha = (linha + 1) % 5
        else if (k === Qt.Key_Left) lado(-1)
        else if (k === Qt.Key_Right) lado(1)
        else if (T.volta(k)) fechar()
        else if (T.confirma(k)) acionar()
        else if (T.menu(k)) Janelas.tecla("enter")
        else if (T.opcoes(k)) Janelas.tecla("apagar")
        else if (T.busca(k)) Janelas.digitar(" ")
        else if (k === Qt.Key_PageUp) Janelas.tecla("esquerda")
        else if (k === Qt.Key_PageDown) Janelas.tecla("direita")
    }
    // Nos primeiros segundos, grande. Depois encolhe, para tapar menos o programa.
    property bool discreta: false
    Timer { running: raiz.dica && raiz.visible; interval: 7000; onTriggered: raiz.discreta = true }

    Item {
        width: raiz.width / Tema.escala; height: raiz.height / Tema.escala
        scale: Tema.escala
        transformOrigin: Item.TopLeft
        Rectangle {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: raiz.emCima ? undefined : parent.bottom; top: raiz.emCima ? parent.top : undefined; margins: Janelas.gamescope ? raiz.discreta ? 12 : 34 : 0 }
            scale: raiz.tamanho; transformOrigin: Item.Bottom; opacity: raiz.discreta ? 0.86 : 1
            Behavior on scale { NumberAnimation { duration: Tema.rapido } }
            width: raiz.dica ? dicas.width + 70 : 1330; height: raiz.altura; radius: Tema.curva(26)
            color: Tema.opaco; border { width: 2; color: Tema.borda }
            Row {
                id: dicas
                visible: raiz.dica
                anchors.centerIn: parent; spacing: 34
                Repeater {
                    model: [{ t: "L", d: qsTr("mover o ponteiro") }, { b: "a", d: qsTr("clicar") }, { b: "y", d: qsTr("teclado") }, { b: "b", d: raiz.bFecha ? qsTr("fechar") : qsTr("voltar  •  segure: fechar o programa") }, { t: "R", d: qsTr("rolar") }]
                    Row {
                        required property var modelData
                        spacing: 12
                        Tecla { botao: parent.modelData.b || ""; texto: parent.modelData.t || ""; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: parent.modelData.d; color: Tema.texto; anchors.verticalCenter: parent.verticalCenter; font { family: Tema.fonte; pixelSize: 22; weight: Font.Medium } }
                    }
                }
            }
            Column {
                visible: !raiz.dica
                anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 20 }
                spacing: 8
                Repeater {
                    model: 4
                    Row {
                        id: fila
                        required property int index
                        spacing: 8
                        Repeater {
                            model: 11
                            Rectangle {
                                id: t
                                required property int index
                                readonly property string letra: (raiz.simbolos ? raiz.outros : raiz.letras)[fila.index].charAt(index)
                                readonly property bool sel: raiz.linha === fila.index && raiz.coluna === index
                                width: 108; height: 60; radius: Tema.curva(14)
                                color: sel ? Tema.destaque : Tema.tecla
                                Text {
                                    anchors.centerIn: parent; textFormat: Text.PlainText
                                    text: raiz.maiuscula ? t.letra.toLocaleUpperCase() : t.letra
                                    color: t.sel ? Tema.textoSobre(Tema.destaque) : Tema.texto
                                    font { family: Tema.fonte; pixelSize: 27; weight: Font.Medium }
                                }
                                MouseArea { anchors.fill: parent; onClicked: { raiz.linha = fila.index; raiz.coluna = t.index; raiz.acionar() } }
                            }
                        }
                    }
                }
                Row {
                    spacing: 8
                    Repeater {
                        model: raiz.especiais
                        Rectangle {
                            id: es
                            required property int index
                            required property var modelData
                            readonly property bool sel: raiz.linha === 4 && raiz.especialEm(raiz.coluna) === index
                            readonly property color cor: sel ? Tema.textoSobre(Tema.destaque) : Tema.texto
                            width: modelData.l * 116 - 8; height: 60; radius: Tema.curva(14)
                            color: sel ? Tema.destaque : modelData.id === "maiuscula" && raiz.maiuscula ? Tema.trilho : Tema.tecla2
                        border { width: modelData.id === "maiuscula" && raiz.travada ? 3 : 0; color: Tema.destaque }
                            Glifo { visible: es.modelData.glifo; anchors.centerIn: parent; nome: es.modelData.glifo; cor: es.cor; tamanho: 30 }
                            Text { anchors.centerIn: parent; text: es.modelData.texto; color: es.cor; font { family: Tema.fonte; pixelSize: 23; weight: Font.Medium } }
                            MouseArea { anchors.fill: parent; onClicked: raiz.acionarEspecial(es.modelData.id) }
                        }
                    }
                }
                Row {   // atalhos dos botões
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 26; height: 40
                    Repeater {
                        model: [{ b: "x", d: qsTr("apagar") }, { b: "y", d: qsTr("espaço") }, { b: "ombros", d: qsTr("mover cursor") }, { b: "menu", d: "Enter" }, { b: "b", d: qsTr("fechar teclado") }]
                        Row {
                            required property var modelData
                            spacing: 9; height: 40
                            Tecla { botao: parent.modelData.b; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: parent.modelData.d; color: Tema.textoFraco; anchors.verticalCenter: parent.verticalCenter; font { family: Tema.fonte; pixelSize: 18 } }
                        }
                    }
                }
            }
        }
    }
}
