// Janela de login das lojas (Epic, GOG e Steam). Roda separada do launcher, com o Qt do sistema:
//   abrir-login entrar.qml -- "Epic Games" https://... epic (pasta | -)
// A senha não é salva. Com uma pasta (Epic e GOG), a sessão do site fica nela, para as páginas da loja abrirem já
// conectadas; "Sair da conta" apaga a pasta. Com "-" (Steam), nada é gravado.
import QtQuick
import QtQuick.Window
import QtWebEngine

Window {
    id: janela
    readonly property var dados: Qt.application.arguments.slice(-4)
    readonly property string nome: dados[0]
    readonly property string loja: dados[2]
    readonly property string pasta: dados[3] === "-" ? "" : dados[3]
    readonly property real e: Math.max(0.6, Math.min(quadro.width / 1920, quadro.height / 1080))
    readonly property string site: endereco(outra.aberta ? outra.url : pagina.url)
    readonly property bool oficial: loja === "steam" ? /(^|\.)(steampowered|steamcommunity)\.com$/.test(site) : loja === "epic" ? /(^|\.)epicgames\.com$/.test(site) : /(^|\.)gog\.com$/.test(site)
    // Uma janela no meio da tela, e não a tela toda. No Gamescope ela ocupa tudo, com as bordas transparentes.
    readonly property real parte: 0.84
    readonly property bool inteira: false
    flags: Qt.Window | Qt.FramelessWindowHint
    visible: false
    width: Canal.gamescope ? Screen.width : Math.round(Screen.width * parte)
    height: Canal.gamescope ? Screen.height : Math.round(Screen.height * parte)
    x: Screen.virtualX + Math.round((Screen.width - width) / 2)
    y: Screen.virtualY + Math.round((Screen.height - height) / 2)
    color: Canal.gamescope ? "#99040810" : "#070d15"
    title: "Entrar — " + nome

    function fecharOutra() { outra.aberta = false; outra.stop(); pagina.forceActiveFocus() }
    function voltar() { if (teclado.aberto) teclado.fechar(); else if (outra.aberta) fecharOutra(); else Qt.quit() }
    function endereco(u) { const m = ("" + u).match(/^https:\/\/([^\/:?#]+)/); return m ? m[1] : "" }
    // O launcher confere se é mesmo o endereço final da loja antes de usar.
    property bool concluido: false
    Connections { target: Canal; function onEsc() { janela.voltar() } }   // B do controle
    function avisar(u) { if (concluido) return; concluido = true; Canal.enviar("" + u) }
    // Depois do login, a Epic mostra o código em uma página de texto (JSON) em vez de mudar de endereço.
    function paginaDoCodigo(u) { return loja === "epic" && /^https:\/\/www\.epicgames\.com\/id\/api\/redirect\?/.test("" + u) }
    function lerCodigo(vista) {
        vista.runJavaScript("document.body ? document.body.innerText : ''", (t) => {
            let d = {}
            try { d = JSON.parse(t) } catch (e) { }
            if (d.authorizationCode) avisar("https://localhost/launcher/authorized?code=" + encodeURIComponent(d.authorizationCode))
            // A Epic pede algo antes, como aceitar os termos novos: abre a página dela que resolve isso.
            else if (/^https:\/\/([a-z0-9-]+\.)*epicgames\.com\//.test("" + d.continuationUrl)) vista.url = d.continuationUrl
            else { falha.texto = "A Epic não entregou o acesso." + (d.errorMessage ? "\n" + d.errorMessage : "") + "\nCancele e tente de novo."; falha.houve = true }
        })
    }
    // Steam: não há código de acesso. Com a pessoa conectada, a própria loja informa os números dos jogos dela em uma
    // página de texto (JSON). Só esses números saem daqui; a sessão da Steam se apaga quando a janela fecha.
    readonly property string lista: "https://store.steampowered.com/dynamicstore/userdata/"
    function paginaDaLista(u) { return loja === "steam" && ("" + u).indexOf(lista) === 0 }
    property int voltas: 0       // idas à lista sem certeza de que a pessoa entrou
    function conferirSteam(vista, u) {
        if (paginaDaLista(u)) { lerLista(vista); return }
        if (loja !== "steam" || endereco(u) !== "store.steampowered.com" || /^https:\/\/[^\/]+\/(login|join)/.test("" + u)) return
        vista.runJavaScript("(function () { if (typeof g_AccountID !== 'undefined' && g_AccountID) return 'sim'; var c = document.getElementById('application_config'); if (typeof g_AccountID === 'undefined' && !c) return '?'; return c && /\"logged_in\":true/.test(c.getAttribute('data-userinfo') || '') ? 'sim' : '' })()",
                            (r) => { if (r === "?" && ++voltas > 2) return; if (r === "sim") voltas = 0; if (r && !concluido) vista.url = lista + "?id=" + Math.floor(Math.random() * 1e9) })
    }
    function lerLista(vista) {
        vista.runJavaScript("document.body ? document.body.innerText : ''", (t) => {
            let d = {}
            try { d = JSON.parse(t) } catch (e) { }
            const l = (Array.isArray(d.rgOwnedApps) ? d.rgOwnedApps : []).filter(n => Number.isInteger(n) && n > 0)
            if (l.length) avisar("https://localhost/steam?jogos=" + l.join(","))
            else if (voltas) vista.url = dados[1]     // ainda não entrou: volta para a página de login
            else { falha.texto = "A Steam não informou os jogos desta conta.\nCancele e tente de novo."; falha.houve = true }
        })
    }
    function chegou(u) { const s = endereco(u); if (loja === "steam") return false; return loja === "epic" ? s === "localhost" : s === "embed.gog.com" && ("" + u).indexOf("/on_login_success") > 0 }

    Rectangle {
        id: quadro
        width: Canal.gamescope && !janela.inteira ? Math.round(janela.width * janela.parte) : janela.width
        height: Canal.gamescope && !janela.inteira ? Math.round(janela.height * janela.parte) : janela.height
        anchors.centerIn: parent
        color: "#070d15"; clip: true
    Rectangle {
        id: barra
        z: 30
        width: parent.width; height: Math.round(92 * janela.e)
        color: "#111b25"
        Text {
            anchors { left: parent.left; leftMargin: 40 * janela.e; verticalCenter: parent.verticalCenter }
            text: "Entrar na " + janela.nome
            color: "#ffffff"; font { family: "Inter"; pixelSize: 32 * janela.e; weight: Font.Bold }
        }
        Rectangle {
            anchors.centerIn: parent
            width: linha.implicitWidth + 48 * janela.e; height: 54 * janela.e; radius: height / 2
            color: "#1a2733"
            border { width: 2; color: janela.oficial ? "#4bd488" : "#f4c04f" }
            Row {
                id: linha
                anchors.centerIn: parent
                spacing: 12 * janela.e
                Rectangle { width: 14 * janela.e; height: width; radius: width / 2; color: janela.oficial ? "#4bd488" : "#f4c04f"; anchors.verticalCenter: parent.verticalCenter }
                Text { text: janela.site || "..."; color: "#ffffff"; font { family: "Inter"; pixelSize: 24 * janela.e; weight: Font.Medium } }
                Text {
                    visible: janela.site !== ""
                    text: janela.oficial ? "página oficial" : "outro site: só continue se foi você que escolheu entrar por ele"
                    color: "#a3b1be"; font { family: "Inter"; pixelSize: 20 * janela.e }
                }
            }
        }
        Rectangle {
            anchors { right: parent.right; rightMargin: 40 * janela.e; verticalCenter: parent.verticalCenter }
            width: 190 * janela.e; height: 56 * janela.e; radius: height / 2
            color: mouse.containsMouse ? "#26384a" : "#1a2733"
            border { width: 2; color: "#26ffffff" }
            Text { anchors.centerIn: parent; text: outra.aberta ? "Voltar" : "Cancelar"; color: "#ffffff"; font { family: "Inter"; pixelSize: 23 * janela.e; weight: Font.DemiBold } }
            MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: outra.aberta ? janela.fecharOutra() : Qt.quit() }
        }
    }
    WebEngineView {
        id: pagina
        // O tamanho não depende do teclado: ver TecladoPagina.qml.
        width: parent.width; height: parent.height - barra.height; y: barra.height - teclado.subir
        zoomFactor: Math.max(1, janela.e * 1.25)
        backgroundColor: "#070d15"
        profile: WebEngineProfile {
            storageName: janela.pasta ? "loja" : ""
            offTheRecord: !janela.pasta
            persistentStoragePath: janela.pasta
            httpCacheType: WebEngineProfile.MemoryHttpCache
            persistentCookiesPolicy: janela.pasta ? WebEngineProfile.ForcePersistentCookies : WebEngineProfile.NoPersistentCookies
            httpAcceptLanguage: "pt-BR,pt;q=0.9,en;q=0.6"
            onDownloadRequested: (d) => d.cancel()
        }
        settings.pluginsEnabled: false
        settings.localStorageEnabled: true
        settings.javascriptCanAccessClipboard: false
        settings.allowRunningInsecureContent: false
        url: janela.dados[1]
        onNavigationRequested: (r) => {
            const u = "" + r.url
            if (janela.chegou(u)) { r.reject(); janela.avisar(u) }
            else if (r.isMainFrame && !/^(https:|about:blank|blob:https:|data:)/.test(u)) r.reject()   // nada de páginas sem criptografia
        }
        onUrlChanged: if (janela.chegou(url)) janela.avisar(url)
        onLoadingChanged: (i) => {
            if (i.status === WebEngineView.LoadSucceededStatus) { falha.houve = false; if (janela.paginaDoCodigo(i.url)) janela.lerCodigo(pagina); else janela.conferirSteam(pagina, i.url) }
            else if (i.status === WebEngineView.LoadFailedStatus && !janela.chegou(i.url)) { falha.texto = "A página não abriu. Confira a internet."; falha.houve = true }
        }
        // "Entrar com Google", "com Xbox" e afins abrem outra janela: aparece por cima, com o endereço dela.
        onNewWindowRequested: (r) => { outra.aberta = true; r.openIn(outra); outra.forceActiveFocus() }
        onCertificateError: (c) => c.rejectCertificate()
        onPermissionRequested: (p) => p.deny()
    }
    Text {
        id: falha
        property bool houve: false
        property string texto
        anchors.centerIn: pagina
        z: 60
        visible: houve
        horizontalAlignment: Text.AlignHCenter
        text: texto
        color: "#ffffff"; font { family: "Inter"; pixelSize: 30 * janela.e }
    }
    // Janela do Google, da Steam etc. Fica por cima da página, na mesma tela, para funcionar também no
    // Gamescope e com o teclado virtual. A barra do topo passa a mostrar o endereço dela.
    WebEngineView {
        id: outra
        property bool aberta: false
        anchors.fill: pagina
        visible: aberta
        zoomFactor: pagina.zoomFactor
        profile: pagina.profile
        // O fim do login também pode acontecer aqui.
        onNavigationRequested: (r) => {
            const u = "" + r.url
            if (janela.chegou(u)) { r.reject(); janela.avisar(u) }
            else if (r.isMainFrame && !/^(https:|about:blank|blob:https:|data:)/.test(u)) r.reject()
        }
        onUrlChanged: if (janela.chegou(url)) janela.avisar(url)
        onLoadingChanged: (i) => { if (i.status !== WebEngineView.LoadSucceededStatus) return; if (janela.paginaDoCodigo(i.url)) janela.lerCodigo(outra); else janela.conferirSteam(outra, i.url) }
        onNewWindowRequested: (r) => r.openIn(outra)
        onWindowCloseRequested: janela.fecharOutra()
        onCertificateError: (c) => c.rejectCertificate()
        onPermissionRequested: (p) => p.deny()
    }
    // Cobre a página do código, que não é para ser lida, e confirma que deu certo.
    Rectangle {
        anchors.fill: pagina
        z: 50
        readonly property url agora: outra.aberta ? outra.url : pagina.url
        visible: janela.concluido || janela.paginaDoCodigo(agora) || janela.paginaDaLista(agora)
        color: "#070d15"
        Text {
            anchors.centerIn: parent
            visible: !falha.houve
            text: janela.concluido ? "Conta confirmada. Voltando ao launcher..." : "Concluindo o login..."
            color: "#ffffff"; font { family: "Inter"; pixelSize: 32 * janela.e; weight: Font.DemiBold }
        }
    }
    TecladoPagina { id: teclado; e: janela.e; z: 40; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
    Connections {
        target: Canal
        function onTecla(k) { if (teclado.aberto) teclado.receber(k) }
        function onCampo(y) { if (!teclado.aberto) teclado.abrir(y < 0 ? y : y - quadro.y, barra.height, quadro.height - barra.height) }
    }
    // Com um campo de texto selecionado, a página fica com todas as teclas, inclusive Esc. Por isso o botão B
    // do controle chega aqui como o botão "voltar" do mouse, que vale em qualquer lugar da janela.
    MouseArea { anchors.fill: parent; z: 100; acceptedButtons: Qt.BackButton; onClicked: janela.voltar() }
    Shortcut { sequences: ["Escape"]; onActivated: janela.voltar() }
    }
    Rectangle { visible: !janela.inteira; anchors.fill: quadro; color: "transparent"; border { width: 2; color: "#33ffffff" } }
}
