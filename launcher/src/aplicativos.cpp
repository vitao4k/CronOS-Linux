#include "aplicativos.h"
#include "biblioteca.h"
#include "executor.h"
#include "processos.h"
#include "steam.h"
#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <csignal>
#include <unistd.h>

Aplicativos::Aplicativos(Biblioteca *biblioteca, Executor *executor, Steam *steam, const QString &estado, QObject *pai)
    : QObject(pai), m_biblioteca(biblioteca), m_executor(executor), m_steam(steam), m_estado(estado)
{
    carregar();
    atualizar();
    // Instalou ou removeu um programa: a lista se atualiza sozinha.
    m_espera.setSingleShot(true);
    m_espera.setInterval(1500);
    connect(&m_espera, &QTimer::timeout, this, &Aplicativos::atualizar);
    connect(&m_vigia, &QFileSystemWatcher::directoryChanged, this, [this] { m_espera.start(); });
    connect(biblioteca, &Biblioteca::mudou, this, [this] { ++m_revisao; emit mudou(); });
    connect(steam, &Steam::abertaMudou, this, [this] { emit abertosMudou(); });
    connect(&m_checagem, &QTimer::timeout, this, &Aplicativos::verificar);
    if (!m_abertos.isEmpty()) m_checagem.start(2000);
}

void Aplicativos::atualizar()
{
    m_atalhos = Atalhos::todos();
    for (const QString &p : Atalhos::pastasPadrao())
        if (QFileInfo::exists(p) && !m_vigia.directories().contains(p)) m_vigia.addPath(p);
    ++m_revisao;
    emit mudou();
}

static bool ehSteam(const QStringList &c)
{
    return !c.isEmpty() && (QFileInfo(c.first()).fileName().startsWith("steam") || c.contains("com.valvesoftware.Steam"));
}

QVariantMap Aplicativos::paraMapa(const Atalhos::Atalho &a) const
{
    const bool steam = ehSteam(a.comando);
    QString icone = a.icone;
    // Como a janela dele se apresenta ao sistema: serve para achá-la quando o programa entrega o trabalho a outro processo.
    QStringList classes{a.id.toLower(), a.janela.toLower(), a.comando.isEmpty() ? QString() : QFileInfo(a.comando.first()).fileName().toLower()};
    for (const char *c : {"flatpak", "env", "bash", "sh", "python3", "java", "wine", "gapplication", ""}) classes.removeAll(QLatin1String(c));
    classes.removeDuplicates();
    if (!icone.startsWith('/') && !QIcon::hasThemeIcon(icone)) icone.clear();
    if (icone.startsWith('/') && !QFile::exists(icone)) icone.clear();
    return {{"acao", steam ? "steam" : "app"}, {"id", steam ? QString("steam") : "app-" + a.id}, {"nome", a.nome}, {"categoria", "app"},
            {"descricao", a.descricao}, {"comando", a.comando}, {"icone", icone}, {"glifo", "janela"}, {"terminal", a.terminal},
            {"classes", classes}, {"navegador", a.categorias.contains("WebBrowser")}, {"jogo", a.categorias.split(';').contains("Game")}};
}

QVariantList Aplicativos::lista(const QString &busca) const
{
    const QString b = Biblioteca::normal(busca.trimmed());
    QVariantList l = m_biblioteca->apps();
    bool temSteam = false;
    const QString eu = QStandardPaths::findExecutable("cronos-launcher");
    for (const Atalhos::Atalho &a : m_atalhos) {
        // Atalhos que a Steam cria para cada jogo já estão na Biblioteca.
        if (a.comando.join(' ').contains("steam://rungameid/")) continue;
        if (a.id == "cronos-launcher" || (!eu.isEmpty() && a.comando.first() == eu)) continue;
        const QVariantMap m = paraMapa(a);
        if (m["acao"] == "steam") {
            if (temSteam) continue;
            temSteam = true;
        }
        l.append(m);
    }
    QVariantList s;
    for (QVariant &v : l) {
        QVariantMap m = v.toMap();
        if (!b.isEmpty() && !Biblioteca::normal(m["nome"].toString()).contains(b) && !Biblioteca::normal(m["descricao"].toString()).contains(b)) continue;
        m["fixo"] = m_fixos.contains(m["id"].toString());
        s.append(m);
    }
    QCollator c(QLocale(QLocale::Portuguese, QLocale::Brazil));
    c.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(s.begin(), s.end(), [&](const QVariant &x, const QVariant &y) {
        const QVariantMap a = x.toMap(), d = y.toMap();
        if (a["fixo"] != d["fixo"]) return a["fixo"].toBool();
        // Na busca, quem combina pelo nome vem antes de quem combina só pela descrição.
        if (!b.isEmpty()) {
            const bool na = Biblioteca::normal(a["nome"].toString()).contains(b), nd = Biblioteca::normal(d["nome"].toString()).contains(b);
            if (na != nd) return na;
        }
        return c.compare(a["nome"].toString(), d["nome"].toString()) < 0;
    });
    return s;
}

bool Aplicativos::fixar(const QString &id)
{
    if (!m_fixos.removeOne(id)) m_fixos.append(id);
    gravar();
    ++m_revisao;
    emit mudou();
    return m_fixos.contains(id);
}

// A Steam conta como programa comum: a tela dela no desktop é de mouse.
bool Aplicativos::usaMouse(const QVariantMap &app) const { return !app.isEmpty() && (app["jogo"].toBool() && app["id"] != "steam") == m_mouseTrocado.contains(app["id"].toString()); }

void Aplicativos::trocarMouse(const QVariantMap &app)
{
    const QString id = app["id"].toString();
    if (!m_mouseTrocado.removeOne(id)) m_mouseTrocado.append(id);
    gravar();
    ++m_revisao;
    emit mudou();
}

QString Aplicativos::abrir(const QVariantMap &app)
{
    const QString id = app["id"].toString();
    if (app["acao"] == "steam") {
        m_executor->abrirSteam();
        return {};
    }
    if (aberto(id)) return {};
    QVariantMap item = app;
    if (app["terminal"].toBool()) {
        // Programa de terminal precisa de uma janela de terminal em volta.
        QStringList c = app["comando"].toStringList();
        for (const QStringList &t : {QStringList{"konsole", "-e"}, QStringList{"alacritty", "-e"}, QStringList{"kitty"}, QStringList{"foot"}, QStringList{"xterm", "-e"}})
            if (!QStandardPaths::findExecutable(t.first()).isEmpty()) { c = t + c; break; }
        if (c.size() == app["comando"].toStringList().size()) return tr("%1 precisa de um programa de terminal, e nenhum foi encontrado.").arg(app["nome"].toString());
        item["comando"] = c;
    }
    const Executor::Comando c = m_executor->montar(item);
    if (!c.erro.isEmpty()) return c.erro;

    Sessao s;
    s.app = app;
    s.marca = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    s.inicio = QDateTime::currentMSecsSinceEpoch();
    QProcessEnvironment e = m_executor->ambiente();
    for (const auto &[k, v] : c.ambiente) e.insert(k, v);
    e.insert(Executor::MARCA, QString::fromLatin1(s.marca));
    if (!c.prefixo.isEmpty()) QDir().mkpath(c.prefixo);

    auto *p = new QProcess;
    p->setProcessEnvironment(e);
    p->setWorkingDirectory(c.pasta);
    p->setStandardInputFile(QProcess::nullDevice());
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardOutputFile(m_executor->arquivoRegistro(id), QIODevice::Truncate);
    p->setChildProcessModifier([] { ::setsid(); });
    connect(p, &QProcess::finished, this, [this, id, marca = s.marca](int cod, QProcess::ExitStatus st) {
        if (!m_abertos.contains(id) || m_abertos[id].marca != marca) return;
        m_abertos[id].soltou = true;
        m_abertos[id].codigo = st == QProcess::CrashExit ? 128 : cod;
        QTimer::singleShot(200, this, &Aplicativos::verificar);
    });
    connect(p, &QProcess::finished, p, &QObject::deleteLater);
    p->start(c.partes.first(), c.partes.mid(1));
    if (!p->waitForStarted(5000)) {
        const QString erro = tr("Não foi possível abrir: %1").arg(p->errorString());
        delete p;
        return erro;
    }
    m_abertos.insert(id, s);
    gravar();
    m_checagem.start(2000);
    emit abertosMudou();
    return {};
}

QString Aplicativos::abrirEndereco(const QVariantMap &navegador, const QString &url)
{
    if (!url.startsWith("https://")) return tr("Endereço inválido.");
    QVariantMap a = navegador;
    a["comando"] = navegador["comando"].toStringList() << url;
    if (!aberto(a["id"].toString())) return abrir(a);
    // O navegador já está aberto: a segunda chamada só entrega o endereço a ele.
    const QStringList c = a["comando"].toStringList();
    QProcess p;
    p.setProgram(c.first());
    p.setArguments(c.mid(1));
    p.setProcessEnvironment(m_executor->ambiente());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    return p.startDetached() ? QString() : tr("Não foi possível abrir o navegador.");
}

void Aplicativos::verificar()
{
    const auto vivos = Processos::porMarca(Executor::MARCA);
    const qint64 agora = QDateTime::currentMSecsSinceEpoch();
    QList<QVariantMap> falhas;
    bool mudou_ = false;
    for (auto it = m_abertos.begin(); it != m_abertos.end();) {
        const auto pids = vivos.value(it->marca);
        if (!pids.isEmpty()) {
            it->vazio = 0;
            if (it->fechandoEm && agora - it->fechandoEm > 6000) Processos::sinal(pids, SIGKILL);
            ++it;
            continue;
        }
        if (++it->vazio < 2) { ++it; continue; }
        if (it->codigo != 0 && !it->fechandoEm && agora - it->inicio < 15000) falhas << it->app;
        // Saiu sem erro: pode ter passado o pedido para uma janela que já existia (navegadores e programas do KDE fazem isso).
        else if (it->codigo == 0 && !it->fechandoEm) m_entregues[it.key()] = it->app;
        it = m_abertos.erase(it);
        mudou_ = true;
    }
    if (m_abertos.isEmpty()) m_checagem.stop();
    if (mudou_) { gravar(); emit abertosMudou(); }
    for (const QVariantMap &a : std::as_const(falhas)) emit falhou(a);
}

bool Aplicativos::aberto(const QString &id) const { return id == "steam" ? m_steam->aberta() : m_abertos.contains(id); }

QVariantMap Aplicativos::donoDaJanela(qint64 pid, const QStringList &classes) const
{
    if (const QVariantMap a = dono(pid); !a.isEmpty()) return a;
    if (pid > 0 && m_executor->pids().contains(QVariant(pid))) return {};
    auto combina = [&](const QVariantMap &a) { for (const QString &c : a["classes"].toStringList()) if (classes.contains(c)) return true; return false; };
    for (const Sessao &s : m_abertos) if (combina(s.app)) return s.app;
    for (const QVariantMap &a : m_entregues) if (combina(a)) return a;
    return {};
}

QVariantMap Aplicativos::maisNovo() const
{
    const Sessao *s = nullptr;
    for (const Sessao &x : m_abertos) if (!s || x.inicio > s->inicio) s = &x;
    return s ? s->app : QVariantMap();
}

void Aplicativos::fecharTudo()
{
    for (const QString &id : m_abertos.keys()) fechar(id);
}

QVariantList Aplicativos::pids(const QString &id) const
{
    QVariantList l;
    const auto p = id == "steam" ? Processos::arvore(m_steam->pid()) : Processos::comMarca(Executor::MARCA, m_abertos.value(id).marca);
    // Um jogo da Steam é filho da Steam, mas a janela dele é do jogo.
    const QVariantList jogo = m_executor->pids();
    for (auto x : p)
        if (!jogo.contains(QVariant(qint64(x)))) l << x;
    return l;
}

QVariantMap Aplicativos::dono(qint64 pid) const
{
    if (pid <= 0 || m_executor->pids().contains(QVariant(pid))) return {};
    for (auto it = m_abertos.cbegin(); it != m_abertos.cend(); ++it)
        if (Processos::comMarca(Executor::MARCA, it->marca).contains(pid)) return it->app;
    if (m_steam->aberta() && Processos::arvore(m_steam->pid()).contains(pid)) return {{"id", "steam"}, {"nome", "Steam"}, {"categoria", "app"}, {"acao", "steam"}, {"jogo", true}};
    return {};
}

void Aplicativos::fechar(const QString &id)
{
    if (id == "steam") { m_executor->fecharSteam(); return; }
    if (!m_abertos.contains(id)) return;
    m_abertos[id].fechandoEm = QDateTime::currentMSecsSinceEpoch();
    const auto p = Processos::comMarca(Executor::MARCA, m_abertos[id].marca);
    Processos::sinal(p, SIGTERM);
    QTimer::singleShot(600, this, &Aplicativos::verificar);
    QTimer::singleShot(1200, this, &Aplicativos::verificar);
}

QVariantList Aplicativos::abertos() const
{
    QList<Sessao> l = m_abertos.values();
    std::sort(l.begin(), l.end(), [](const Sessao &a, const Sessao &b) { return a.inicio > b.inicio; });
    QVariantList s;
    for (const Sessao &x : l) s << x.app;
    if (m_steam->aberta()) s << QVariantMap{{"id", "steam"}, {"nome", "Steam"}, {"categoria", "app"}, {"acao", "steam"}, {"jogo", true}, {"icone", "steam"}, {"glifo", "controle"}};
    return s;
}

// Guarda o que está aberto: se o launcher reiniciar, continua acompanhando.
void Aplicativos::gravar() const
{
    QJsonArray a;
    for (const Sessao &s : m_abertos) a.append(QJsonObject{{"app", QJsonObject::fromVariantMap(s.app)}, {"marca", QString::fromLatin1(s.marca)}, {"inicio", s.inicio}});
    QSaveFile f(m_estado + "/aplicativos.json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{"abertos", a}, {"fixos", QJsonArray::fromStringList(m_fixos)}, {"mouseTrocado", QJsonArray::fromStringList(m_mouseTrocado)}}).toJson());
    f.commit();
}

void Aplicativos::carregar()
{
    QFile f(m_estado + "/aplicativos.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (const QJsonValue &v : o["fixos"].toArray()) m_fixos << v.toString();
    for (const QJsonValue &v : o["mouseTrocado"].toArray()) m_mouseTrocado << v.toString();
    const auto vivos = Processos::porMarca(Executor::MARCA);
    for (const QJsonValue &v : o["abertos"].toArray()) {
        Sessao s;
        s.app = v["app"].toObject().toVariantMap();
        s.marca = v["marca"].toString().toLatin1();
        s.inicio = v["inicio"].toInteger();
        s.soltou = true;
        if (vivos.contains(s.marca)) m_abertos.insert(s.app["id"].toString(), s);
    }
}

void Aplicativos::mandar(const QVariantMap &app)
{
    // Uma segunda cópia entrega o pedido à primeira e sai.
    const QStringList c = app["comando"].toStringList();
    if (c.isEmpty()) return;
    QProcess p;
    p.setProgram(c.first());
    p.setArguments(c.mid(1));
    p.setProcessEnvironment(m_executor->ambiente());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.startDetached();
}
