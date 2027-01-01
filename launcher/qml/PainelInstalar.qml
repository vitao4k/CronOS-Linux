import QtQuick
import CronOS.Nucleo
import "Teclas.js" as T

// Instala o CronOS no disco do PC. Quem confere, apaga e copia é o serviço (dados/servico/sistema.py): aqui se escolhe e se acompanha.
FocusScope {
    id: raiz
    property bool aberto: false
    property int indice: 1
    property var dados: ({})                 // o que o serviço achou: discos, cópia dos dados, modo da BIOS
    property bool lendo: false
    property string etapa: "escolher"        // escolher | instalando | pronto
    property string falha
    property int disco: -1
    property int idioma: 0
    property int teclado: 0
    property int fuso: 0
    property string usuario
    property string senha
    property bool restaurar: true
    signal fechar()
    signal pedirMenu(string t, string d, var o, int n)
    signal pedirTexto(var o)
    signal avisar(string t, bool erro)
    readonly property var dicas: etapa === "escolher" ? [{ b: "a", t: qsTr("Selecionar") }, { b: "b", t: qsTr("Sair") }] : etapa === "pronto" ? [{ b: "a", t: qsTr("Reiniciar") }] : []

    readonly property var idiomas: [["pt_BR", "Português (Brasil)"], ["en_US", "English (US)"], ["es_ES", "Español"]]
    readonly property var teclados: [["br", "Português (ABNT2)"], ["us", "Inglês (US)"], ["us-intl", "Inglês (US internacional, com acentos)"], ["pt", "Português (Portugal)"], ["es", "Espanhol"], ["latam", "Espanhol (América Latina)"]]
    readonly property var fusos: [["America/Sao_Paulo", "Brasília"], ["America/Bahia", "Bahia"], ["America/Fortaleza", "Fortaleza"], ["America/Recife", "Recife"], ["America/Belem", "Belém"], ["America/Manaus", "Manaus"],
        ["America/Cuiaba", "Cuiabá"], ["America/Campo_Grande", "Campo Grande"], ["America/Porto_Velho", "Porto Velho"], ["America/Boa_Vista", "Boa Vista"], ["America/Rio_Branco", "Rio Branco"], ["America/Noronha", "Fernando de Noronha"],
        ["Europe/Lisbon", "Lisboa"], ["America/New_York", "Nova York"], ["America/Los_Angeles", "Los Angeles"], ["America/Mexico_City", "Cidade do México"], ["America/Argentina/Buenos_Aires", "Buenos Aires"], ["Europe/Madrid", "Madri"], ["UTC", "UTC"]]
    readonly property var discos: dados.discos || []
    readonly property var livres: discos.filter(d => !d.impede)
    readonly property var escolhido: livres[disco] || null
    readonly property var copia: dados.copia || ({})
    readonly property bool temCopia: !!copia.usuario
    function tam(b) { return Math.round(b / 1e9) + " GB" }

    readonly property var linhas: {
        const l = [{ tipo: "titulo", nome: qsTr("Onde instalar") }]
        if (lendo) return l.concat([{ tipo: "texto", nome: qsTr("Procurando os discos..."), glifo: "girando" }])
        if (dados.discos && dados.efi === false) return l.concat([{ tipo: "texto", nome: qsTr("O PC ligou no modo antigo (BIOS)"), glifo: "alerta", corGlifo: "" + Tema.aviso, desc: qsTr("O CronOS precisa do modo UEFI. Mude na BIOS e abra o CronOS de novo.") }])
        if (livres.length > 1) l.push({ tipo: "lista", nome: qsTr("Disco"), glifo: "disco", desc: escolhido ? descDisco(escolhido) : qsTr("Escolha com cuidado: tudo o que estiver nele será apagado."), valor: disco + 1,
            opcoes: [qsTr("Escolha")].concat(livres.map(d => d.modelo + "  •  " + tam(d.bytes))), escolher: (i) => { disco = i - 1 } })
        else if (escolhido) l.push({ tipo: "texto", nome: escolhido.modelo + "  •  " + tam(escolhido.bytes), glifo: "disco", corGlifo: "" + Tema.aviso, desc: descDisco(escolhido) })
        else l.push({ tipo: "texto", nome: qsTr("Nenhum disco pode receber o CronOS"), glifo: "alerta", corGlifo: "" + Tema.aviso, desc: qsTr("É preciso um disco interno de 40 GB ou mais.") })
        for (const d of discos.filter(d => d.impede)) l.push({ tipo: "texto", nome: d.modelo + "  •  " + tam(d.bytes), glifo: "cadeado", desc: d.impede, inativo: true })
        if (!escolhido && !livres.length) return l
        l.push({ tipo: "titulo", nome: qsTr("Você") },
            { tipo: "acao", nome: qsTr("Nome de usuário"), glifo: "conta", valor: usuario || qsTr("Escolher"), desc: temCopia || dados.usuario ? qsTr("O mesmo de antes evita que os jogos percam o endereço das pastas.") : qsTr("Letras minúsculas e números, sem espaço nem acento."), acao: () => pedirUsuario() },
            { tipo: "acao", nome: qsTr("Senha"), glifo: "cadeado", valor: senha ? "•".repeat(Math.min(12, senha.length)) : qsTr("Escolher"), desc: qsTr("Só é pedida para mudar o sistema. Ao ligar, o CronOS abre direto, sem senha."), acao: () => pedirSenha() })
        if (temCopia) l.push({ tipo: "liga", nome: qsTr("Trazer os meus dados do outro sistema"), glifo: "baixar", valor: restaurar, desc: qsTr("Cópia de %1, com %2. Os logins das lojas você faz de novo.").arg(new Date(copia.quando * 1000).toLocaleDateString(Qt.locale("pt_BR"), "dd/MM/yyyy")).arg(copia.total >= 1e9 ? tam(copia.total) : Math.round(copia.total / 1e6) + " MB"), mudar: () => { restaurar = !restaurar } })
        else l.push({ tipo: "texto", nome: copia.quebrada ? qsTr("A cópia dos seus dados está incompleta") : dados.usuario ? qsTr("Sem cópia dos dados do disco interno") : qsTr("Não achei uma cópia dos seus dados"), glifo: "alerta", corGlifo: "" + Tema.aviso, alerta: true, desc: (dados.usuario ? qsTr("O outro disco não muda, e os jogos dele continuam no mesmo endereço.") + " " : "") + qsTr("O que estiver no disco escolhido será perdido. Para guardar antes, volte ao outro sistema e rode: bash cronos.sh instalar") })
        l.push({ tipo: "titulo", nome: qsTr("Idioma e região") },
            { tipo: "lista", nome: qsTr("Idioma do desktop e dos programas"), glifo: "globo", desc: idioma ? qsTr("O launcher, por enquanto, é só em português.") : "", valor: idioma, opcoes: idiomas.map(x => x[1]), escolher: (i) => { idioma = i } },
            { tipo: "lista", nome: qsTr("Teclado"), glifo: "maiuscula", valor: teclado, opcoes: teclados.map(x => x[1]), escolher: (i) => { teclado = i } },
            { tipo: "lista", nome: qsTr("Fuso horário"), glifo: "relogio", valor: fuso, opcoes: fusos.map(x => x[1]), escolher: (i) => { fuso = i } },
            { tipo: "titulo", nome: "" },
            { tipo: "acao", nome: qsTr("Instalar"), glifo: "baixar", perigo: true, inativo: !!falta, desc: falta ? falta : qsTr("Antes de apagar, mostro tudo e peço a confirmação."), acao: () => confirmar() })
        return l
    }
    readonly property string falta: !escolhido ? qsTr("Falta escolher o disco.") : !usuario ? qsTr("Falta o nome de usuário.") : !senha ? qsTr("Falta a senha.") : ""
    function descDisco(d) { return (d.vazio ? qsTr("Está vazio.") : qsTr("Tudo o que está nele será apagado%1.").arg(d.nomes.length ? ": " + d.nomes.join(", ") : "")) }

    function preparar() {
        etapa = "escolher"; falha = ""; indice = 1; disco = -1; lendo = true; dados = ({})
        const e = Ajudante.pedir({ op: "discos" }, "", true)
        if (e) { lendo = false; avisar(e, true) }
    }
    Connections {
        target: Ajudante
        enabled: raiz.aberto
        function onDados(op, d) {
            if (op !== "discos") return
            raiz.dados = d
            if (raiz.livres.length === 1) raiz.disco = 0
            if (!raiz.usuario) raiz.usuario = raiz.copia.usuario || d.usuario || ""
        }
        function onTerminou(op, ok, texto) {
            if (op === "discos") { raiz.lendo = false; return }
            if (op !== "instalar") return
            raiz.senha = ""
            if (ok) { raiz.etapa = "pronto"; raiz.falha = texto === "CronOS instalado." ? "" : texto }
            else { raiz.falha = texto; raiz.preparar2() }
        }
    }
    function preparar2() { const f = falha; preparar(); falha = f }

    function pedirUsuario() {
        pedirTexto({ titulo: qsTr("Nome de usuário: letras minúsculas e números"), texto: usuario, aoConcluir: (t) => {
            const u = t.trim().toLowerCase().normalize("NFD").replace(/[^a-z0-9_-]/g, "").replace(/^[0-9-]+/, "").slice(0, 31)
            if (!u || ["root", "jogador", "greeter", "nobody", "wheel", "users", "audio", "video", "input", "games", "bin", "daemon", "mail", "sys", "log", "adm", "http", "ftp", "git", "dbus"].includes(u)) { avisar(qsTr("Esse nome não pode ser usado. Escolha outro."), true); return }
            usuario = u
            if (u !== t.trim()) avisar(qsTr("O nome ficou: %1").arg(u), false)
        } })
    }
    function pedirSenha() {
        pedirTexto({ titulo: qsTr("Crie uma senha, com 4 letras ou mais"), texto: "", senha: true, aoConcluir: (a) => {
            if (!a) return
            if (a.length < 4) { avisar(qsTr("A senha precisa ter 4 letras ou mais."), true); return }
            Qt.callLater(() => pedirTexto({ titulo: qsTr("Digite a mesma senha de novo"), texto: "", senha: true, aoConcluir: (b) => { if (a === b) senha = a; else avisar(qsTr("As duas senhas são diferentes. Tente de novo."), true) } }))
        } })
    }
    function confirmar() {
        const d = escolhido
        pedirMenu(qsTr("Apagar tudo do %1 e instalar?").arg(d.modelo), qsTr("Disco de %1%2. Isto não tem volta.").arg(tam(d.bytes)).arg(d.nomes.length ? qsTr(", com %1").arg(d.nomes.join(", ")) : "")
            + "\n" + (temCopia && restaurar ? qsTr("Os seus dados voltam da cópia no outro disco.") : qsTr("Nenhum dado dele será guardado."))
            + "\n" + qsTr("Leva de 5 a 20 minutos. Não desligue o PC nem tire o outro disco."), [
            { nome: qsTr("Cancelar"), glifo: "certo" },
            { nome: qsTr("Apagar e instalar"), glifo: "alerta", perigo: true, acao: () => comecar() }], 0)
    }
    function comecar() {
        falha = ""
        const e = Ajudante.pedir({ op: "instalar", disco: escolhido.disco, marca: escolhido.marca, idioma: idiomas[idioma][0], teclado: teclados[teclado][0], fuso: fusos[fuso][0],
                                   usuario: usuario, nome: usuario.charAt(0).toUpperCase() + usuario.slice(1), senha: senha, restaurar: temCopia && restaurar }, qsTr("Instalando o CronOS"), true)
        if (e) avisar(e, true); else etapa = "instalando"
    }

    function proxima(de, p) { let i = de + p; while (i >= 0 && i < linhas.length && linhas[i].tipo === "titulo") i += p; return i >= 0 && i < linhas.length ? i : de }
    function acionar(d) { if (!d || d.inativo) return; if (d.tipo === "acao" && d.acao) d.acao(); else if (d.tipo === "liga") { Efeitos.focou(); d.mudar() } else if (d.tipo === "lista") mexer(d, 1, true) }
    function mexer(d, p, volta) {
        if (!d || d.inativo) return
        if (d.tipo === "lista") { let n = d.valor + p; if (volta && n >= d.opcoes.length) n = 0; n = T.limitar(n, 0, d.opcoes.length - 1); if (n !== d.valor) { Efeitos.focou(); d.escolher(n) } }
        else if (d.tipo === "liga" && (p > 0) !== !!d.valor) { Efeitos.focou(); d.mudar() }
    }
    Keys.onPressed: (e) => {
        e.accepted = true
        if (etapa === "instalando") return
        if (etapa === "pronto") { if (T.confirma(e.key) && !e.isAutoRepeat) Energia.fazer("reiniciar"); return }
        if (e.key === Qt.Key_Up) indice = proxima(indice, -1)
        else if (e.key === Qt.Key_Down) indice = proxima(indice, 1)
        else if (e.key === Qt.Key_Left) mexer(linhas[indice], -1)
        else if (e.key === Qt.Key_Right) mexer(linhas[indice], 1)
        else if (T.confirma(e.key)) { if (!e.isAutoRepeat) acionar(linhas[indice]) }
        else if (T.volta(e.key)) fechar()
    }
    onIndiceChanged: { const it = repetidor.itemAt(indice); if (it) rolagem.contentY = Math.max(0, Math.min(Math.max(0, rolagem.contentHeight - rolagem.height), it.y - rolagem.height / 2 + it.height / 2)) }

    anchors.fill: parent
    visible: opacity > 0
    opacity: aberto ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Tema.rapido } }
    Rectangle { anchors { fill: parent; bottomMargin: Tema.alturaRodape } color: Tema.fundo }
    MouseArea { anchors.fill: parent }
    Text {
        x: Tema.margem; y: 44; text: qsTr("INSTALAR O CRONOS"); color: Tema.texto
        font { family: Tema.fonte; pixelSize: 46; weight: Font.Bold; letterSpacing: -0.5 }
    }

    Rectangle {
        id: caixaFalha
        visible: raiz.etapa === "escolher" && !!raiz.falha
        x: Tema.margem; y: 116; width: parent.width - 2 * Tema.margem; height: visible ? tf.height + 32 : 0
        radius: Tema.curva(18); color: Tema.superficie; border { width: 2; color: Tema.perigo }
        Text { id: tf; x: 24; y: 16; width: parent.width - 48; wrapMode: Text.WordWrap; text: raiz.falha; color: Tema.texto; font { family: Tema.fonte; pixelSize: 22 } }
    }
    Flickable {
        id: rolagem
        visible: raiz.etapa === "escolher"
        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: caixaFalha.visible ? caixaFalha.y + caixaFalha.height + 8 : 110; bottom: parent.bottom; bottomMargin: Tema.alturaRodape }
        contentHeight: coluna.height + 60
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Behavior on contentY { NumberAnimation { duration: Tema.rapido; easing.type: Easing.OutCubic } }
        Column {
            id: coluna
            x: Tema.margem; y: 10; width: parent.width - 2 * Tema.margem; spacing: 6
            Repeater {
                id: repetidor
                model: raiz.linhas.length
                LinhaAjuste {
                    required property int index
                    width: coluna.width
                    dado: raiz.linhas[index] || ({})
                    focado: index === raiz.indice && raiz.activeFocus
                    onAcionado: { raiz.forceActiveFocus(); raiz.indice = index; raiz.acionar(dado) }
                    onMexido: (p) => { raiz.forceActiveFocus(); raiz.indice = index; raiz.mexer(dado, p) }
                }
            }
        }
    }
    Column {
        visible: raiz.etapa !== "escolher"
        anchors.centerIn: parent
        width: 980; spacing: 30
        Glifo { anchors.horizontalCenter: parent.horizontalCenter; nome: raiz.etapa === "pronto" ? "certo" : "marca"; tamanho: 110; cor: raiz.etapa === "pronto" ? Tema.verde : Tema.destaque }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: Tema.texto
            text: raiz.etapa === "pronto" ? qsTr("O CronOS está instalado") : Ajudante.texto || qsTr("Começando...")
            font { family: Tema.fonte; pixelSize: 38; weight: Font.Bold }
        }
        Rectangle {
            visible: raiz.etapa === "instalando"
            width: parent.width; height: 16; radius: 8; color: Tema.trilho
            Rectangle { height: 16; radius: 8; color: Tema.destaque; width: Math.max(16, parent.width * Math.max(0, Ajudante.pct) / 100); Behavior on width { NumberAnimation { duration: 500 } } }
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; lineHeight: 1.2; color: Tema.textoMedio
            text: raiz.etapa === "pronto" ? (raiz.falha ? raiz.falha + "\n" : "") + qsTr("Reinicie para usar. O outro disco pode ficar conectado: ele continua com os seus jogos e com a ISO, que serve de recuperação.")
                                          : qsTr("%1%. Não desligue o PC nem tire o outro disco.").arg(Math.max(0, Ajudante.pct))
            font { family: Tema.fonte; pixelSize: 24 }
        }
        Botao { visible: raiz.etapa === "pronto"; anchors.horizontalCenter: parent.horizontalCenter; principal: true; glifo: "atualizar"; texto: qsTr("Reiniciar agora"); focado: raiz.etapa === "pronto" && raiz.activeFocus; onAcionado: Energia.fazer("reiniciar") }
    }
}
