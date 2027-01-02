// Teclado na tela das janelas de login e de sites. Fica por cima da página, sem nunca mudar o tamanho dela: uma página que encolhe se
// redesenha, tira a seleção do campo e fecharia o teclado, que abriria de novo, e assim por diante.
// Abre com um clique do controle em um campo ou com Y, e só fecha quando a pessoa manda. Os botões do controle chegam por receber().
import QtQuick

Item {
    id: raiz
    property real e: 1
    property bool aberto: false
    property bool maiuscula: false
    property bool travada: false         // dois toques em maiúscula: fica até outro toque
    property bool simbolos: false
    property int linha: 1
    property int coluna: 0
    property int subir: 0                // quanto a página sobe para o campo não ficar atrás do teclado
    readonly property var letras: ["1234567890-", "qwertyuiop@", "asdfghjklç_", "zxcvbnm,./:"]
    readonly property var outros: ["áàâãéêíóôõú", "üñ!?@#$%&*+", "()[]{}=<>|\\", "\";'~^`°ª€£§"]
    readonly property var especiais: [{ id: "maiuscula", texto: "Maiúsc.", l: 2 }, { id: "simbolos", texto: simbolos ? "abc" : "áã#", l: 1 },
        { id: "espaco", texto: "espaço", l: 2 }, { id: "apagar", texto: "Apagar", l: 2 }, { id: "proximo", texto: "Próximo campo", l: 2 }, { id: "enter", texto: "Enter", l: 2 }]
    readonly property int tab: 0x01000001
    readonly property int enter: 0x01000004
    readonly property int apagar: 0x01000003
    height: 424 * e
    visible: aberto
    onAbertoChanged: Canal.avisarTeclado(aberto)

    // y: onde foi o clique, na tela da janela, ou -1. topo e area: o começo da página e a altura dela.
    function abrir(y, topo, area) {
        const livre = area - height
        subir = y < 0 ? 0 : Math.round(Math.max(0, Math.min(height, y - topo - livre * 0.45)))
        maiuscula = travada = false; simbolos = false; linha = 1; coluna = 0
        aberto = true
    }
    function fechar() { aberto = false; subir = 0 }
    function especialEm(c) { let s = 0; for (let i = 0; i < especiais.length; i++) { s += especiais[i].l; if (c < s) return i } return especiais.length - 1 }
    function inicioDe(i) { let s = 0; for (let k = 0; k < i; k++) s += especiais[k].l; return s }
    function acionarEspecial(id) {
        if (id === "maiuscula") { if (maiuscula && !travada) travada = true; else { maiuscula = !maiuscula; travada = false } }
        else if (id === "simbolos") simbolos = !simbolos
        else if (id === "espaco") Canal.digitar(" ")
        else if (id === "apagar") Canal.apertar(apagar)
        else if (id === "proximo") Canal.apertar(tab)
        else { Canal.apertar(enter); fechar() }
    }
    function acionar() {
        if (linha === 4) { acionarEspecial(especiais[especialEm(coluna)].id); return }
        const c = (simbolos ? outros : letras)[linha].charAt(coluna)
        Canal.digitar(maiuscula ? c.toLocaleUpperCase() : c)
        maiuscula = travada
    }
    function lado(d) {
        if (linha < 4) coluna = (coluna + d + 11) % 11
        else coluna = inicioDe((especialEm(coluna) + d + especiais.length) % especiais.length)
    }
    // As mesmas teclas que o launcher usa: ver Controle.
    function receber(k) {
        if (k === Qt.Key_Up) linha = (linha + 4) % 5
        else if (k === Qt.Key_Down) linha = (linha + 1) % 5
        else if (k === Qt.Key_Left) lado(-1)
        else if (k === Qt.Key_Right) lado(1)
        else if (k === Qt.Key_Select) acionar()
        else if (k === Qt.Key_Back) fechar()
        else if (k === Qt.Key_F2) Canal.apertar(apagar)
        else if (k === Qt.Key_F3) Canal.digitar(" ")
        else if (k === Qt.Key_F10) acionarEspecial("enter")
        else if (k === Qt.Key_PageUp) Canal.apertar(Qt.Key_Left)
        else if (k === Qt.Key_PageDown) Canal.apertar(tab)
    }

    component Tecla: Rectangle {
        property string texto
        property bool sel
        property bool ligada
        signal apertada()
        height: 62 * raiz.e; radius: 14 * raiz.e
        color: sel ? "#4cc2f1" : ligada ? "#35506a" : ma.containsMouse ? "#2c4052" : "#1f2f3e"
        Text { anchors.centerIn: parent; textFormat: Text.PlainText; text: parent.texto; color: parent.sel ? "#04121c" : "#ffffff"; font { family: "Inter"; pixelSize: (parent.texto.length > 2 ? 22 : 27) * raiz.e; weight: Font.Medium } }
        MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: parent.apertada() }
    }
    // Nada do que for clicado aqui pode cair na página que está atrás.
    Rectangle {
        anchors.fill: parent; color: "#0d1720"
        Rectangle { width: parent.width; height: 2; color: "#33ffffff" }
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.RightButton; onWheel: (w) => w.accepted = true }
    }
    Column {
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 16 * raiz.e }
        spacing: 8 * raiz.e
        Repeater {
            model: 4
            Row {
                id: fila
                required property int index
                spacing: 8 * raiz.e
                Repeater {
                    model: 11
                    Tecla {
                        required property int index
                        readonly property string letra: (raiz.simbolos ? raiz.outros : raiz.letras)[fila.index].charAt(index)
                        width: 110 * raiz.e
                        texto: raiz.maiuscula ? letra.toLocaleUpperCase() : letra
                        sel: raiz.linha === fila.index && raiz.coluna === index
                        onApertada: { raiz.linha = fila.index; raiz.coluna = index; raiz.acionar() }
                    }
                }
            }
        }
        Row {
            spacing: 8 * raiz.e
            Repeater {
                model: raiz.especiais
                Tecla {
                    required property int index
                    required property var modelData
                    width: (modelData.l * 118 - 8) * raiz.e
                    texto: modelData.id === "maiuscula" && raiz.travada ? "MAIÚSC." : modelData.texto; ligada: modelData.id === "maiuscula" && raiz.maiuscula
                    sel: raiz.linha === 4 && raiz.especialEm(raiz.coluna) === index
                    onApertada: { raiz.linha = 4; raiz.coluna = raiz.inicioDe(index); raiz.acionarEspecial(modelData.id) }
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "A: digitar     X: apagar     Y: espaço     RB: próximo campo     Menu: Enter     B: fechar o teclado"
            color: "#a3b1be"; font { family: "Inter"; pixelSize: 19 * raiz.e }
        }
    }
}
