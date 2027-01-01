import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Terminal. Com o controle: A abre o teclado na tela, X traz comandos prontos e as teclas do programa.
// "Digitando" entrega todas as teclas ao terminal, até F12 (ou Menu, no controle).
FocusScope {
    id: raiz
    property bool digitando: false
    readonly property bool controle: Controle.estilo !== "teclado"
    signal subir()
    signal pedirTexto(var opcoes)
    signal pedirMenu(string titulo, string texto, var opcoes)
    signal avisar(string texto, bool erro)
    readonly property var dicas: digitando
        ? (controle ? [{ b: "a", t: "Enter" }, { b: "b", t: "Esc" }, { b: "x", t: "Tab" }, { b: "y", t: qsTr("Teclado") }, { b: "menu", t: qsTr("Soltar os botões") }]
                    : [{ tecla: "F12", t: qsTr("Soltar o teclado") }, { tecla: "Ctrl+Shift+V", t: qsTr("Colar") }, { tecla: "Shift+PgUp", t: qsTr("Rolar") }])
        : !Terminal.ativo ? [{ b: "a", t: qsTr("Abrir uma sessão") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]
        : [{ b: "a", t: controle ? qsTr("Escrever") : qsTr("Usar o terminal") }, { b: "x", t: qsTr("Comandos e teclas") }, { b: "ombros", t: qsTr("Trocar aba") }, { b: "menu", t: qsTr("Menu") }]
    onVisibleChanged: { if (visible && !Terminal.ativo) Terminal.iniciar(); if (!visible) digitando = false }
    onActiveFocusChanged: if (!activeFocus) digitando = false

    function escrever() {
        const senha = Terminal.semEco
        pedirTexto({ titulo: senha ? qsTr("Senha (não aparece nem fica guardada)") : Terminal.ocupado ? qsTr("Escrever no programa") : qsTr("Comando"), texto: "", senha: senha, terminal: true,
                     aoConcluir: (t) => { Terminal.escrever(t); Terminal.enter() } })
    }
    function opcoes() {
        const o = []
        if (!Terminal.ocupado) for (const a of Terminal.atalhos()) o.push({ nome: a.nome, glifo: a.glifo, acao: () => { if (!Terminal.executar(a.comando)) avisar(qsTr("Espere o programa atual terminar."), true) } })
        o.push({ nome: qsTr("Usar as setas e botões no programa"), glifo: "controle", acao: () => { digitando = true } })
        if (Terminal.ocupado) o.push({ nome: qsTr("Interromper (Ctrl+C)"), glifo: "sair", acao: () => Terminal.escrever("\x03") })
        o.push({ nome: qsTr("Colar"), glifo: "arquivo", acao: () => Terminal.colar() })
        o.push({ nome: qsTr("Letra maior"), glifo: "mais", acao: () => Ajustes.definir("letraTerminal", Math.min(40, tela.tamanho + 2)) })
        o.push({ nome: qsTr("Letra menor"), glifo: "menos", acao: () => Ajustes.definir("letraTerminal", Math.max(14, tela.tamanho - 2)) })
        o.push({ nome: qsTr("Encerrar a sessão"), glifo: "lixeira", perigo: true, acao: () => Terminal.encerrar() })
        pedirMenu(qsTr("Terminal"), Terminal.ocupado ? qsTr("Há um programa rodando.") : "", o)
    }

    Keys.onPressed: (e) => {
        e.accepted = true
        if (digitando) {
            if (e.key === Qt.Key_F12 || (controle && T.menu(e.key))) { digitando = false; return }
            if (controle && T.busca(e.key)) { escrever(); return }
            if (controle && T.opcoes(e.key)) { Terminal.tecla(Qt.Key_Tab, 0, ""); return }
            if ((e.modifiers & Qt.ShiftModifier) && (e.key === Qt.Key_PageUp || e.key === Qt.Key_PageDown)) { Terminal.rolar(e.key === Qt.Key_PageUp ? 15 : -15); return }
            if ((e.modifiers & Qt.ControlModifier) && (e.modifiers & Qt.ShiftModifier) && e.key === Qt.Key_V) { Terminal.colar(); return }
            Terminal.tecla(e.key, e.modifiers, e.text)
            return
        }
        if (T.confirma(e.key)) { if (e.isAutoRepeat) return; if (!Terminal.ativo) Terminal.iniciar(); else if (controle) escrever(); else digitando = true }
        else if (T.opcoes(e.key) && Terminal.ativo) opcoes()
        else if (e.key === Qt.Key_Up) { if (!Terminal.ativo) subir(); else Terminal.rolar(3) }
        else if (e.key === Qt.Key_Down) Terminal.rolar(-3)
        else if (T.volta(e.key)) subir()
        else e.accepted = false
    }

    Rectangle {
        id: quadro
        anchors { fill: parent; leftMargin: Tema.margem; rightMargin: Tema.margem; topMargin: 26; bottomMargin: 22 }
        radius: Tema.raio
        color: Tema.claro ? "#0a121a" : Qt.darker(Tema.painel, 1.5)
        border { width: 2; color: raiz.digitando ? Tema.destaque : Tema.borda }
        Row {
            x: 26; y: 16; height: 30; spacing: 12
            Glifo { nome: "terminal"; tamanho: 24; cor: "#a3b1be"; anchors.verticalCenter: parent.verticalCenter }
            Text {
                width: Math.min(implicitWidth, quadro.width - 500); elide: Text.ElideRight; textFormat: Text.PlainText
                text: Terminal.titulo || qsTr("Terminal"); color: "#a3b1be"; anchors.verticalCenter: parent.verticalCenter
                font { family: Tema.fonte; pixelSize: 19; weight: Font.Medium }
            }
        }
        Text {
            anchors { right: parent.right; rightMargin: 26 }
            y: 19
            text: raiz.digitando ? (raiz.controle ? qsTr("Os botões vão para o programa") : qsTr("O teclado está no terminal")) : Terminal.rolagem > 0 ? qsTr("%1 linhas acima").arg(Terminal.rolagem) : ""
            color: raiz.digitando ? Tema.destaque : "#a3b1be"
            font { family: Tema.fonte; pixelSize: 18; weight: Font.Medium }
        }
        // Desenhado nos pixels reais da tela, para a letra sair nítida em qualquer resolução.
        Item {
            anchors { fill: parent; leftMargin: 26; rightMargin: 26; topMargin: 58; bottomMargin: 20 }
            clip: true
            TelaTerminal {
                id: tela
                readonly property real k: Tema.escala
                readonly property real tamanho: Ajustes.revisao >= 0 ? Ajustes.valor("letraTerminal", 22) : 22
                terminal: Terminal
                width: parent.width * k; height: parent.height * k
                scale: 1 / k; transformOrigin: Item.TopLeft
                letra: tamanho * k
                digitando: raiz.digitando
                focus: true
            }
        }
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton; onClicked: { raiz.forceActiveFocus(); if (Terminal.ativo) raiz.digitando = true; else Terminal.iniciar() } onWheel: (w) => Terminal.rolar(w.angleDelta.y > 0 ? 3 : -3) }
        Column {
            visible: !Terminal.ativo
            anchors.centerIn: parent
            spacing: 14
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: fim.implicitWidth + 60; height: 70; radius: Tema.curva(35); color: Tema.painel; border { width: 2; color: Tema.borda }
                Text { id: fim; anchors.centerIn: parent; text: Terminal.erro || qsTr("A sessão terminou"); color: Tema.texto; font { family: Tema.fonte; pixelSize: 24; weight: Font.DemiBold } }
            }
        }
    }
}
