import QtQuick

// Arte grande do jogo selecionado, com troca suave.
Item {
    id: raiz
    property string arte
    property bool vezDaA: true
    onArteChanged: espera.restart()
    Component.onCompleted: trocar()
    // Ao passar rápido pelos cartões, só carrega a arte em que o usuário parou.
    Timer { id: espera; interval: 110; onTriggered: raiz.trocar() }
    function trocar() {
        vezDaA = !vezDaA
        const alvo = vezDaA ? a : b
        alvo.source = arte ? "image://arte/heroi/" + arte + "/0" : ""
    }
    component Camada: Image {
        property bool ativa
        anchors.fill: parent
        sourceSize: Tema.nitido(width, height)
        cache: false
        asynchronous: true
        opacity: ativa && status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 320; easing.type: Easing.InOutQuad } }
        // Libera a memória da arte que já saiu da tela.
        onOpacityChanged: if (opacity === 0 && !ativa) source = ""
    }
    Camada { id: a; ativa: raiz.vezDaA }
    Camada { id: b; ativa: !raiz.vezDaA }
}
