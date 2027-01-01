import QtQuick
import CronOS.Nucleo

// O texto da proteção de temperatura: na janela por cima do jogo e no Painel Rápido.
Rectangle {
    id: caixa
    property bool aliviou: false             // o desligamento foi cancelado
    readonly property bool fim: Temperatura.fase === "desligando"
    width: 860; height: corpo.height + 60
    radius: Tema.curva(26)
    color: Tema.painel
    border { width: 3; color: caixa.aliviou ? Tema.verde : caixa.fim ? Tema.perigo : Tema.aviso }
    Glifo { x: 34; y: 34; nome: caixa.aliviou ? "certo" : "alerta"; tamanho: 54; cor: caixa.border.color }
    Column {
        id: corpo
        x: 116; y: 30; width: parent.width - x - 36
        spacing: 10
        Text {
            width: parent.width; wrapMode: Text.WordWrap; color: Tema.texto
            text: caixa.aliviou ? qsTr("A temperatura baixou") : caixa.fim ? qsTr("O PC vai desligar em %1:%2").arg(Math.floor(Temperatura.faltam / 60)).arg(("0" + Temperatura.faltam % 60).slice(-2)) : qsTr("Temperatura alta")
            font { family: Tema.fonte; pixelSize: 32; weight: Font.Bold }
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.15; color: Tema.textoMedio
            text: caixa.aliviou ? qsTr("O desligamento foi cancelado. O clock volta ao normal quando esfriar mais.")
                : caixa.fim ? qsTr("%1 em %2 graus. %3 Feche o jogo se não baixar: segure o botão central do controle.").arg(Temperatura.quem).arg(Temperatura.graus).arg(Temperatura.reduzido ? qsTr("O clock já foi reduzido.") : "")
                : qsTr("%1 em %2 graus. Se continuar assim por 2 minutos, o clock diminui e o PC se prepara para desligar.").arg(Temperatura.quem).arg(Temperatura.graus)
            font { family: Tema.fonte; pixelSize: 23 }
        }
        Rectangle {
            visible: caixa.fim && !caixa.aliviou
            width: parent.width; height: 8; radius: 4; color: Tema.trilho
            Rectangle { height: 8; radius: 4; color: Tema.perigo; width: parent.width * Math.min(1, Temperatura.faltam / 120) }
        }
    }
}
