#include "gog.h"
#include "rede.h"
#include "segredos.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>
#include <memory>

Gog::Gog(Rede *rede, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai)
    : Loja("gog", "GOG", "gogdl", rede, ambiente, dados, pai)
{
    Segredos::criarPasta(pasta());
    Segredos::proteger(pasta());
    carregarLista();
}

QProcessEnvironment Gog::ambienteFerramenta() const
{
    QProcessEnvironment e = m_ambiente;
    e.insert("GOGDL_CONFIG_PATH", pasta());
    e.insert("PYTHONUNBUFFERED", "1");
    return e;
}

bool Gog::conectada() const { return QFileInfo(arquivoConta()).size() > 2; }

QUrl Gog::enderecoLogin() const
{
    return QUrl("https://auth.gog.com/auth?client_id=46899977096215655&redirect_uri=https%3A%2F%2Fembed.gog.com%2Fon_login_success%3Forigin%3Dclient&response_type=code&layout=galaxy");
}

QString Gog::codigoDe(const QUrl &url) const
{
    if (url.scheme() != "https" || url.host() != "embed.gog.com" || url.path() != "/on_login_success") return {};
    static const QRegularExpression valido("^[A-Za-z0-9_-]{16,512}$");
    const QString c = QUrlQuery(url).queryItemValue("code");
    return valido.match(c).hasMatch() ? c : QString();
}

void Gog::entrar(const QString &codigo)
{
    ocupar(1);
    rodar({"auth", "--code", codigo}, [this](const Saida &s) {
        ocupar(-1);
        Segredos::proteger(pasta());
        const QJsonObject o = QJsonDocument::fromJson(s.texto).object();
        const QString token = o["access_token"].toString(), usuario = o["user_id"].toString();
        if (token.isEmpty() || !conectada()) {
            Segredos::apagar(arquivoConta());
            emit loginTerminou(false, s.codigo == 127 ? tr("Falta o programa gogdl (ou o Python 3).") : s.erros.contains("Failed to reach") ? tr("Não foi possível falar com a GOG. Confira a internet.") : tr("A GOG não aceitou o login. Tente de novo."));
            return;
        }
        m_rede->obter(QUrl("https://users.gog.com/users/" + usuario), this, [this](const Rede::Resposta &r) {
            m_usuario = r.json()["username"].toString();
            gravarLista();
            alterado();
        }, token);
        definirErro({});
        alterado();
        emit loginTerminou(true, {});
        atualizar();
    });
}

void Gog::apagarConta() { Segredos::apagar(arquivoConta()); }

void Gog::acesso(std::function<void(const QString &, const QString &)> pronto)
{
    rodar({"auth"}, [this, pronto](const Saida &s) {
        Segredos::proteger(pasta());
        const QJsonObject o = QJsonDocument::fromJson(s.texto).object();
        pronto(o["access_token"].toString(), o["user_id"].toString());
    }, 40000);
}

// ---- Lista de jogos ----
void Gog::atualizar()
{
    if (!conectada() || ocupada()) return;
    ocupar(1);
    acesso([this](const QString &token, const QString &usuario) {
        if (token.isEmpty()) {
            ocupar(-1);
            definirErro(acharFerramenta(m_ferramenta).isEmpty() ? tr("Falta o programa gogdl (ou o Python 3).")
                                                               : tr("Não foi possível entrar na GOG. Confira a internet ou saia da conta e entre de novo."));
            return;
        }
        pagina_(token, usuario, {}, {});
    });
}

void Gog::pagina_(const QString &token, const QString &usuario, const QString &proxima, QJsonArray juntos)
{
    QUrl u("https://galaxy-library.gog.com/users/" + usuario + "/releases");
    if (!proxima.isEmpty()) u.setQuery(QUrlQuery{{"page_token", QString::fromLatin1(QUrl::toPercentEncoding(proxima))}});
    m_rede->obter(u, this, [=, this](const Rede::Resposta &r) mutable {
        if (!r.ok()) {
            ocupar(-1);
            definirErro(tr("Não foi possível falar com a GOG. Confira a internet."));
            return;
        }
        const QJsonDocument d = r.json();
        for (const QJsonValue &v : d["items"].toArray())
            if (v["platform_id"].toString() == "gog") juntos.append(v);
        const QString mais = d["next_page_token"].toString();
        if (!mais.isEmpty() && mais != proxima) pagina_(token, usuario, mais, juntos);
        else completar(token, juntos);
    }, token);
}

JogoLoja Gog::lerJogo(const QJsonObject &o, const QString &id)
{
    JogoLoja j;
    const QJsonObject g = o["game"].toObject();
    if (o["type"].toString() != "game" || !g["visible_in_library"].toBool(true)) return j;
    auto texto = [](const QJsonValue &v) { return v["*"].toString(v["en-US"].toString()); };
    auto imagem = [](const QJsonValue &v) { return v["url_format"].toString().replace("{formatter}", "").replace("{ext}", "jpg"); };
    j.titulo = texto(o["title"]).simplified();
    if (j.titulo.isEmpty()) return j;
    j.id = id;
    j.capa = imagem(g["vertical_cover"]);
    j.heroi = imagem(g["background"]);
    if (j.heroi.isEmpty()) j.heroi = imagem(o["logo"]);
    bool windows = false;
    for (const QJsonValue &s : o["supported_operating_systems"].toArray()) {
        if (s["slug"].toString() == "linux") j.nativo = true;
        if (s["slug"].toString() == "windows") windows = true;
    }
    if (!windows && !j.nativo) j.impedimento = tr("Este jogo não tem versão para Windows nem para Linux.");
    j.nuvem = true;  // confirmado depois, por jogo, quando há saves para sincronizar
    return j;
}

void Gog::completar(const QString &token, const QJsonArray &itens)
{
    m_novos.clear();
    m_falhou = false;
    m_faltam = int(itens.size());
    QStringList ids;
    for (const QJsonValue &v : itens) ids << v["external_id"].toString();
    if (itens.isEmpty()) { terminarLista(ids); return; }
    for (const QJsonValue &v : itens) {
        const QString id = v["external_id"].toString();
        // O que já é conhecido não é perguntado de novo.
        if (m_jogos.contains(id) && !m_jogos[id].capa.isEmpty()) {
            m_novos.insert(id, m_jogos[id]);
            if (--m_faltam == 0) { terminarLista(ids); return; }
            continue;
        }
        QHash<QByteArray, QByteArray> cab;
        if (const QString c = v["certificate"].toString(); !c.isEmpty()) cab.insert("X-GOG-Library-Cert", c.toUtf8());
        m_rede->obter(QUrl("https://gamesdb.gog.com/platforms/gog/external_releases/" + id), this, [this, id, ids](const Rede::Resposta &r) {
            if (const JogoLoja j = lerJogo(r.json().object(), id); r.ok() && !j.id.isEmpty()) m_novos.insert(id, j);
            else if (!r.ok() && r.status != 404) m_falhou = true;
            if (--m_faltam == 0) terminarLista(ids);
        }, token, cab);
    }
}

void Gog::terminarLista(const QStringList &)
{
    for (const JogoLoja &j : std::as_const(m_jogos))
        if (j.instalado || (m_falhou && !m_novos.contains(j.id))) {
            JogoLoja &n = m_novos[j.id];
            if (n.id.isEmpty()) n = j;
        }
    m_jogos = m_novos;
    m_novos.clear();
    ocupar(-1);
    m_erro = m_falhou ? tr("Alguns jogos da GOG não puderam ser carregados. Atualize de novo mais tarde.") : QString();
    gravarLista();
    alterado();
    conferirVersoes();
}

void Gog::conferirVersoes()
{
    for (const JogoLoja &j : std::as_const(m_jogos)) {
        if (!j.instalado || j.plataforma != "windows") continue;
        umuId("gog", j.id);
        QUrl u("https://content-system.gog.com/products/" + j.id + "/os/windows/builds");
        u.setQuery(QUrlQuery{{"generation", "2"}, {"_version", "2"}});
        m_rede->obter(u, this, [this, id = j.id](const Rede::Resposta &r) {
            for (const QJsonValue &b : r.json()["items"].toArray())
                if (b["branch"].toString().isEmpty()) {
                    if (m_jogos.contains(id) && m_jogos[id].versao != b["build_id"].toString()) {
                        m_jogos[id].versao = b["build_id"].toString();
                        gravarLista();
                        alterado();
                    }
                    return;
                }
        });
    }
}

// ---- Instalar ----
void Gog::detalhar(const QString &id, const QString &plataforma)
{
    rodar({"info", id, "--platform", plataforma, "--lang", "pt-BR", "--with-dlcs"}, [this, id](const Saida &s) {
        const QJsonObject o = QJsonDocument::fromJson(s.texto).object();
        if (!s.ok() || o.isEmpty()) { emit detalhesProntos(id, {{"erro", tr("Não foi possível consultar a GOG. Confira a internet.")}}); return; }
        qint64 baixar = o["download_size"].toInteger(), disco = o["disk_size"].toInteger();
        QStringList idiomas;
        for (const QJsonValue &v : o["languages"].toArray()) idiomas << v.toString();
        const QString idioma = idiomas.contains("pt-BR") || idiomas.isEmpty() ? "pt-BR" : idiomas.contains("en-US") ? "en-US" : idiomas.first();
        auto somar = [&](const QJsonObject &t) {
            for (const QString &k : {QString("*"), idioma}) { baixar += t[k]["download_size"].toInteger(); disco += t[k]["disk_size"].toInteger(); }
        };
        somar(o["size"].toObject());
        for (const QJsonValue &d : o["dlcs"].toArray()) somar(d["size"].toObject());
        if (m_jogos.contains(id)) m_jogos[id].idioma = idioma;
        emit detalhesProntos(id, {{"baixar", baixar}, {"disco", disco}, {"versao", o["versionName"].toString()}, {"idioma", idioma}});
    });
}

Loja::Comando Gog::comandoDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma) const
{
    Comando c;
    const QString f = acharFerramenta(m_ferramenta);
    if (f.isEmpty()) { c.erro = tr("Falta o programa gogdl (ou o Python 3)."); return c; }
    const JogoLoja j = m_jogos.value(id);
    c.ambiente = ambienteFerramenta();
    c.partes = QStringList{f} + argumentosFixos();
    // "download" cria a pasta do jogo dentro da escolhida; "update" e "repair" recebem a pasta do próprio jogo.
    c.partes << (tipo == "instalar" ? "download" : tipo == "reparar" ? "repair" : "update") << id
             << "--platform" << plataforma << "--path" << (tipo == "instalar" ? base : j.pasta)
             << "--support" << suporte(id) << "--with-dlcs" << "--lang" << (j.idioma.isEmpty() ? QString("en-US") : j.idioma);
    return c;
}

// Onde o jogo foi parar: a pasta com a ficha dele (goggame-ID.info no Windows, gameinfo no Linux).
static QString acharPasta(const QString &base, const QString &id, const QString &plataforma)
{
    const QDir d(base);
    QStringList l{base};
    for (const QFileInfo &i : d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time)) l << i.filePath();
    for (const QString &p : std::as_const(l)) {
        if (plataforma != "linux" && QFile::exists(p + "/goggame-" + id + ".info")) return p;
        if (plataforma == "linux" && QFile::exists(p + "/start.sh")) {
            QFile f(p + "/gameinfo");
            if (QFile::exists(p + "/game/goggame-" + id + ".info") || (f.open(QIODevice::ReadOnly) && f.readAll().contains(id.toUtf8()))) return p;
        }
    }
    return {};
}

void Gog::concluirDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma, std::function<void(const QString &)> pronto)
{
    const QString onde = tipo == "instalar" ? acharPasta(base, id, plataforma) : m_jogos.value(id).pasta;
    if (onde.isEmpty() || !m_jogos.contains(id)) { pronto(tr("A GOG não concluiu a instalação.")); return; }
    rodar({"import", onde}, [this, id, onde, plataforma, pronto](const Saida &s) {
        const QJsonObject o = QJsonDocument::fromJson(s.texto).object();
        JogoLoja &j = m_jogos[id];
        j.instalado = true;
        j.pasta = onde;
        j.plataforma = plataforma;
        // O gogdl anota a versão que acabou de instalar. A ficha dentro do jogo nem sempre acompanha as atualizações.
        QFile nota(pasta() + "/heroic_gogdl/manifests/" + id);
        j.versaoInstalada = plataforma == "windows" && nota.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(nota.readAll()).object()["buildId"].toString() : QString();
        if (j.versaoInstalada.isEmpty()) j.versaoInstalada = o["buildId"].toString(o["versionName"].toString());
        if (j.versaoInstalada.isEmpty()) j.versaoInstalada = infoDoJogo(j)["buildId"].toString();
        j.versao = plataforma == "windows" ? j.versaoInstalada : QString();
        gravarLista();
        alterado();
        pronto({});
        conferirVersoes();
    }, 60000);
}

void Gog::mudarPasta(const QString &id, const QString &nova, std::function<void(const QString &)> pronto)
{
    if (!m_jogos.value(id).instalado) { pronto(tr("O jogo não está mais instalado.")); return; }
    m_jogos[id].pasta = nova;
    // Alguns jogos guardam a pasta no registro do Windows deles: a preparação é refeita na próxima abertura.
    QDir prefixo(m_dados + "/prefixos/gog-" + id);
    for (const QString &m : prefixo.entryList({".cronos-pronto-*"}, QDir::Files | QDir::Hidden)) prefixo.remove(m);
    gravarLista();
    alterado();
    pronto({});
}

void Gog::desinstalar(const QString &id, std::function<void(const QString &)> pronto)
{
    const JogoLoja j = m_jogos.value(id);
    const QString p = QFileInfo(j.pasta).canonicalFilePath();
    // Só apaga uma pasta que tenha a ficha deste jogo, e nunca uma pasta do sistema ou do usuário.
    const bool nossa = !p.isEmpty() && acharPasta(p, id, j.plataforma) == p && p.count('/') >= 2 && p != QDir::homePath() && !QDir::homePath().startsWith(p + '/');
    if (!p.isEmpty() && !nossa) { pronto(tr("A pasta %1 não parece ser deste jogo. Nada foi apagado.").arg(p)); return; }
    if (!p.isEmpty() && !QDir(p).removeRecursively()) { pronto(tr("Alguns arquivos não puderam ser apagados em %1.").arg(p)); return; }
    QDir(suporte(id)).removeRecursively();
    QFile::remove(pasta() + "/heroic_gogdl/manifests/" + id);
    JogoLoja &x = m_jogos[id];
    x.instalado = false;
    x.pasta.clear();
    x.versaoInstalada.clear();
    if (!conectada()) m_jogos.remove(id);
    gravarLista();
    alterado();
    pronto({});
}

// ---- Abrir ----
static QString entreAspas(const QStringList &l)
{
    QStringList s;
    for (QString x : l) s << '\'' + x.replace("'", "'\\''") + '\'';
    return s.join(' ');
}

Executor::Comando Gog::montarJogo(const QVariantMap &item, const Executor &ex)
{
    Executor::Comando c;
    const QVariantMap loja = item["loja"].toMap();
    const QString id = loja["id"].toString(), onde = loja["pasta"].toString(), plat = loja["plataforma"].toString();
    const QString f = acharFerramenta(m_ferramenta);
    // Os jogos da GOG não têm trava: abrem mesmo sem conta e sem internet.
    if (f.isEmpty()) { c.erro = tr("Falta o programa gogdl (ou o Python 3)."); return c; }
    QStringList antes, depois;
    Executor::separarOpcoes(item["argumentos"].toString(), c.ambiente, antes, depois);
    c.pasta = onde;
    c.partes = QStringList{f} + argumentosFixos() + QStringList{"launch", onde, id, "--platform", plat};
    if (plat == "windows") {
        const Executor::Comando p = ex.proton(item["id"].toString(), item["versaoProton"].toString(), "gog", umuGuardado(id));
        if (!p.erro.isEmpty()) { c.erro = p.erro; return c; }
        c.prefixo = p.prefixo;
        c.ambiente = p.ambiente + c.ambiente;
        antes += p.partes;
        c.partes << "--no-wine";
    }
    if (!antes.isEmpty()) c.partes << "--wrapper" << entreAspas(antes);
    c.partes += depois;
    return c;
}

// Alguns jogos precisam de chaves no registro do Windows ou de componentes (DirectX, Visual C++).
// O manifesto do jogo diz quais; é o mesmo que o GOG Galaxy faria.
void Gog::primeiraVez(const JogoLoja &j, const QString &idItem, const Executor &ex, Texto texto, std::function<void()> pronto)
{
    QFile f(pasta() + "/heroic_gogdl/manifests/" + j.id);
    const QJsonObject m = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    if (m.isEmpty()) { pronto(); return; }
    const bool v1 = m["version"].toInt() == 1;
    QStringList deps;
    if (v1) {
        for (const QJsonValue &d : m["product"]["depots"].toArray())
            if (const QString r = d["redist"].toString(); !r.isEmpty() && !deps.contains(r)) deps << r;
    } else {
        for (const QJsonValue &d : m["dependencies"].toArray()) deps << d.toString();
    }
    const bool roteiro = !v1 && m["scriptInterpreter"].toBool();
    QStringList baixar = deps;
    if (roteiro) baixar.prepend("ISI");

    auto instalar = [=, this, &ex] {
        auto windows = [](QString p) { return "Z:" + p.replace('/', '\\'); };
        const QString lingua = j.idioma.startsWith("pt") ? "Brazilian Portuguese" : "English";
        const QStringList comuns{"/VERYSILENT", "/DIR=" + windows(j.pasta), "/Language=" + lingua, "/LANG=" + lingua, "/galaxyclient", "/buildId=" + j.versaoInstalada,
                                 "/lang-code=" + (j.idioma.isEmpty() ? QString("en-US") : j.idioma), "/nodesktopshorctut", "/nodesktopshortcut"};
        auto passos = std::make_shared<QList<QStringList>>();
        for (const QJsonValue &p : m["products"].toArray()) {
            const QString prod = p["productId"].toString();
            if (roteiro) *passos << QStringList{redistribuiveis() + "/__redist/ISI/scriptinterpreter.exe"} + comuns + QStringList{"/ProductId=" + prod, "/supportDir=" + windows(suporte(j.id))};
            else if (const QString t = p["temp_executable"].toString(); !t.isEmpty()) *passos << QStringList{suporte(j.id) + '/' + prod + '/' + t} + comuns + QStringList{"/ProductId=" + prod};
        }
        if (v1)
            for (const QJsonValue &s : m["product"]["support_commands"].toArray())
                *passos << QStringList{suporte(j.id) + '/' + s["gameID"].toString() + '/' + s["executable"].toString()} + comuns + QStringList{"/ProductId=" + j.id};
        QFile fr(redistribuiveis() + "/.gogdl-redist-manifest");
        const QJsonArray itens = fr.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(fr.readAll())["depots"].toArray() : QJsonArray();
        for (const QString &d : deps)
            for (const QJsonValue &r : itens) {
                const QString exe = r["executable"]["path"].toString();
                if (r["dependencyId"].toString() != d || exe.isEmpty()) continue;
                QStringList c{redistribuiveis() + '/' + exe};
                c += QProcess::splitCommand(r["executable"]["arguments"].toString());
                if (d == "PHYSXLEGACY") c = QStringList{"msiexec", "/i"} + c + QStringList{"/qb"};
                *passos << c;
            }
        auto proximo = std::make_shared<std::function<void()>>();
        *proximo = [=, this, &ex] {
            if (passos->isEmpty()) {
                const auto fim = pronto;
                *proximo = nullptr;  // desfaz a referência circular; daqui em diante só "fim" é usado
                fim();
                return;
            }
            const QStringList c = passos->takeFirst();
            const QString exe = c.first() == "msiexec" ? c.value(2) : c.first();
            if (!QFile::exists(exe)) { (*proximo)(); return; }
            texto(tr("Instalando componentes do jogo..."));
            const auto seguir = *proximo;
            rodarNoWindows(idItem, ex, {}, c, [seguir](const Saida &) { seguir(); }, j.pasta);
        };
        (*proximo)();
    };
    if (baixar.isEmpty()) { instalar(); return; }
    texto(tr("Baixando componentes do jogo..."));
    rodar({"redist", "--ids", baixar.join(','), "--path", redistribuiveis()}, [instalar](const Saida &) { instalar(); }, 20 * 60 * 1000);
}

// ---- Saves ----
QJsonObject Gog::infoDoJogo(const JogoLoja &j) const
{
    QFile f(j.pasta + "/goggame-" + j.id + ".info");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

QString Gog::pastaDeSaves(const QString &modelo, const QString &windows, const QString &jogo)
{
    const QString usuario = windows + "/drive_c/users/steamuser";
    static const QList<QPair<QString, QString>> nomes{
        {"<?SAVED_GAMES?>", "/Saved Games"}, {"<?APPLICATION_DATA_LOCAL?>", "/AppData/Local"}, {"<?APPLICATION_DATA_LOCAL_LOW?>", "/AppData/LocalLow"},
        {"<?APPLICATION_DATA_ROAMING?>", "/AppData/Roaming"}, {"<?DOCUMENTS?>", "/Documents"}, {"%LocalAppData%", "/AppData/Local"},
        {"%AppData%", "/AppData/Roaming"}, {"%UserProfile%", ""}};
    QString s = modelo;
    s.replace('\\', '/');
    s.replace("<?INSTALL?>", jogo, Qt::CaseInsensitive);
    for (const auto &[k, v] : nomes) s.replace(k, usuario + v, Qt::CaseInsensitive);
    // Variável desconhecida ou caminho que sai do Windows do jogo: melhor não sincronizar do que errar de pasta.
    if (s.contains("<?") || s.contains('%') || s.split('/').contains("..")) return {};
    s = QDir::cleanPath(s);
    return s.startsWith(windows + '/') || s.startsWith(jogo + '/') ? s : QString();
}

void Gog::locaisDeSaves(const JogoLoja &j, const QString &windows, std::function<void(bool, const QList<Local> &)> pronto)
{
    const QString cliente = infoDoJogo(j)["clientId"].toString();
    if (cliente.isEmpty()) { pronto(true, {}); return; }
    QUrl u("https://remote-config.gog.com/components/galaxy_client/clients/" + cliente);
    u.setQuery(QUrlQuery{{"component_version", "2.0.45"}});
    m_rede->obter(u, this, [=](const Rede::Resposta &r) {
        if (!r.ok()) { pronto(r.status == 404, {}); return; }
        const QJsonObject c = r.json()["content"]["Windows"]["cloudStorage"].toObject();
        QList<Local> l;
        if (c["enabled"].toBool()) {
            for (const QJsonValue &v : c["locations"].toArray()) l << Local{v["name"].toString(), pastaDeSaves(v["location"].toString(), windows, j.pasta)};
            if (l.isEmpty()) l << Local{"__default", windows + "/drive_c/users/steamuser/AppData/Local/GOG.com/Galaxy/Applications/" + cliente + "/Storage/Shared/Files"};
        }
        for (const Local &x : std::as_const(l))
            if (x.pasta.isEmpty()) { pronto(false, {}); return; }
        pronto(true, l);
    });
}

void Gog::sincronizar(const JogoLoja &j, const QString &idItem, const Executor &ex, const QString &sentido, RetornoSaves pronto)
{
    if (j.plataforma != "windows") { pronto(Saves::Igual); return; }
    locaisDeSaves(j, ex.pastaWindows(idItem), [=, this](bool ok, const QList<Local> &l) {
        if (!ok) { pronto(Saves::Falhou); return; }
        if (l.isEmpty()) { pronto(Saves::Igual); return; }  // jogo sem saves na nuvem
        const bool baixar = sentido == "antes" || sentido == "nuvem";
        QStringList pastas;
        for (const Local &x : l) pastas << x.pasta;
        if (baixar && !guardarCopia(idItem, pastas)) { pronto(Saves::Falhou); return; }
        const QString acao = sentido == "nuvem" ? "--force-download" : sentido == "local" ? "--force-upload" : baixar ? "--skip-upload" : "--skip-download";
        sincronizarLocais(j.id, idItem, l, acao, false, pronto);
    });
}

void Gog::sincronizarLocais(const QString &idJogo, const QString &idItem, const QList<Local> &locais, const QString &acao, bool mudou_, RetornoSaves pronto)
{
    if (locais.isEmpty()) { pronto(mudou_ ? Saves::Feito : Saves::Igual); return; }
    const Local x = locais.first();
    // Hora da última sincronização deste local: o gogdl compara com ela para saber o que mudou de cada lado.
    const QString anotacao = m_dados + "/lojas/saves-" + idItem + '-' + QString::number(qHash(x.nome, 7), 16);
    const QString quando = QString::fromLatin1(Segredos::ler(anotacao));
    rodar({"save-sync", x.pasta, idJogo, "--os", "windows", "--ts", quando.isEmpty() ? QString("0") : quando, "--name", x.nome, acao}, [=, this](const Saida &s) {
        const QString hora = QString::fromLatin1(s.texto).trimmed().section('\n', -1);
        if (s.erros.contains("conflict")) { pronto(Saves::Conflito); return; }
        if (!s.ok() || hora.toDouble() < 0 || hora.isEmpty()) { pronto(Saves::Falhou); return; }
        const bool recusou = s.erros.contains("Refused to");
        // Depois de jogar, a nuvem tinha algo mais novo: outro computador salvou nesse meio-tempo.
        if (recusou && acao == "--skip-download") { pronto(Saves::Conflito); return; }
        if (!recusou) Segredos::gravar(anotacao, hora.toLatin1());
        const bool fez = s.erros.contains("ploading") || s.erros.contains("ownloading files") || s.erros.contains("locally, downloading");
        sincronizarLocais(idJogo, idItem, locais.mid(1), acao, mudou_ || (fez && !recusou), pronto);
    }, 10 * 60 * 1000);
}
