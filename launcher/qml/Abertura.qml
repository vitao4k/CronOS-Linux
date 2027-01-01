import QtQuick
import CronOS.Nucleo

// O fim da animação de inicialização: começa como ela termina (o logo no meio, no mesmo lugar e fundo) e abre para o launcher.
Rectangle {
    id: raiz
    signal terminou()
    color: "#050a12"
    Item {
        id: marca
        width: 360; height: 420
        scale: Tema.escala
        anchors { centerIn: parent; verticalCenterOffset: 0 }
        Glifo { id: logo; nome: "marca"; cor: "#4fcbe2"; tamanho: 254; x: 53; y: 53 - 30 + 30 }
        Text { anchors.horizontalCenter: parent.horizontalCenter; y: 346; text: Sistema.nome; color: "#eef6fa"; font { family: Tema.fonte; pixelSize: 44; weight: Font.Bold } }
    }
    SequentialAnimation {
        running: true
        // Os primeiros quadros são os mais pesados: o resto do launcher está sendo montado atrás.
        PauseAnimation { duration: 500 }
        NumberAnimation { target: marca; property: "scale"; to: Tema.escala * 1.08; duration: 420; easing.type: Easing.OutCubic }
        ParallelAnimation {
            NumberAnimation { target: marca; property: "scale"; to: Tema.escala * 1.9; duration: 460; easing.type: Easing.InCubic }
            NumberAnimation { target: marca; property: "opacity"; to: 0; duration: 380 }
            NumberAnimation { target: raiz; property: "opacity"; to: 0; duration: 460; easing.type: Easing.InQuad }
        }
        ScriptAction { script: raiz.terminou() }
    }
}
