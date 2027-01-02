import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Teclado na tela para o controle. Um teclado físico também funciona (com acentos).
FocusScope {
    id: raiz
    property bool aberto: false
    property string titulo
    property var aoMudar: null
    property var aoConcluir: null
    property string original
    property bool maiuscula: false
    property bool travada: false         // dois toques em maiúscula: fica até outro toque
    property bool senha: false
    property bool simbolos: false
    property int linha: 1
    property int coluna: 0
    readonly property var dicas: Controle.estilo === "teclado"
        ? [{ b: "a", t: qsTr("Concluir") }, { b: "b", t: qsTr("Cancelar") }]
        : [{ b: "a", t: qsTr("Digitar") }, { b: "x", t: qsTr("Apagar") }, { b: "y", t: qsTr("Espaço") }, { b: "ombros", t: qsTr("Mover cursor") }, { b: "menu", t: qsTr("Concluir") }, { b: "b", t: qsTr("Cancelar") }]
    signal fechar()
    onLinhaChanged: if (aberto) Efeitos.focou()
    onColunaChanged: if (aberto) Efeitos.focou()
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }

    readonly property var letras: ["1234567890-", "qwertyuiop@", "asdfghjklç_", "zxcvbnm,./:"]
    readonly property var outros: ["áàâãéêíóôõú", "üñ!?@#$%&*+", "()[]{}=<>|\\", "\";'~^`°ª€£§"]
    readonly property var especiais: [
        { id: "maiuscula", texto: "", glifo: "maiuscula", l: 2 }, { id: "simbolos", texto: simbolos ? "abc" : "áã#", glifo: "", l: 2 },
        { id: "espaco", texto: qsTr("espaço"), glifo: "", l: 3 }, { id: "apagar", texto: "", glifo: "apagar", l: 2 },
        { id: "concluir", texto: qsTr("Concluir"), glifo: "", l: 2 }]

    function preparar(o) {
        senha = !!o.senha
        titulo = o.titulo; original = o.texto || ""; aoMudar = o.aoMudar || null; aoConcluir = o.aoConcluir || null
        campo.text = original; campo.cursorPosition = original.length
        travada = false; maiuscula = !!o.maiuscula && !original; simbolos = false; linha = 1; coluna = 0
    }
    function escrever(c) {
        campo.insert(campo.cursorPosition, maiuscula ? c.toLocaleUpperCase() : c)
        maiuscula = travada
    }
    function apagar() { if (campo.cursorPosition > 0) campo.remove(campo.cursorPosition - 1, campo.cursorPosition) }
    function concluir() { const f = aoConcluir, t = campo.text; if (senha) campo.clear(); fechar(); if (f) f(t) }
    function cancelar() { if (aoMudar) aoMudar(original); fechar() }
    // As teclas da última linha ocupam várias colunas.
    function especialEm(c) { let s = 0; for (let i = 0; i < especiais.length; i++) { s += especiais[i].l; if (c < s) return i } return especiais.length - 1 }
    function inicioDe(i) { let s = 0; for (let k = 0; k < i; k++) s += especiais[k].l; return s }
    function acionarEspecial(id) {
        if (id === "maiuscula") { if (maiuscula && !travada) travada = true; else { maiuscula = !maiuscula; travada = false } }
        else if (id === "simbolos") simbolos = !simbolos
        else if (id === "espaco") escrever(" ")
        else if (id === "apagar") apagar()
        else concluir()
    }
    function acionar() {
        if (linha < 4) escrever((simbolos ? outros : letras)[linha].charAt(coluna))
        else acionarEspecial(especiais[especialEm(coluna)].id)
    }
    function lado(d) {
        if (linha < 4) coluna = (coluna + d + 11) % 11
        else coluna = inicioDe((especialEm(coluna) + d + especiais.length) % especiais.length)
    }

    Rectangle { anchors.fill: parent; color: "#66040810" }
    MouseArea { anchors.fill: parent; onClicked: raiz.cancelar() }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 0 }
        height: 560
        color: Tema.opaco
        MouseArea { anchors.fill: parent }
        Rectangle { width: parent.width; height: 2; color: Tema.borda }
        Text {
            id: rot
            anchors { left: teclas.left; top: parent.top; topMargin: 22 }
            text: raiz.titulo; color: Tema.textoFraco
            font { family: Tema.fonte; pixelSize: 20 }
        }
        Rectangle {
            anchors { left: teclas.left; right: teclas.right; top: rot.bottom; topMargin: 10 }
            height: 62; radius: Tema.curva(16); color: Tema.fundo
            border { width: 2; color: Tema.destaque }
            TextInput {
                id: campo
                focus: true
                anchors { fill: parent; leftMargin: 20; rightMargin: 20 }
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                echoMode: raiz.senha ? TextInput.Password : TextInput.Normal   // no controle, a última letra aparece por um instante
                passwordMaskDelay: 900
                color: Tema.texto
                selectionColor: Tema.destaque
                maximumLength: 1000
                font { family: Tema.fonte; pixelSize: 25 }
                onTextChanged: if (raiz.aberto && raiz.aoMudar) raiz.aoMudar(text)
                Keys.priority: Keys.BeforeItem
                Keys.onPressed: (e) => {
                    if (e.modifiers & Qt.ControlModifier) return
                    const k = e.key
                    if (k === Qt.Key_Up) raiz.linha = (raiz.linha + 4) % 5
                    else if (k === Qt.Key_Down) raiz.linha = (raiz.linha + 1) % 5
                    else if (k === Qt.Key_Left) raiz.lado(-1)
                    else if (k === Qt.Key_Right) raiz.lado(1)
                    else if (k === Qt.Key_Select) raiz.acionar()
                    else if (k === Qt.Key_Return || k === Qt.Key_Enter || T.menu(k)) raiz.concluir()
                    else if (k === Qt.Key_Escape || k === Qt.Key_Back) raiz.cancelar()
                    else if (T.opcoes(k)) raiz.apagar()
                    else if (T.busca(k)) raiz.escrever(" ")
                    else if (k === Qt.Key_PageUp) cursorPosition = Math.max(0, cursorPosition - 1)
                    else if (k === Qt.Key_PageDown) cursorPosition = Math.min(length, cursorPosition + 1)
                    else return
                    e.accepted = true
                }
            }
        }
        Column {
            id: teclas
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 24 + Tema.alturaRodape }
            spacing: 9
            Repeater {
                model: 4
                Row {
                    id: fila
                    required property int index
                    spacing: 9
                    Repeater {
                        model: 11
                        Rectangle {
                            id: t
                            required property int index
                            readonly property string letra: (raiz.simbolos ? raiz.outros : raiz.letras)[fila.index].charAt(index)
                            readonly property bool sel: raiz.linha === fila.index && raiz.coluna === index
                            width: 108; height: 62; radius: Tema.curva(14)
                            color: sel ? Tema.destaque : Tema.tecla
                            Text {
                                anchors.centerIn: parent
                                text: raiz.maiuscula ? t.letra.toLocaleUpperCase() : t.letra
                                textFormat: Text.PlainText
                                color: t.sel ? Tema.textoSobre(Tema.destaque) : Tema.texto
                                font { family: Tema.fonte; pixelSize: 27; weight: Font.Medium }
                            }
                            MouseArea { anchors.fill: parent; onClicked: { raiz.linha = fila.index; raiz.coluna = t.index; raiz.acionar() } }
                        }
                    }
                }
            }
            Row {
                spacing: 9
                Repeater {
                    model: raiz.especiais
                    Rectangle {
                        id: es
                        required property int index
                        required property var modelData
                        readonly property bool sel: raiz.linha === 4 && raiz.especialEm(raiz.coluna) === index
                        readonly property color cor: sel ? Tema.textoSobre(Tema.destaque) : Tema.texto
                        width: modelData.l * 117 - 9; height: 62; radius: Tema.curva(14)
                        color: sel ? Tema.destaque : (modelData.id === "maiuscula" && raiz.maiuscula) ? Tema.trilho : Tema.tecla2
                        border { width: modelData.id === "maiuscula" && raiz.travada ? 3 : 0; color: Tema.destaque }
                        Glifo { visible: es.modelData.glifo; anchors.centerIn: parent; nome: es.modelData.glifo; cor: es.cor; tamanho: 30 }
                        Text {
                            anchors.centerIn: parent; text: es.modelData.texto; color: es.cor
                            font { family: Tema.fonte; pixelSize: 23; weight: Font.Medium }
                        }
                        MouseArea { anchors.fill: parent; onClicked: raiz.acionarEspecial(es.modelData.id) }
                    }
                }
            }
        }
    }
}
