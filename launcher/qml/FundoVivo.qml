import QtQuick
import CronOS.Nucleo

// O fundo do launcher. Nos temas de época, algumas peças se movem devagar por cima dele.
// Para sozinho com um jogo aberto, com o launcher atrás de outra janela e depois de dois minutos sem ninguém usar.
Item {
    id: raiz
    readonly property string tema: Tema.temaAtual
    readonly property bool vivo: !!Tema.paleta.vivo && Tema.ajuste("fundoVivo", true)
    property bool parado: false
    readonly property bool anda: vivo && !parado && !Executor.ativo && Window.active
    clip: true

    Timer { id: descanso; interval: 120000; running: raiz.vivo; onTriggered: raiz.parado = true }
    Connections { target: Controle; enabled: raiz.vivo; function onAtividade() { raiz.parado = false; descanso.restart() } }

    Image { anchors.fill: parent; source: "image://arte/fundo/" + raiz.tema; sourceSize: Tema.nitido(raiz.width, raiz.height) }

    component Peca: Image {
        property string nome
        source: "image://arte/vivo/" + nome
        sourceSize: Tema.nitido(width, height)
        asynchronous: true
    }
    component Gira: NumberAnimation { loops: Animation.Infinite; running: true; paused: !raiz.anda }
    component Vaivem: SequentialAnimation {
        id: vv
        property Item alvo
        property string prop
        property real de
        property real ate
        property int tempo: 9000
        loops: Animation.Infinite; running: true; paused: !raiz.anda
        NumberAnimation { target: vv.alvo; property: vv.prop; from: vv.de; to: vv.ate; duration: vv.tempo; easing.type: Easing.InOutSine }
        NumberAnimation { target: vv.alvo; property: vv.prop; from: vv.ate; to: vv.de; duration: vv.tempo; easing.type: Easing.InOutSine }
    }

    Loader {
        anchors.fill: parent
        active: raiz.vivo
        sourceComponent: ({ nucleo: nucleo, laminas: laminas, cristal: cristal, onda: onda })[raiz.tema] || null
    }

    Component {
        id: nucleo
        Item {
            readonly property real cx: width * 0.82
            readonly property real cy: height * 0.42
            Peca { id: brasa; nome: "brasa"; width: 620; height: 620; x: parent.cx - 310; y: parent.cy - 310; Vaivem { alvo: brasa; prop: "opacity"; de: 0.35; ate: 0.75; tempo: 3800 } }
            Peca { nome: "anel1"; width: 860; height: 860; x: parent.cx - 430; y: parent.cy - 430; opacity: 0.6; Gira on rotation { from: 0; to: 360; duration: 90000 } }
            Peca { nome: "anel2"; width: 560; height: 560; x: parent.cx - 280; y: parent.cy - 280; opacity: 0.7; Gira on rotation { from: 360; to: 0; duration: 60000 } }
        }
    }
    Component {
        id: laminas
        Item {
            Peca { id: f3; nome: "faixa3"; width: 900; height: parent.height; Vaivem { alvo: f3; prop: "x"; de: 700; ate: 900; tempo: 14000 } }
            Peca { id: f2; nome: "faixa2"; width: 620; height: parent.height; Vaivem { alvo: f2; prop: "x"; de: 1290; ate: 1170; tempo: 17000 } }
            Peca { id: f1; nome: "faixa1"; width: 760; height: parent.height; Vaivem { alvo: f1; prop: "x"; de: 1180; ate: 1330; tempo: 12000 } }
        }
    }
    Component {
        id: cristal
        Item {
            id: campo
            Repeater {
                model: 15
                Peca {
                    id: bloco
                    required property int index
                    // Espalhados de um jeito fixo: os do fundo são menores, mais apagados e mais lentos.
                    readonly property real perto: ((index * 7) % 15) / 14
                    readonly property real lado: 60 + 190 * perto * perto
                    readonly property real inicio: (index * 0.4142 + 0.13) % 1
                    nome: "bloco" + (index % 3 + 1)
                    width: lado; height: lado
                    x: campo.width * (0.3 + 0.72 * ((index * 0.618 + 0.4) % 1)) - lado / 2
                    opacity: 0.2 + 0.4 * perto
                    property real passo: inicio
                    y: (campo.height + lado) * (1 - passo % 1) - lado
                    Gira on passo { from: bloco.inicio; to: bloco.inicio + 1; duration: 150000 - 80000 * bloco.perto }
                    Vaivem { alvo: bloco; prop: "rotation"; de: -12 - bloco.index; ate: 12 + bloco.index; tempo: 16000 + bloco.index * 900 }
                }
            }
        }
    }
    Component {
        id: onda
        Item {
            id: mar
            Repeater {
                model: 3
                Peca {
                    required property int index
                    nome: "fita" + (index + 1)
                    width: mar.width * 2; height: 420
                    y: mar.height * (0.4 + index * 0.1)
                    opacity: 0.85 - index * 0.2
                    // Cada fita tem dois períodos na largura toda: andar metade dela fecha a volta.
                    Gira on x { from: index % 2 ? -mar.width : 0; to: index % 2 ? 0 : -mar.width; duration: 46000 + index * 17000 }
                }
            }
        }
    }
}
