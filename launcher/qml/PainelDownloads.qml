import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

FocusScope {
    id: raiz
    property bool aberto: false
    property int indice: 0
    readonly property var itens: Downloads.fila
    readonly property var atual: itens[indice]
    signal fechar()
    signal opcoes(var d)
    signal verNaSteam()
    readonly property bool andando: !!atual && (atual.estado === "baixando" || atual.estado === "fila" || atual.estado === "jogo")
    readonly property var dicas: (atual && atual.externo ? [{ b: "a", t: qsTr("Abrir na Steam") }] : atual ? [{ b: "a", t: andando ? qsTr("Pausar") : qsTr("Continuar") }, { b: "x", t: qsTr("Opções") }] : []).concat([{ b: "b", t: qsTr("Voltar") }])
    onItensChanged: indice = Math.min(indice, Math.max(0, itens.length - 1))
    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Up) indice = Math.max(0, indice - 1)
        else if (e.key === Qt.Key_Down) indice = Math.min(Math.max(0, itens.length - 1), indice + 1)
        else if (T.confirma(e.key)) { if (!atual || e.isAutoRepeat) {} else if (atual.externo) verNaSteam(); else andando ? Downloads.pausar(atual.chave) : Downloads.retomar(atual.chave) }
        else if (T.opcoes(e.key)) { if (atual && !atual.externo) opcoes(atual) }
        else if (T.volta(e.key)) fechar()
        e.accepted = true
    }
    Rectangle { anchors.fill: parent; color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Text { x: Tema.margem; y: 44; text: qsTr("DOWNLOADS"); color: Tema.texto; font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 } }
    Text {
        x: Tema.margem; y: 104
        text: raiz.itens.some(d => d.externo) ? qsTr("Os da Steam são feitos por ela, em segundo plano. O andamento é aproximado.") : qsTr("Os downloads fazem uma pausa enquanto um jogo está aberto, e continuam depois."); color: Tema.textoFraco
        font { family: Tema.fonte; pixelSize: 21 }
    }
    Text { visible: !raiz.itens.length; anchors.centerIn: parent; text: qsTr("Nada na fila."); color: Tema.textoFraco; font { family: Tema.fonte; pixelSize: 28 } }
    ListView {
        x: Tema.margem; width: parent.width - 2 * Tema.margem
        anchors { top: parent.top; topMargin: 170; bottom: parent.bottom; bottomMargin: Tema.alturaRodape + 10 }
        model: raiz.itens.length
        spacing: 18
        currentIndex: raiz.indice
        topMargin: 8
        interactive: false
        delegate: Rectangle {
            id: linha
            required property int index
            readonly property var d: raiz.itens[index] || ({})
            width: ListView.view.width; height: 140; radius: Tema.curva(22)
            color: index === raiz.indice ? Tema.linhaAtiva : Tema.painel
            border { width: 2; color: Tema.borda }
            Contorno { raio: Tema.curva(22); ativo: linha.index === raiz.indice && raiz.activeFocus }
            Image {
                x: 20; anchors.verticalCenter: parent.verticalCenter; width: 78; height: 104
                sourceSize: Tema.nitido(width, height); asynchronous: true
                source: { Imagens.revisao; return linha.d.nome ? "image://arte/capa/" + Imagens.arte(linha.d.nome, linha.d.capaUrl || "") + "/120" : "" }
            }
            Text { x: 124; y: 24; width: parent.width - 460; elide: Text.ElideRight; textFormat: Text.PlainText; text: linha.d.nome || ""; color: Tema.texto; font { family: Tema.fonte; pixelSize: 28; weight: Font.DemiBold } }
            Text {
                anchors { right: parent.right; rightMargin: 30 } y: 30
                text: (linha.d.externo ? "Steam  •  " : "") + (linha.d.tipo === "atualizar" ? qsTr("Atualização") : linha.d.tipo === "reparar" ? qsTr("Verificação") : qsTr("Instalação")); color: Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 20 }
            }
            Text {
                x: 124; y: 64; width: parent.width - 160; elide: Text.ElideRight
                text: Tema.textoDownload(linha.d); color: linha.d.estado === "erro" ? Tema.perigo : Tema.textoMedio
                font { family: Tema.fonte; pixelSize: 21 }
            }
            Rectangle {
                x: 124; y: 102; width: parent.width - 154; height: 12; radius: 6; color: Tema.trilho
                Rectangle { width: Math.max(parent.height, parent.width * (linha.d.pct || 0) / 100); height: parent.height; radius: 6; color: linha.d.estado === "baixando" ? Tema.destaque : Tema.textoFraco }
            }
            MouseArea { anchors.fill: parent; onClicked: raiz.indice = linha.index }
        }
    }
}
