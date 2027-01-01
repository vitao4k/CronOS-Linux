import QtQuick
import CronOS.Nucleo

Item {
    id: raiz
    property var dado: ({})
    property bool focado: false
    readonly property bool adicionar: dado.acao === "adicionar"
    readonly property bool daLoja: dado.acao === "loja"      // jogo da conta Epic/GOG, instalado ou não
    readonly property bool capaPronta: { Imagens.revisao; return daLoja && Imagens.algumaPronta(capas) }
    readonly property var capas: [dado.capaUrl || ""].concat(dado.capas || [], [dado.heroiUrl || ""])
    readonly property var baixando: { Downloads.fila; return daLoja ? Downloads.item(dado.loja, dado.id) : ({}) }
    signal acionado()
    scale: focado ? 1.025 : 1
    z: focado ? 2 : 1
    Behavior on scale { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }

    Contorno { ativo: raiz.focado; raio: Tema.raio }

    // Cartão "Adicionar Executável"
    Rectangle {
        anchors.fill: parent
        visible: raiz.adicionar
        radius: Tema.raio
        color: Tema.superficie
        border { width: 2; color: Tema.borda2 }
        Column {
            anchors.centerIn: parent
            width: parent.width - 48
            spacing: 18
            Glifo { nome: "mais"; tamanho: 76; cor: Tema.glifo; anchors.horizontalCenter: parent.horizontalCenter }
            Text {
                width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                text: qsTr("Adicionar Executável"); color: Tema.texto
                font { family: Tema.fonte; pixelSize: 24; weight: Font.DemiBold }
            }
            Text {
                width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                text: qsTr("Jogo, script ou AppImage"); color: Tema.textoFraco
                font { family: Tema.fonte; pixelSize: 20 }
            }
        }
    }

    // Cartão de jogo
    Item {
        anchors.fill: parent
        visible: !raiz.adicionar
        Image {
            // Só a parte visível: o rodapé do cartão não cobre a arte
            width: parent.width; height: parent.height - 104 + Tema.raio
            asynchronous: true
            sourceSize: Tema.nitido(width, height)
            opacity: raiz.daLoja && !raiz.dado.instalado && !raiz.focado ? 0.72 : 1
            source: {
                if (raiz.adicionar || !raiz.dado.nome) return ""
                Imagens.revisao
                const arte = raiz.daLoja ? Imagens.arteDe(raiz.dado.nome, raiz.capas) : raiz.dado.arte
                return arte ? "image://arte/capa/" + arte + "/" + Math.round(1000 * Tema.raio / width) : ""
            }
        }
        Text {   // iniciais, quando não há capa
            visible: raiz.daLoja ? !raiz.capaPronta : !!raiz.dado.semArte
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -50
            text: (raiz.dado.nome || "").split(/\s+/).slice(0, 2).map(p => p.charAt(0)).join("").toLocaleUpperCase()
            color: "#d9ffffff"
            font { family: Tema.fonte; pixelSize: 110; weight: Font.Black }
        }
        Glifo {
            visible: !!raiz.dado.favorito
            nome: "estrelacheia"; cor: Tema.aviso; tamanho: 34
            anchors { right: parent.right; top: parent.top; margins: 16 }
        }
        SeloNovo {
            visible: !!raiz.dado.atualizar
            girando: raiz.baixando.estado === "baixando"
            anchors { left: parent.left; top: parent.top; margins: 14 }
        }
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 104
            radius: Tema.raio
            color: Tema.opaco
            Rectangle { width: parent.width; height: Tema.raio; color: parent.color }
            Column {
                anchors { left: parent.left; leftMargin: 20; right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 8
                Text {
                    width: parent.width
                    text: raiz.dado.nome || ""
                    elide: Text.ElideRight
                    color: Tema.texto
                    font { family: Tema.fonte; pixelSize: 24; weight: Font.DemiBold }
                }
                Item {
                    width: parent.width; height: 32
                    Text {
                        anchors { left: parent.left; right: selo.visible ? selo.left : parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                        readonly property bool aberto: !!raiz.dado.id && Executor.atualId === raiz.dado.id
                        readonly property bool novidade: !!raiz.dado.atualizar
                        text: aberto ? qsTr("Aberto agora")
                            : raiz.baixando.chave ? (raiz.baixando.estado === "baixando" ? qsTr("Baixando %1%").arg(Math.floor(raiz.baixando.pct)) : raiz.baixando.estado === "erro" ? qsTr("Erro no download") : raiz.baixando.estado === "pausado" ? qsTr("Pausado") : qsTr("Na fila"))
                            : novidade ? qsTr("Atualizar")
                            : raiz.daLoja ? (raiz.dado.impedimento ? qsTr("Não disponível aqui") : raiz.dado.instalado ? qsTr("Instalado") : qsTr("Para instalar"))
                            : raiz.dado.sumiu ? qsTr("Arquivo ausente") : raiz.dado.origemNome || ""
                        elide: Text.ElideRight
                        color: aberto || (raiz.daLoja && raiz.dado.instalado && !novidade) ? Tema.verde : raiz.baixando.chave || novidade ? Tema.destaque : raiz.dado.sumiu ? Tema.perigo : Tema.textoFraco
                        font { family: Tema.fonte; pixelSize: 20 }
                    }
                    Rectangle {
                        id: selo
                        visible: !raiz.daLoja
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        width: st.implicitWidth + 24; height: 32; radius: Tema.curva(16)
                        color: raiz.dado.execucao === "proton" ? "#24588f" : "#15697a"
                        Text {
                            id: st
                            anchors.centerIn: parent
                            text: raiz.dado.execucao === "proton" ? "Proton" : qsTr("Nativo")
                            color: Tema.sobreArte
                            font { family: Tema.fonte; pixelSize: 17; weight: Font.Medium }
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        visible: !raiz.adicionar
        radius: Tema.raio
        color: "transparent"
        border { width: 2; color: Tema.borda }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: raiz.acionado() }
}
