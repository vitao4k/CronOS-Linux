import QtQuick
import CronOS.Nucleo

// Desenho do botão certo: Xbox, PlayStation ou teclado, conforme o que está em uso.
Rectangle {
    id: raiz
    property string botao           // a b x y ombros l1 r1 menu
    property string texto           // ou um nome de tecla qualquer
    readonly property var nomes: ({
        "xbox":        { a: "A", b: "B", x: "X", y: "Y", l1: "LB", r1: "RB", ombros: "LB RB", menu: "☰" },
        "playstation": { a: "✕", b: "○", x: "□", y: "△", l1: "L1", r1: "R1", ombros: "L1 R1", menu: "☰" },
        "teclado":     { a: "Enter", b: "Esc", x: "F2", y: "F3", l1: "PgUp", r1: "PgDn", ombros: "PgUp PgDn", menu: "F10" }
    })
    readonly property bool trocado: Controle.trocarAB && Controle.estilo !== "teclado"
    readonly property string rotulo: texto || nomes[Controle.estilo][trocado && botao === "a" ? "b" : trocado && botao === "b" ? "a" : botao] || ""
    height: 30
    width: rotulo.length > 1 ? txt.implicitWidth + 18 : 30
    radius: rotulo.length > 1 ? 8 : 15
    color: "transparent"
    border.width: 2
    border.color: Tema.textoMudo
    Text {
        id: txt
        anchors.centerIn: parent
        text: raiz.rotulo
        color: Tema.texto
        font { family: Tema.fonte; pixelSize: 16; weight: Font.DemiBold }
    }
}
