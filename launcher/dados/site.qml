// Janela de páginas da internet. Roda separada do launcher, com o Qt do sistema:
//   abrir-login site.qml -- https://... (pasta | -) (sites | loja | loja-espera)
// "loja": usa a sessão do login da Epic ou da GOG. "espera": antes vem, pela entrada padrão, o endereço que conecta.
// "-": nada é gravado. Com uma pasta, os logins dos sites continuam na próxima vez.
import QtQuick
import QtQuick.Window
import QtWebEngine

Window {
    id: janela
    readonly property var dados: Qt.application.arguments.slice(-3)
    readonly property bool lembrar: dados[1] !== "-"
    readonly property real e: Math.max(0.6, Math.min(quadro.width / 1920, quadro.height / 1080))
    readonly property var vista: outra.aberta ? outra : pagina
    readonly property string site: { const m = ("" + vista.url).match(/^https:\/\/([^\/:?#]+)/); return m ? m[1] : "" }
    property bool telaCheia: false
    onTelaCheiaChanged: if (!Canal.gamescope) visibility = telaCheia ? Window.FullScreen : Window.Windowed
    readonly property bool espera: dados[2] === "loja-espera"
    property bool chegou: false
    // Uma janela no meio da tela, e não a tela toda. No Gamescope ela ocupa tudo, com as bordas transparentes.
    readonly property real parte: 0.84
    readonly property bool inteira: telaCheia
    flags: Qt.Window | Qt.FramelessWindowHint
    visible: false
    width: Canal.gamescope ? Screen.width : Math.round(Screen.width * parte)
    height: Canal.gamescope ? Screen.height : Math.round(Screen.height * parte)
    x: Screen.virtualX + Math.round((Screen.width - width) / 2)
    y: Screen.virtualY + Math.round((Screen.height - height) / 2)
    color: Canal.gamescope ? "#99040810" : "#070d15"
    title: vista.title || site

    function fecharOutra() { outra.aberta = false; outra.stop(); outra.url = "about:blank"; pagina.forceActiveFocus() }
    // B e Esc: fecham o que estiver por cima. Sem nada por cima, a janela.
    function voltar() {
        if (teclado.aberto) teclado.fechar()
        else if (telaCheia) vista.triggerWebAction(WebEngineView.ExitFullScreen)
        else if (outra.aberta) fecharOutra()
        else Qt.quit()
    }
    // Página de uso único que conecta: se ela falhar, abre a loja sem conta mesmo.
    function abrirPagina() { if (chegou) return; chegou = true; pagina.url = dados[0] }
    function conectando(u) { return /^https:\/\/www\.epicgames\.com\/id\/exchange\?/.test("" + u) }
    function paginaAnterior() { if (vista.canGoBack) vista.goBack(); else if (outra.aberta) fecharOutra() }
    function permitida(r) { if (r.isMainFrame && !/^(https:|about:blank|blob:https:|data:)/.test("" + r.url)) r.reject() }
    Connections { target: Canal; function onEsc() { janela.voltar() } function onAnterior() { janela.paginaAnterior() } }

    component Pagina: WebEngineView {
        zoomFactor: Math.max(1, janela.e * 1.25)
        backgroundColor: "#070d15"
        settings.pluginsEnabled: false
        settings.fullScreenSupportEnabled: true
        settings.javascriptCanAccessClipboard: false
        settings.allowRunningInsecureContent: false
        onNavigationRequested: (r) => janela.permitida(r)
        onFullScreenRequested: (r) => { janela.telaCheia = r.toggleOn; r.accept() }
        onCertificateError: (c) => c.rejectCertificate()
        onPermissionRequested: (p) => p.deny()
    }

    Rectangle {
        id: quadro
        width: Canal.gamescope && !janela.inteira ? Math.round(janela.width * janela.parte) : janela.width
        height: Canal.gamescope && !janela.inteira ? Math.round(janela.height * janela.parte) : janela.height
        anchors.centerIn: parent
        color: "#070d15"; clip: true
    Rectangle {
        id: barra
        z: 30
        width: parent.width; height: janela.telaCheia ? 0 : Math.round(76 * janela.e)
        visible: height > 0
        color: "#111b25"
        Rectangle {
            id: anterior
            x: 28 * janela.e; anchors.verticalCenter: parent.verticalCenter
            width: 56 * janela.e; height: width; radius: width / 2
            color: ma.containsMouse ? "#26384a" : "transparent"
            opacity: janela.vista.canGoBack || outra.aberta ? 1 : 0.3
            Text { anchors.centerIn: parent; text: "‹"; color: "#ffffff"; font { family: "Inter"; pixelSize: 44 * janela.e } }
            MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: janela.paginaAnterior() }
        }
        Text {
            anchors { left: anterior.right; leftMargin: 18 * janela.e; right: dica.left; rightMargin: 30 * janela.e; verticalCenter: parent.verticalCenter }
            elide: Text.ElideRight; textFormat: Text.PlainText
            text: janela.espera && !janela.chegou ? "Entrando na sua conta..." : janela.site ? janela.site + (janela.vista.loading ? "  •  carregando..." : "") : "Abrindo..."
            color: "#ffffff"; font { family: "Inter"; pixelSize: 25 * janela.e; weight: Font.DemiBold }
        }
        Text {
            id: dica
            anchors { right: fechar.left; rightMargin: 26 * janela.e; verticalCenter: parent.verticalCenter }
            text: "LB: página anterior    B ou Esc: fechar"
            color: "#a3b1be"; font { family: "Inter"; pixelSize: 20 * janela.e }
        }
        Rectangle {
            id: fechar
            anchors { right: parent.right; rightMargin: 34 * janela.e; verticalCenter: parent.verticalCenter }
            width: 150 * janela.e; height: 50 * janela.e; radius: height / 2
            color: mf.containsMouse ? "#26384a" : "#1a2733"
            border { width: 2; color: "#26ffffff" }
            Text { anchors.centerIn: parent; text: "Fechar"; color: "#ffffff"; font { family: "Inter"; pixelSize: 22 * janela.e; weight: Font.DemiBold } }
            MouseArea { id: mf; anchors.fill: parent; hoverEnabled: true; onClicked: Qt.quit() }
        }
    }
    WebEngineProfile {
        id: perfil
        storageName: janela.lembrar ? (janela.dados[2].indexOf("loja") === 0 ? "loja" : "sites") : ""
        offTheRecord: !janela.lembrar
        persistentStoragePath: janela.lembrar ? janela.dados[1] : ""
        cachePath: janela.lembrar ? janela.dados[1] + "/cache" : ""
        httpCacheType: janela.lembrar ? WebEngineProfile.DiskHttpCache : WebEngineProfile.MemoryHttpCache
        httpCacheMaximumSize: 60 * 1024 * 1024
        persistentCookiesPolicy: janela.lembrar ? WebEngineProfile.ForcePersistentCookies : WebEngineProfile.NoPersistentCookies
        httpAcceptLanguage: "pt-BR,pt;q=0.9,en;q=0.6"
        onDownloadRequested: (d) => { d.cancel(); recado.mostrar("Baixar arquivos por aqui não é possível. Use o navegador da aba Apps.") }
    }
    Pagina {
        id: pagina
        // O tamanho não depende do teclado: ver TecladoPagina.qml.
        width: parent.width; height: parent.height - barra.height; y: barra.height - teclado.subir
        profile: perfil
        onNewWindowRequested: (r) => {
            // Janela pequena (pagamento, "entrar com..."): por cima, porque ela conversa com esta. Link comum: aqui mesmo.
            if (r.destination === WebEngineNewWindowRequest.InNewDialog) { outra.aberta = true; r.openIn(outra); outra.forceActiveFocus() }
            else if (r.userInitiated && /^https:/.test("" + r.requestedUrl)) pagina.url = r.requestedUrl
        }
        onUrlChanged: if (janela.espera && !janela.chegou && /^https:/.test("" + url) && !janela.conectando(url)) janela.chegou = true
        onLoadingChanged: (i) => { if (i.status !== WebEngineView.LoadStartedStatus && janela.espera && !janela.chegou && janela.conectando(i.url)) janela.abrirPagina()
            else if (i.status === WebEngineView.LoadFailedStatus && i.errorDomain !== WebEngineView.HttpStatusCodeDomain && i.errorCode !== -3) recado.mostrar("A página não abriu. Confira a internet.") }
    }
    Pagina {
        id: outra
        property bool aberta: false
        anchors.fill: pagina
        visible: aberta
        profile: perfil
        onNewWindowRequested: (r) => r.openIn(outra)
        onWindowCloseRequested: janela.fecharOutra()
    }
    Rectangle {
        id: recado
        function mostrar(t) { texto.text = t; opacity = 1; some.restart() }
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 60 * janela.e }
        z: 60
        width: texto.implicitWidth + 60 * janela.e; height: 64 * janela.e; radius: 20 * janela.e
        color: "#1a2733"; border { width: 2; color: "#f4c04f" }
        opacity: 0; visible: opacity > 0
        Text { id: texto; anchors.centerIn: parent; color: "#ffffff"; font { family: "Inter"; pixelSize: 22 * janela.e } }
        Timer { id: some; interval: 6000; onTriggered: recado.opacity = 0 }
    }
    TecladoPagina { id: teclado; e: janela.e; z: 40; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
    Connections {
        target: Canal
        function onTecla(k) { if (teclado.aberto) teclado.receber(k) }
        function onCampo(y) { if (!teclado.aberto) teclado.abrir(y < 0 ? y : y - quadro.y, barra.height, quadro.height - barra.height) }
    }
    // O controle chega como os botões laterais do mouse, que valem mesmo com um campo de texto selecionado.
    MouseArea {
        anchors.fill: parent; z: 100
        acceptedButtons: Qt.BackButton | Qt.ForwardButton
        onClicked: (m) => m.button === Qt.BackButton ? janela.voltar() : janela.paginaAnterior()
    }
    Connections { target: Canal; function onIrMudou() { if (janela.espera && !janela.chegou) pagina.url = Canal.ir } }
    Timer { interval: 15000; running: janela.espera && !janela.chegou; onTriggered: janela.abrirPagina() }
    Component.onCompleted: if (!janela.espera) janela.abrirPagina()
    }
    Rectangle { visible: !janela.inteira; anchors.fill: quadro; color: "transparent"; border { width: 2; color: "#33ffffff" } }
}
