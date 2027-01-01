#include "recomp.h"
#include "atualizador.h"
#include "rede.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTextDocument>

static QJsonObject lerJson(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) && f.size() < 64 << 20 ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

Recomp::Recomp(const QString &casa, QObject *pai) : QObject(pai), m_casa(casa)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(1500);
    connect(&m_espera, &QTimer::timeout, this, &Recomp::atualizar);
    connect(&m_procura, &QTimer::timeout, this, [this] { if (QDir(m_pasta).exists()) atualizar(); });
    connect(&m_vigia, &QFileSystemWatcher::directoryChanged, &m_espera, qOverload<>(&QTimer::start));
    connect(&m_chegada, &QFileSystemWatcher::directoryChanged, &m_espera, qOverload<>(&QTimer::start));
    atualizar();
}

Recomp::~Recomp() { if (m_resposta) { m_resposta->disconnect(this); m_resposta->abort(); } }

QString Recomp::achar(const QString &casa, QString *parado)
{
    if (const QString p = QStandardPaths::findExecutable("recomplauncher"); !p.isEmpty()) return p;
    // AppImage: nos lugares em que as pessoas costumam deixar, e uma pasta para dentro. A mais nova ganha.
    static const QRegularExpression nome("^recomp[ _.-]?launcher.*\\.appimage$", QRegularExpression::CaseInsensitiveOption);
    QFileInfo melhor, semPermissao;
    QStringList pastas{casa + "/Applications", casa + "/AppImages", casa + "/Aplicativos", casa + "/.local/bin", casa, casa + "/Downloads"};
    for (auto l : {QStandardPaths::DownloadLocation, QStandardPaths::DesktopLocation}) pastas << QStandardPaths::writableLocation(l);
    pastas.removeDuplicates();
    for (const QString &d : QStringList(pastas)) {
        if (d == casa || !d.startsWith(casa + '/')) continue;
        const QStringList dentro = QDir(d).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QString &x : dentro.mid(0, 200)) pastas << d + '/' + x;
    }
    for (const QString &d : std::as_const(pastas))
        for (const QFileInfo &f : QDir(d).entryInfoList(QDir::Files)) {
            if (!nome.match(f.fileName()).hasMatch()) continue;
            QFileInfo &m = f.isExecutable() ? melhor : semPermissao;
            if (!m.exists() || f.lastModified() > m.lastModified()) m = f;
        }
    // Um download pela metade já tem o nome certo: só serve inteiro.
    if (parado) *parado = !melhor.exists() && semPermissao.exists() && Atualizador::ehAppImage(semPermissao.filePath()) ? semPermissao.absoluteFilePath() : QString();
    return melhor.exists() ? melhor.absoluteFilePath() : QString();
}

QString Recomp::usar(const QString &arquivo)
{
    const QFileInfo f(arquivo);
    if (!f.isFile()) return tr("O arquivo não foi encontrado.");
    if (!Atualizador::ehAppImage(arquivo)) return tr("Este arquivo não é um AppImage inteiro. Se ele veio da internet, baixe de novo.");
    QString usado = f.absoluteFilePath();
    auto liberar = [](const QString &a) { QFile::setPermissions(a, QFile::permissions(a) | QFile::ExeOwner | QFile::ReadOwner); return QFileInfo(a).isExecutable() && !QStorageInfo(a).isReadOnly(); };
    // Um disco em exFAT ou NTFS pode não guardar a permissão: aí usa uma cópia.
    if (!liberar(usado)) {
        QDir().mkpath(m_casa + "/Applications");
        const QString copia = m_casa + "/Applications/" + f.fileName();
        if (copia == usado) return tr("Não consegui dar a permissão de executar a este arquivo.");
        QFile::remove(copia + ".parte");
        if (!QFile::copy(usado, copia + ".parte") || (QFile::exists(copia) && !QFile::remove(copia)) || !QFile::rename(copia + ".parte", copia) || !liberar(copia)) { QFile::remove(copia + ".parte"); return tr("Não consegui copiar para a pasta Applications. Há espaço livre?"); }
        usado = copia;
    }
    if (!m_preferencia.isEmpty()) {
        QDir().mkpath(QFileInfo(m_preferencia).path());
        QSaveFile p(m_preferencia);
        if (p.open(QIODevice::WriteOnly)) { p.write(QJsonDocument(QJsonObject{{"arquivo", usado}}).toJson()); p.commit(); }
    }
    atualizar();
    return {};
}

// A lista de versões do GitHub, da mais nova para a mais antiga. Ele ainda está em testes, então as de teste contam.
Recomp::Pacote Recomp::escolher(const QByteArray &json)
{
    static const QRegularExpression sha("^sha256:([0-9a-f]{64})$"), outro("(?:aarch64|arm64|armhf|i[36]86)", QRegularExpression::CaseInsensitiveOption);
    for (const QJsonValue &v : QJsonDocument::fromJson(json).array()) {
        if (v["draft"].toBool()) continue;
        for (const QJsonValue &a : v["assets"].toArray()) {
            Pacote p{v["tag_name"].toString(), a["name"].toString(), a["browser_download_url"].toString(), sha.match(a["digest"].toString().toLower()).captured(1), a["size"].toInteger()};
            if (!p.nome.endsWith(".appimage", Qt::CaseInsensitive) || p.nome.contains('/') || outro.match(p.nome).hasMatch()) continue;
            if (p.soma.isEmpty() || p.bytes < 1 << 20 || p.bytes > 1 << 30 || !p.url.startsWith("https://github.com/elripalda/RecompLauncher/releases/download/")) continue;
            return p;
        }
    }
    return {};
}

void Recomp::baixar()
{
    if (!m_rede || !m_baixa.isEmpty()) return;
    m_baixa = {{"fase", "procurando"}, {"pct", 0}};
    emit andou();
    const QString lista = "https://api.github.com/repos/elripalda/RecompLauncher/releases?per_page=15";
    auto ler = [this](const QByteArray &corpo, bool ok) {
        if (m_baixa["fase"] != "procurando") return;
        m_pacote = ok ? escolher(corpo) : Pacote{};
        if (m_pacote.url.isEmpty()) { fim(ok ? tr("Não achei uma versão para este computador na página do RecompLauncher.") : tr("O GitHub não respondeu. Confira a internet e tente de novo.")); return; }
        QDir().mkpath(m_casa + "/Applications");
        m_arquivo.setFileName(m_casa + "/Applications/.recomplauncher.parte");
        if (!m_arquivo.open(QIODevice::WriteOnly | QIODevice::Truncate)) { fim(m_arquivo.errorString()); return; }
        m_baixa = {{"fase", "baixando"}, {"pct", 0}, {"versao", m_pacote.versao}};
        emit andou();
        receber();
    };
    if (m_trocar) { QFile f(m_trocar(lista)); const bool ok = f.open(QIODevice::ReadOnly); ler(ok ? f.readAll() : QByteArray(), ok); return; }
    m_rede->obter(QUrl(lista), this, [ler](const Rede::Resposta &r) { ler(r.corpo, r.ok()); });
}

void Recomp::receber()
{
    if (!m_net) m_net = new QNetworkAccessManager(this);
    QNetworkRequest p(QUrl(m_trocar ? m_trocar(m_pacote.url) : m_pacote.url));
    p.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    p.setTransferTimeout(30000);
    p.setHeader(QNetworkRequest::UserAgentHeader, NOME_SISTEMA "-Launcher/" VERSAO_SISTEMA);
    QNetworkReply *r = m_resposta = m_net->get(p);
    r->setReadBufferSize(4 << 20);
    auto guardar = [this, r] {
        if (r != m_resposta) return;
        const QByteArray b = r->readAll();
        if (m_arquivo.write(b) != b.size()) { fim(tr("O disco encheu.")); return; }
        if (m_arquivo.size() > m_pacote.bytes) { fim(tr("O arquivo veio diferente do anunciado e foi apagado.")); return; }
        const int pct = int(m_arquivo.size() * 100 / m_pacote.bytes);
        if (pct == m_baixa["pct"].toInt()) return;
        m_baixa["pct"] = pct;
        emit andou();
    };
    connect(r, &QNetworkReply::readyRead, this, guardar);
    connect(r, &QNetworkReply::finished, this, [this, r, guardar] {
        r->deleteLater();
        if (r == m_resposta && r->error() == QNetworkReply::NoError) guardar();
        if (r != m_resposta) return;
        m_resposta = nullptr;
        if (r->error() != QNetworkReply::NoError) { fim(tr("O download falhou: %1").arg(r->errorString())); return; }
        m_arquivo.close();
        m_baixa["fase"] = "conferindo";
        emit andou();
        QFile a(m_arquivo.fileName());
        QCryptographicHash h(QCryptographicHash::Sha256);
        if (!a.open(QIODevice::ReadOnly) || !h.addData(&a) || h.result().toHex() != m_pacote.soma.toLatin1()) { fim(tr("O arquivo chegou diferente do original e foi apagado. Tente de novo.")); return; }
        a.close();
        const QString destino = m_casa + "/Applications/" + m_pacote.nome;
        if ((QFile::exists(destino) && !QFile::remove(destino)) || !QFile::rename(a.fileName(), destino)) { fim(tr("Não consegui guardar o arquivo na pasta Applications.")); return; }
        fim(usar(destino));
    });
}

void Recomp::cancelar() { if (!m_baixa.isEmpty()) fim(tr("Download cancelado.")); }

void Recomp::fim(const QString &erro)
{
    if (QNetworkReply *r = std::exchange(m_resposta, nullptr)) { r->abort(); r->deleteLater(); }
    m_arquivo.close();
    if (!m_arquivo.fileName().isEmpty()) QFile::remove(m_arquivo.fileName());
    const QString v = m_baixa["versao"].toString();
    m_baixa.clear();
    emit andou();
    emit baixou(erro.isEmpty(), erro.isEmpty() ? tr("RecompLauncher %1 instalado.").arg(v) : erro);
}

// Todos os jogos de um catálogo dele. Os de projetos que não ficam no GitHub, como o Longshot, vêm em uma segunda lista:
// "apps_min": [{"min": "versão", "apps": [...]}]. Os adicionados por link são uma lista simples.
QJsonArray Recomp::jogosDoCatalogo(const QByteArray &json)
{
    const QJsonDocument d = QJsonDocument::fromJson(json);
    if (d.isArray()) return d.array();
    QJsonArray l = d["apps"].toArray();
    QSet<QString> tem;
    for (const QJsonValue &v : std::as_const(l)) tem.insert(v["id"].toString());
    for (const QJsonValue &g : d["apps_min"].toArray())
        for (const QJsonValue &v : g["apps"].isArray() ? g["apps"].toArray() : QJsonArray{g})
            if (const QString id = v["id"].toString(); !id.isEmpty() && !tem.contains(id)) { tem.insert(id); l.append(v); }
    return l;
}

QHash<QString, Recomp::Ficha> Recomp::lerFichas(const QByteArray &json)
{
    QHash<QString, Ficha> r;
    for (const QJsonValue &v : jogosDoCatalogo(json)) {
        // Alguns só têm a arte do projeto, ou só a da grade.
        auto arte = [&](std::initializer_list<const char *> campos) {
            for (const char *k : campos)
                if (const QString u = v[QLatin1String(k)].toString(); u.startsWith('/') || u.startsWith("https://")) return u.startsWith('/') ? "https://recomplauncher.com" + u : u;
            return QString();
        };
        if (const QString id = v["id"].toString(); !id.isEmpty())
            r[id] = {v["game"].toString().startsWith("Multi Game", Qt::CaseInsensitive) ? QString() : v["game"].toString().simplified(), v["name"].toString().simplified(),
                     arte({"cover", "project_cover", "grid", "project_grid"}), arte({"hero", "project_hero"}),
                     v["tag"].toString().trimmed(), v["linux_tag"].toString().trimmed()};
    }
    return r;
}

bool Recomp::temVersaoNova(const QJsonObject &o, const Ficha &f, const QString &pasta)
{
    auto limpa = [](QString t) { t = t.trimmed().toLower(); while (t.startsWith('v') || t.startsWith('.')) t.remove(0, 1); return t; };
    const QString aprovada = o["proton"].toBool() || f.versaoLinux.isEmpty() ? f.versao : f.versaoLinux, nova = limpa(aprovada), tem = limpa(o["tag"].toString()), repo = o["repo"].toString();
    // Sem projeto, adicionado à mão ou com a versão escolhida pela pessoa: ele não oferece, e aqui também não.
    if (nova.isEmpty() || tem.isEmpty() || nova == tem || repo.isEmpty() || o["local"].toBool() || o["pinned"].toBool()) return false;
    // A lista de versões do projeto, da mais nova para a mais antiga, se ele já a tiver baixado.
    QFile l(pasta + "/cache/releases/" + QString(repo).replace(':', '_').replace("/", "__") + ".json");
    if (l.open(QIODevice::ReadOnly) && l.size() < 32 << 20) {
        int onde = -1, atual = -1, n = 0;
        for (const QJsonValue &v : QJsonDocument::fromJson(l.readAll()).array()) {
            const QString t = limpa(v["tag_name"].toString());
            if (t == nova && onde < 0) onde = n;
            if (t == tem && atual < 0) atual = n;
            ++n;
        }
        if (onde >= 0 && atual >= 0) return onde < atual;
    }
    // "nightly-680" e "3.0.0" não dá para comparar pelo nome: na dúvida, não avisa.
    return nova[0].isDigit() && tem[0].isDigit() && Atualizador::maisNova(nova, tem);
}

// A página de um jogo no site dele: "Longshot — PC recomp of The Legend of Zelda: Ocarina of Time · RecompLauncher".
Recomp::Ficha Recomp::lerPagina(const QString &html, const QString &id)
{
    static const QRegularExpression titulo("<title>([^<]+)</title>", QRegularExpression::CaseInsensitiveOption), partes("^(.+?)\\s+[\u2014\u2013-]\\s+PC (?:recomp|port) of (.+?)(?:\\s+[\u00b7|]\\s+RecompLauncher)?$"),
        og("<meta[^>]+property=[\"']og:image[\"'][^>]+content=[\"'](https://[^\"']+)[\"']", QRegularExpression::CaseInsensitiveOption);
    Ficha f;
    QTextDocument t;                        // desfaz &amp; e companhia
    t.setHtml(titulo.match(html).captured(1));
    if (const auto m = partes.match(t.toPlainText().simplified()); m.hasMatch()) { f.projeto = m.captured(1); f.jogo = m.captured(2); }
    auto midia = [&](const char *tipo) {
        const QRegularExpression r("https://recompstore\\.com/media/pc-" + QRegularExpression::escape(id) + '-' + tipo + "[A-Za-z0-9_]*-[0-9a-f]+\\.(?:jpe?g|png|webp)");
        return r.match(html).captured(0);
    };
    f.capa = midia("cover");
    f.heroi = midia("hero");
    if (const QString u = og.match(html).captured(1); f.heroi.isEmpty()) f.heroi = u;
    return f;
}

Recomp::Ficha Recomp::fichaDe(const QHash<QString, Ficha> &fichas, const QString &id, const QString &nome)
{
    if (const auto it = fichas.constFind(id); it != fichas.cend()) return *it;
    auto simples = [](const QString &t) { QString s; for (QChar c : t) if (c.isLetterOrNumber()) s += c.toCaseFolded(); return s; };
    const QString n = simples(nome), i = simples(id);
    for (auto it = fichas.cbegin(); it != fichas.cend(); ++it) {
        const QString p = simples(it->projeto), c = simples(it.key());
        if (!n.isEmpty() && (n == p || n == c || i == c || i == p)) return *it;
    }
    return {};
}

const QHash<QString, Recomp::Ficha> &Recomp::catalogo(const QString &arquivo)
{
    Lido &l = m_catalogos[arquivo];
    const QFileInfo i(arquivo);
    if (const QDateTime q = i.lastModified(); !i.exists() || q != l.quando) {
        l.quando = q;
        QFile f(arquivo);
        l.fichas = i.exists() && i.size() < 64 << 20 && f.open(QIODevice::ReadOnly) ? lerFichas(f.readAll()) : QHash<QString, Ficha>();
    }
    return l.fichas;
}

void Recomp::atualizar()
{
    const QString dados = qEnvironmentVariable("XDG_DATA_HOME", m_casa + "/.local/share");
    m_pasta = dados + "/com.recomplauncher.app";
    // O que a pessoa escolheu vale mais que o que for achado, enquanto existir.
    m_programa = m_preferencia.isEmpty() ? QString() : lerJson(m_preferencia)["arquivo"].toString();
    m_parado.clear();
    if (const QFileInfo f(m_programa); m_programa.isEmpty() || !f.isFile() || !f.isExecutable()) m_programa = achar(m_casa, &m_parado);
    if (!m_programa.isEmpty()) { if (const QStringList d = m_chegada.directories(); !d.isEmpty()) m_chegada.removePaths(d); }
    else if (m_chegada.directories().isEmpty())
        for (const QString &d : {QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), m_casa + "/Applications"}) if (d != m_casa && QFileInfo(d).isDir()) m_chegada.addPath(d);
    if (m_vigia.directories().isEmpty()) {
        if (QDir(m_pasta).exists()) m_vigia.addPath(m_pasta);
        else if (!m_procura.isActive()) m_procura.start(10000);      // nunca foi aberto neste PC
    } else m_procura.stop();
    // Do arquivo da conta, só o nome. O código de acesso é dele e não é usado aqui.
    const QJsonObject conta = lerJson(m_pasta + "/account.json"), tudo = lerJson(m_pasta + "/library.json");
    m_usuario = conta["user"]["username"].toString();
    const QJsonObject lib = tudo["installed"].toObject(), nomes = tudo["settings"]["ui"]["names"].toObject();
    m_semFicha.clear();
    QList<Item> l;
    QHash<QString, QString> projetos;
    static const QRegularExpression valido("^[A-Za-z0-9][A-Za-z0-9._:-]*$");
    for (auto it = lib.begin(); it != lib.end() && !m_programa.isEmpty(); ++it) {
        const QJsonObject o = it->toObject();
        const QString id = o["id"].toString(it.key());
        if (!valido.match(id).hasMatch() || !QFileInfo::exists(o["path"].toString())) continue;
        Item i;
        i.id = "recomp-" + id;
        // "Longshot" é o projeto; o jogo é "Ocarina of Time". Sem o nome do jogo na lista dele, vale o do catálogo.
        const QString projeto = o["name"].toString(id).simplified();
        Ficha f;
        for (const QString &c : {m_pasta + "/cache/pc-catalog.json", m_nosso, m_pasta + "/my-recomps.json", m_paginas}) {
            const Ficha x = c.isEmpty() ? Ficha() : fichaDe(catalogo(c), id, projeto);
            if (f.jogo.isEmpty()) f.jogo = x.jogo;
            if (f.capa.isEmpty()) f.capa = x.capa;
            if (f.heroi.isEmpty()) f.heroi = x.heroi;
        }
        const QString jogo = o["game"].toString().startsWith("Multi Game", Qt::CaseInsensitive) ? QString() : o["game"].toString().simplified();     // um pacote com vários
        i.nome = !jogo.isEmpty() && jogo.compare(projeto, Qt::CaseInsensitive) != 0 ? jogo : !f.jogo.isEmpty() ? f.jogo : projeto;
        projetos[i.id] = i.projeto = projeto;
        // Sem ficha em lugar nenhum: o site dele tem uma página para cada jogo do catálogo.
        if (f.jogo.isEmpty() && jogo.isEmpty() && !id.startsWith("local-") && !id.startsWith("own-")) m_semFicha << id;
        // O que a pessoa escolheu lá vale aqui também.
        if (const QString n = nomes[id].toString().simplified(); !n.isEmpty()) i.nome = n;
        for (const auto &[campo, onde] : {std::pair{"cover_file", &f.capa}, std::pair{"hero_file", &f.heroi}})
            if (const QString a = o[QLatin1String(campo)].toString(); a.startsWith('/') && QFileInfo(a).isFile()) *onde = a;
        i.origem = "recomp";
        i.arquivo = m_programa;
        i.argumentos = "--play " + id;
        i.ultimoUso = o["last_played"].toInteger() * 1000;
        i.adicionadoEm = o["installed_at"].toInteger() * 1000;
        i.segundos = int(o["played_secs"].toInteger());
        i.capa = f.capa;
        i.heroi = f.heroi;
        // Só pelo código exato: um nome parecido pode ser de outro projeto. Vale a lista mais recente das duas.
        const QString deles = m_pasta + "/cache/pc-catalog.json";
        const bool nossa = !m_nosso.isEmpty() && QFileInfo(m_nosso).lastModified() > QFileInfo(deles).lastModified();
        i.atualizar = temVersaoNova(o, catalogo(nossa ? m_nosso : deles).value(id), m_pasta);
        l << i;
    }
    // O mesmo jogo em dois projetos: o nome do projeto diz qual é qual.
    QHash<QString, int> iguais;
    for (const Item &i : std::as_const(l)) ++iguais[i.nome.toCaseFolded()];
    for (Item &i : l) if (iguais[i.nome.toCaseFolded()] > 1 && projetos[i.id].compare(i.nome, Qt::CaseInsensitive) != 0) i.nome += " (" + projetos[i.id] + ')';
    std::sort(l.begin(), l.end(), [](const Item &a, const Item &b) { return a.nome.localeAwareCompare(b.nome) < 0; });
    m_itens = l;
    emit mudou();
}
