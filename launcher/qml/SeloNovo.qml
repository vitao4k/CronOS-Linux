import QtQuick
import CronOS.Nucleo

// No canto da capa: há uma versão nova deste jogo.
Rectangle {
    id: raiz
    property bool girando: false     // baixando agora
    width: 50; height: 50; radius: 25
    color: Tema.destaque
    border { width: 3; color: "#cc050a12" }
    Glifo {
        anchors.centerIn: parent
        nome: "atualizar"; cor: Tema.textoSobre(Tema.destaque); tamanho: 28
        RotationAnimation on rotation { running: raiz.girando && raiz.visible; from: 0; to: 360; duration: 1600; loops: Animation.Infinite }
    }
}
