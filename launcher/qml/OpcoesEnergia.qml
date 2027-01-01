import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Desligar, reiniciar, ir para o desktop e desligar o controle, lado a lado.
Row {
    id: raiz
    property int indice: 0
    property bool focado: false
    property bool grande: true
    property string endereco                    // do controle em uso, se ele está no Bluetooth
    signal escolhido(string acao)
    readonly property var opcoes: { const p = Energia.pode; return [
        { id: "desligar", nome: qsTr("Desligar"), glifo: "sair", sim: p.includes("desligar") },
        { id: "reiniciar", nome: qsTr("Reiniciar"), glifo: "atualizar", sim: p.includes("reiniciar") },
        { id: "desktop", nome: Sistema.console ? qsTr("Ir para o desktop") : qsTr("Fechar o launcher"), glifo: "janela", sim: true },
        { id: "controle", nome: qsTr("Desligar controle"), glifo: "controle", sim: endereco !== "" }].filter(o => o.sim) }
    spacing: grande ? 22 : 12
    function preparar() { Energia.atualizar(); endereco = Controle.semFio(); indice = 0 }
    function mover(d) { indice = T.limitar(indice + d, 0, opcoes.length - 1) }
    function escolher(n) { if (opcoes[n]) escolhido(opcoes[n].id) }

    Repeater {
        model: raiz.opcoes
        Rectangle {
            id: bloco
            required property int index
            required property var modelData
            readonly property bool sel: raiz.focado && index === raiz.indice
            width: raiz.grande ? 208 : (raiz.width - raiz.spacing * (raiz.opcoes.length - 1)) / raiz.opcoes.length
            height: raiz.grande ? 208 : 116
            radius: Tema.curva(20)
            color: sel ? Tema.tecla2 : Tema.linha
            Contorno { raio: bloco.radius; ativo: bloco.sel }
            Column {
                anchors.centerIn: parent
                width: parent.width - 16
                spacing: raiz.grande ? 18 : 8
                Glifo { nome: bloco.modelData.glifo; tamanho: raiz.grande ? 64 : 34; cor: bloco.modelData.id === "desligar" ? Tema.perigo : Tema.texto; anchors.horizontalCenter: parent.horizontalCenter }
                Text {
                    width: parent.width; height: raiz.grande ? 56 : 42
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap
                    text: bloco.modelData.nome; color: Tema.texto; lineHeight: 0.95
                    font { family: Tema.fonte; pixelSize: raiz.grande ? 22 : 17; weight: Font.DemiBold }
                }
            }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { raiz.indice = bloco.index; raiz.escolher(bloco.index) } }
        }
    }
}
