#include "epic.h"
#include "segredos.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

Epic::Epic(Rede *rede, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai)
    : Loja("epic", "Epic Games", "legendary", rede, ambiente, dados, pai)
{
    Segredos::criarPasta(pasta());
    Segredos::proteger(pasta());
    // Sem isto o legendary cria uma pasta "Games" na pasta pessoal só para os temporários dele.
    if (!QFile::exists(pasta() + "/config.ini"))
        Segredos::gravar(pasta() + "/config.ini", "[Legendary]\ninstall_dir = " + QString(dados + "/lojas/epic").replace("%", "%%").toUtf8() + "\ndisable_update_check = true\n");
    carregarLista();
    lerInstalados();
}

QProcessEnvironment Epic::ambienteFerramenta() const
{
    QProcessEnvironment e = m_ambiente;
    e.insert("LEGENDARY_CONFIG_PATH", pasta());
    e.insert("PYTHONUNBUFFERED", "1");
    return e;
}

bool Epic::conectada() const { return QFileInfo(pasta() + "/user.json").size() > 2; }

// O mesmo endereço do Legendary. O do Heroic (id/login?responseType=code) falha depois do login, com
// "client_id necessário", porque a Epic só o aceita vindo do navegador do launcher dela.
QUrl Epic::enderecoLogin() const
{
    return QUrl("https://www.epicgames.com/id/login?redirectUrl=https%3A%2F%2Fwww.epicgames.com%2Fid%2Fapi%2Fredirect"
                "%3FclientId%3D34a02cf8f4414e29b15921876da36f9a%26responseType%3Dcode");
}

QString Epic::codigoDe(const QUrl &url) const
{
    // A janela de login (entrar.qml) monta este endereço com o código que a Epic entrega: https://localhost/launcher/authorized?code=...
    if (url.host() != "localhost" || url.scheme() != "https") return {};
    static const QRegularExpression valido("^[A-Za-z0-9]{16,128}$");
    const QString c = QUrlQuery(url).queryItemValue("code");
    return valido.match(c).hasMatch() ? c : QString();
}

void Epic::entrar(const QString &codigo)
{
    ocupar(1);
    rodar({"auth", "--code", codigo, "--disable-webview"}, [this](const Saida &s) {
        ocupar(-1);
        Segredos::proteger(pasta());
        if (!conectada()) {
            emit loginTerminou(false, s.codigo == 127 ? tr("Falta o programa legendary (ou o Python 3).") : tr("A Epic não aceitou o login. Tente de novo."));
            return;
        }
        m_usuario = QJsonDocument::fromJson(Segredos::ler(pasta() + "/user.json"))["displayName"].toString();
        definirErro({});
        gravarLista();
        alterado();
        emit loginTerminou(true, {});
        atualizar();
    });
}

void Epic::bilhete(const QString &destino, std::function<void(const QString &)> pronto)
{
    // O mesmo código de uso único que o launcher da Epic usa para abrir o site já conectado. Vale por poucos minutos.
    rodar({"get-token", "--json"}, [pronto, destino](const Saida &s) {
        static const QRegularExpression valido("^[A-Za-z0-9]{16,128}$");
        const QString c = QJsonDocument::fromJson(s.texto)["code"].toString();
        pronto(s.ok() && valido.match(c).hasMatch() ? "https://www.epicgames.com/id/exchange?exchangeCode=" + c + "&redirectUrl=" + QString::fromLatin1(QUrl::toPercentEncoding(destino)) : QString());
    }, 20000);
}

void Epic::apagarConta()
{
    // Avisa a Epic, que cancela o código de acesso, e apaga o que está no disco mesmo que ela não responda.
    const QString f = acharFerramenta(m_ferramenta);
    if (conectada() && !f.isEmpty()) {
        QProcess p;
        p.setProcessEnvironment(ambienteFerramenta());
        p.start(f, {"auth", "--delete"});
        if (!p.waitForFinished(8000)) p.kill();
        p.waitForFinished(1000);
    }
    for (const char *a : {"user.json", "assets.json", "entitlements.json"}) Segredos::apagar(pasta() + '/' + a);
    // Dados de cada jogo da conta; os instalados precisam deles para abrir.
    const QDir meta(pasta() + "/metadata");
    for (const QString &a : meta.entryList({"*.json"}, QDir::Files))
        if (!m_jogos.value(a.chopped(5)).instalado) QFile::remove(meta.filePath(a));
}

static QString imagem(const QJsonArray &l, const QStringList &tipos)
{
    for (const QString &t : tipos)
        for (const QJsonValue &v : l)
            if (v["type"].toString() == t && v["url"].toString().startsWith("https://")) return v["url"].toString().replace(' ', "%20");
    return {};
}

QList<JogoLoja> Epic::lerLista(const QByteArray &json)
{
    QList<JogoLoja> l;
    for (const QJsonValue &v : QJsonDocument::fromJson(json).array()) {
        JogoLoja j;
        const QJsonObject meta = v["metadata"].toObject(), extra = meta["customAttributes"].toObject();
        j.id = v["app_name"].toString();
        j.titulo = v["app_title"].toString().simplified();
        if (j.id.isEmpty() || j.titulo.isEmpty()) continue;
        const QJsonArray im = meta["keyImages"].toArray();
        const QString pe = imagem(im, {"DieselGameBoxTall", "OfferImageTall"}), deitada = imagem(im, {"DieselGameBox", "OfferImageWide", "DieselStoreFrontWide"});
        // O servidor da Epic reduz a imagem sozinho.
        j.capa = pe.isEmpty() ? QString() : pe + "?w=600&resize=1&h=800";
        j.heroi = deitada.isEmpty() ? QString() : deitada + "?w=1920&resize=1";
        j.nuvem = !extra["CloudSaveFolder"]["value"].toString().isEmpty();
        const QJsonValue ativo = v["asset_infos"]["Windows"];
        if (ativo.isObject()) j.versao = ativo["build_version"].toString();
        else {
            static const QRegularExpression r("build_version='([^']*)'");  // o legendary escreve este campo como texto
            j.versao = r.match(ativo.toString()).captured(1);
        }
        const QString outro = extra["ThirdPartyManagedApp"]["value"].toString(extra["ThirdPartyManagedProvider"]["value"].toString());
        const QString parceiro = extra["partnerLinkType"]["value"].toString();
        if (!outro.isEmpty()) j.impedimento = tr("Este jogo só pode ser instalado pelo %1, que não tem versão para Linux.").arg(outro == "Origin" ? "EA App" : outro);
        else if (parceiro == "ubisoft") j.impedimento = tr("Este jogo só pode ser instalado pelo Ubisoft Connect, que não tem versão para Linux.");
        else if (j.versao.isEmpty()) j.impedimento = tr("A Epic não oferece este jogo para Windows.");
        l << j;
    }
    return l;
}

void Epic::atualizar()
{
    if (!conectada() || ocupada()) return;
    ocupar(1);
    // Com "--third-party" vêm também os jogos presos a outro launcher, para explicar por que não instalam.
    // Essa parte depende de mais um servidor; se ele falhar, vale a lista normal.
    rodar({"list", "--json", "--third-party"}, [this](const Saida &s) {
        if (s.ok()) receberLista(s);
        else rodar({"list", "--json"}, [this](const Saida &s2) { receberLista(s2); }, 300000);
    }, 300000);
}

void Epic::receberLista(const Saida &s)
{
    ocupar(-1);
    Segredos::proteger(pasta());
    const QList<JogoLoja> l = s.ok() ? lerLista(s.texto) : QList<JogoLoja>();
    if (!s.ok() || (l.isEmpty() && s.texto.trimmed() != "[]")) {
        // Uma falha nunca apaga a lista que já estava na tela.
        // Sem internet o legendary também diz "Login failed": só é a conta se ele chegou a falar com a Epic.
        const bool rede = s.erros.contains("ConnectionError") || s.erros.contains("HTTP request for login failed") || s.erros.contains("Max retries");
        const bool login = !conectada() || (!rede && s.erros.contains("Login failed"));
        definirErro(s.codigo == 127 ? tr("Falta o programa legendary (ou o Python 3).")
                    : login ? tr("O acesso à Epic expirou. Saia da conta e entre de novo.")
                    : rede ? tr("Não foi possível falar com a Epic. Confira a internet.") : tr("A Epic respondeu algo inesperado. Tente de novo mais tarde."));
        return;
    }
    QMap<QString, JogoLoja> novos;
    for (const JogoLoja &j : l) novos.insert(j.id, j);
    // Instalado que saiu da conta (reembolso, família) continua aparecendo.
    for (const JogoLoja &j : std::as_const(m_jogos))
        if (j.instalado && !novos.contains(j.id)) novos.insert(j.id, j);
    m_jogos = novos;
    m_erro.clear();
    lerInstalados();
    gravarLista();
    alterado();
}

// O legendary guarda o que instalou em installed.json. Lê direto de lá, para nunca discordar dele.
void Epic::lerInstalados()
{
    QFile f(pasta() + "/installed.json");
    const QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    for (JogoLoja &j : m_jogos) j.instalado = false;
    for (auto it = o.begin(); it != o.end(); ++it) {
        const QJsonObject v = it->toObject();
        if (v["is_dlc"].toBool()) continue;
        JogoLoja &j = m_jogos[it.key()];
        j.id = it.key();
        if (j.titulo.isEmpty()) j.titulo = v["title"].toString();
        j.instalado = true;
        j.pasta = v["install_path"].toString();
        j.versaoInstalada = v["version"].toString();
        j.tamanho = v["install_size"].toInteger();
        umuId("egs", j.id);
    }
}

void Epic::detalhar(const QString &id, const QString &)
{
    rodar({"info", id, "--json"}, [this, id](const Saida &s) {
        const QJsonObject o = QJsonDocument::fromJson(s.texto).object(), m = o["manifest"].toObject();
        if (!s.ok() || m.isEmpty()) { emit detalhesProntos(id, {{"erro", tr("Não foi possível consultar a Epic. Confira a internet.")}}); return; }
        emit detalhesProntos(id, {{"baixar", m["download_size"].toInteger()}, {"disco", m["disk_size"].toInteger()}, {"versao", o["game"]["version"].toString()}});
    });
}

Loja::Comando Epic::comandoDownload(const QString &tipo, const QString &id, const QString &base, const QString &) const
{
    Comando c;
    const QString f = acharFerramenta(m_ferramenta);
    if (f.isEmpty()) { c.erro = tr("Falta o programa legendary (ou o Python 3)."); return c; }
    c.ambiente = ambienteFerramenta();
    c.partes = {f, "-y"};
    if (tipo == "instalar") c.partes << "install" << id << "--base-path" << base << "--with-dlcs";
    else if (tipo == "reparar") c.partes << "repair" << id;
    else c.partes << "update" << id;
    // A memória da BC-250 é dividida com a placa de vídeo: não deixa o download usar 2 GB dela.
    c.partes << "--skip-sdl" << "--max-shared-memory" << "768";
    return c;
}

void Epic::concluirDownload(const QString &tipo, const QString &id, const QString &, const QString &, std::function<void(const QString &)> pronto)
{
    Q_UNUSED(tipo)
    lerInstalados();
    gravarLista();
    alterado();
    pronto(m_jogos.value(id).instalado ? QString() : tr("A Epic não concluiu a instalação."));
}

void Epic::mudarPasta(const QString &id, const QString &nova, std::function<void(const QString &)> pronto)
{
    rodar({"-y", "move", id, QFileInfo(nova).path(), "--skip-move"}, [this, id, nova, pronto](const Saida &) {
        lerInstalados();
        gravarLista();
        alterado();
        pronto(m_jogos.value(id).pasta == nova ? QString() : tr("O registro da Epic não aceitou a pasta nova. O jogo voltou para onde estava."));
    });
}

void Epic::desinstalar(const QString &id, std::function<void(const QString &)> pronto)
{
    rodar({"-y", "uninstall", id, "--skip-uninstaller"}, [this, id, pronto](const Saida &s) {
        lerInstalados();
        if (!conectada() && !m_jogos.value(id).instalado) m_jogos.remove(id);
        gravarLista();
        alterado();
        pronto(s.ok() && !m_jogos.value(id).instalado ? QString() : tr("Não foi possível desinstalar."));
    }, 20 * 60 * 1000);
}

static QString entreAspas(const QStringList &l)
{
    QStringList s;
    for (QString x : l) s << '\'' + x.replace("'", "'\\''") + '\'';
    return s.join(' ');
}

Executor::Comando Epic::montarJogo(const QVariantMap &item, const Executor &ex)
{
    Executor::Comando c;
    const QVariantMap loja = item["loja"].toMap();
    const QString app = loja["id"].toString();
    const QString f = acharFerramenta(m_ferramenta);
    if (f.isEmpty()) { c.erro = tr("Falta o programa legendary (ou o Python 3)."); return c; }
    if (!conectada()) { c.erro = tr("Entre na sua conta da Epic, na aba Loja, para abrir %1.").arg(item["nome"].toString()); return c; }
    QStringList antes, depois;
    Executor::separarOpcoes(item["argumentos"].toString(), c.ambiente, antes, depois);
    const Executor::Comando p = ex.proton(item["id"].toString(), item["versaoProton"].toString(), "egs", umuGuardado(app));
    if (!p.erro.isEmpty()) { c.erro = p.erro; return c; }
    c.prefixo = p.prefixo;
    c.pasta = QDir::homePath();
    c.ambiente = p.ambiente + QList<QPair<QString, QString>>{{"LEGENDARY_CONFIG_PATH", pasta()}} + c.ambiente;
    // O próprio legendary entrega o código de acesso ao jogo: ele não passa pelo launcher nem pelo registro.
    c.partes = QStringList{f, "launch", app, "--no-wine", "--skip-version-check", "--language", "pt-BR", "--wrapper", entreAspas(antes + p.partes)} + depois;
    return c;
}

// Como decidir sem perder progresso: guarda a data do último save que passou por este computador.
// Se o daqui é mais novo mas a nuvem mudou desde então, alguém jogou em outro lugar, e quem escolhe é o usuário.
void Epic::sincronizar(const JogoLoja &j, const QString &idItem, const Executor &ex, const QString &sentido, RetornoSaves pronto)
{
    // O legendary acha a pasta dos saves olhando o registro do Windows do jogo.
    const QHash<QString, QString> onde{{"WINEPREFIX", ex.pastaWindows(idItem)}};
    const QString anotacao = m_dados + "/lojas/saves-" + idItem;
    // 1º só compara, sem mexer em nada.
    rodar({"-y", "sync-saves", j.id, "--skip-upload", "--skip-download", "--accept-path"}, [=, this](const Saida &s) {
        QFile f(pasta() + "/installed.json");
        const QString pastaSaves = s.ok() && f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll())[j.id]["save_path"].toString() : QString();
        if (pastaSaves.isEmpty()) { pronto(Saves::Falhou); return; }
        const QString t = QString::fromUtf8(s.erros);
        static const QRegularExpression rn("Cloud save date: (\\d[^\\n]*)"), rl("Local save date: (\\d[^\\n]*)");
        const QString dataNuvem = rn.match(t).captured(1).trimmed(), dataLocal = rl.match(t).captured(1).trimmed();
        const bool nuvemNova = t.contains("Cloud save for"), localNovo = t.contains("Local save for");
        const QString anotada = QString::fromUtf8(Segredos::ler(anotacao));
        const bool nuvemMudou = !dataNuvem.isEmpty() && dataNuvem != anotada;

        bool baixar = sentido == "nuvem", enviar = sentido == "local";
        if (sentido == "antes") {
            // A nuvem é mais nova, mas o daqui também mudou sem ter sido enviado.
            if (nuvemNova && !dataLocal.isEmpty() && dataLocal != anotada && !anotada.isEmpty()) { pronto(Saves::Conflito); return; }
            if (localNovo && nuvemMudou) { pronto(Saves::Conflito); return; }
            baixar = nuvemNova;
        } else if (sentido == "depois") {
            if (nuvemMudou) { pronto(Saves::Conflito); return; }
            enviar = localNovo;
        }
        if (!baixar && !enviar) { pronto(Saves::Igual); return; }
        if (baixar && !guardarCopia(idItem, {pastaSaves})) { pronto(Saves::Falhou); return; }
        rodar({"-y", "sync-saves", j.id, baixar ? "--force-download" : "--force-upload", "--accept-path"}, [=](const Saida &r) {
            if (r.ok()) Segredos::gravar(anotacao, (baixar ? dataNuvem : dataLocal).toUtf8());
            pronto(r.ok() ? Saves::Feito : Saves::Falhou);
        }, 10 * 60 * 1000, onde);
    }, 180000, onde);
}
