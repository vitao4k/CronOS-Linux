import QtQuick
import CronOS.Nucleo

// O que está sendo aplicado agora, pelo serviço de ajustes ou pelo instalador do Visual C++: o que é, em que ponto está, e quanto
// falta. Fica embaixo, em qualquer página.
Rectangle {
    id: raiz
    readonly property bool vc: VisualC.instalando
    readonly property int pct: vc ? VisualC.pct : Ajudante.pct
    readonly property bool ativo: vc || Ajudante.instalando || (Ajudante.ocupado && !Ajudante.pergunta.tipo && Ajudante.titulo !== "" && Ajudante.op !== "instalar")     // a instalação tem a tela dela
    readonly property bool semFim: vc ? pct < 0 : Ajudante.instalando || pct < 0
    width: 820; height: 104; radius: Tema.curva(22)
    color: Tema.opaco
    border { width: 2; color: Tema.destaque }
    opacity: ativo ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 180 } }
    Girando { x: 26; y: 24; width: 32; height: 32; ativo: raiz.ativo }
    Text {
        x: 78; y: 16; width: parent.width - 190; elide: Text.ElideRight; textFormat: Text.PlainText
        text: raiz.vc ? qsTr("Preparando %1").arg(VisualC.nome) : Ajudante.instalando ? qsTr("Autorizando os ajustes deste PC") : Ajudante.titulo; color: Tema.texto
        font { family: Tema.fonte; pixelSize: 23; weight: Font.DemiBold }
    }
    Text {
        x: 78; y: 48; width: parent.width - 110; elide: Text.ElideRight; textFormat: Text.PlainText
        text: raiz.vc ? VisualC.texto : Ajudante.instalando ? qsTr("Só desta vez.") : Ajudante.texto || qsTr("Aplicando..."); color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 19 }
    }
    Text {
        visible: !raiz.semFim
        anchors { right: parent.right; rightMargin: 28 } y: 16
        text: raiz.pct + "%"; color: Tema.destaque
        font { family: Tema.fonte; pixelSize: 23; weight: Font.DemiBold }
    }
    Rectangle {
        id: trilho
        x: 78; y: 82; width: parent.width - 106; height: 6; radius: 3; color: Tema.trilho; clip: true
        Rectangle { visible: !raiz.semFim; height: 6; radius: 3; color: Tema.destaque; width: trilho.width * Math.max(0, raiz.pct) / 100; Behavior on width { NumberAnimation { duration: 400 } } }
        // Anda em passos, pelo mesmo motivo do Girando.
        Rectangle { id: vai; visible: raiz.semFim; height: 6; width: 160; radius: 3; color: Tema.destaque }
        Timer { interval: 100; repeat: true; running: raiz.ativo && raiz.semFim; onTriggered: vai.x = vai.x > trilho.width ? -160 : vai.x + 40 }
    }
}
