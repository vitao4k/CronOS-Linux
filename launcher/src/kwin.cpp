#include "kwin.h"
#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>
#include <unistd.h>

static constexpr const char *SERVICO = "org.kde.KWin", *SCRIPTS = "/Scripting", *TELA = "org.kde.kwin.Scripting";
static constexpr const char *CAMINHO = "/org/cronos/Janelas", *PORTA = "org.cronos.Janelas";

static const char *JANELAS = "const janelas = workspace.windowList ? workspace.windowList() : workspace.clientList();\n";

// Aceita as respostas do script com qualquer tipo de número: o KWin muda isso entre versões.
struct Kwin::Porta : QDBusVirtualObject {
    explicit Porta(Kwin *k) : QDBusVirtualObject(k), dono(k) {}
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &m, const QDBusConnection &) override
    {
        if (m.interface() != PORTA) return false;
        // Só o KWin fala com esta porta.
        if (const QDBusReply<QString> r = dono->m_barramento.interface()->serviceOwner(SERVICO); !r.isValid() || r.value() != m.service()) return false;
        dono->receber(m.member(), m.arguments());
        return true;
    }
    Kwin *dono;
};

Kwin::Kwin(QObject *pai) : QObject(pai), m_barramento(QDBusConnection::sessionBus()) {}

static QString lista(const QStringList &l) { return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(l)).toJson(QJsonDocument::Compact)); }

Kwin::~Kwin()
{
    if (m_pronto && !m_cheias.isEmpty()) {
        // Sem o launcher, nenhum programa precisa ficar preso por cima dos outros.
        rodar(QString(JANELAS) + QString("const presos = %1; for (const w of janelas) if (presos.includes(\"\" + w.internalId)) w.keepAbove = false; callDBus(%2, %3, %4, \"unloadScript\", %5);")
              .arg(lista(QStringList(m_presos.cbegin(), m_presos.cend())), texto(SERVICO), texto(SCRIPTS), texto(TELA), texto(m_ponte + "-fim")), m_ponte + "-fim");
        m_barramento.call(QDBusMessage::createMethodCall(SERVICO, SCRIPTS, TELA, "isScriptLoaded") << m_ponte, QDBus::Block, 1000);    // espera ele atender
        // O KWin lê o arquivo logo depois disso: quem o apaga é o próximo launcher.
    }
    if (m_pronto) m_barramento.call(QDBusMessage::createMethodCall(SERVICO, SCRIPTS, TELA, "unloadScript") << m_ponte, QDBus::NoBlock);
}

QString Kwin::texto(const QString &t)
{
    // JSON é um pedaço válido de JavaScript: nomes de janelas nunca viram código.
    const QByteArray j = QJsonDocument(QJsonArray{t}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(j.mid(1, j.size() - 2));
}

static QString lista(const QList<qint64> &l) { QStringList s; for (qint64 n : l) s << QString::number(n); return '[' + s.join(',') + ']'; }

bool Kwin::iniciar(const QStringList &cheias)
{
    m_cheias = cheias;
    if (!m_barramento.isConnected() || !m_barramento.interface()->isServiceRegistered(SERVICO)) return false;
    m_porta = new Porta(this);
    if (!m_barramento.registerVirtualObject(CAMINHO, m_porta)) return false;
    m_ponte = QString("cronos-ponte-%1").arg(::getpid());
    for (QDir d(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)); const QString &a : d.entryList({"cronos-ponte-*-fim.js"}, QDir::Files)) d.remove(a);
    m_pronto = true;
    // workspace.windowActivated é do Plasma 6; clientActivated, do 5.
    rodar(QString(R"(
        const avisar = (w) => w ? callDBus(%1, %2, %3, "Frente", w.pid || 0, "" + w.internalId, "" + (w.resourceClass || ""), "" + (w.desktopFileName || ""), "" + (w.caption || ""), !!w.normalWindow)
                                : callDBus(%1, %2, %3, "Frente", 0, "", "", "", "", false);
        (workspace.windowActivated || workspace.clientActivated).connect(avisar);
        avisar(workspace.activeWindow || workspace.activeClient);

        // ---- Quem fica por cima ----
        // Uma tela cheia comum perde para a barra de tarefas assim que outra janela recebe o foco. Por isso o launcher é uma
        // janela sem borda, do tamanho da tela, sempre na camada de cima; e os programas ficam nela também, à frente dele.
        const nosso = %4, cheias = %5;
        const minha = (w) => w.pid === nosso, principal = (w) => minha(w) && cheias.some((t) => w.caption === t || ("" + w.caption).startsWith(t + " \u2014"));
        const programa = (w) => !minha(w) && (w.normalWindow || w.dialog || w.utility) && !w.dock && !w.desktopWindow;
        const todas = () => workspace.windowList ? workspace.windowList() : workspace.clientList();
        const igual = (a, b) => a.x === b.x && a.y === b.y && a.width === b.width && a.height === b.height;
        const cobrir = (w) => {
            const t = w.output ? w.output.geometry : workspace.clientArea(KWin.FullScreenArea, w);
            if (w.fullScreen) w.fullScreen = false;
            w.noBorder = true;
            w.keepAbove = true;
            if (!igual(w.frameGeometry, t)) w.frameGeometry = { x: t.x, y: t.y, width: t.width, height: t.height };
        };
        const levantar = (w) => { if (workspace.raiseWindow) workspace.raiseWindow(w); };
        // Os programas abertos voltam para a frente do launcher, na ordem em que estavam; depois, o nosso teclado e as dicas.
        const arrumar = () => {
            const o = workspace.stackingOrder || todas();
            for (const w of o) if (programa(w) && w.keepAbove && !w.minimized) levantar(w);
            for (const w of o) if (minha(w) && w.caption !== cheias[0]) levantar(w);
        };
        const contar = (w) => { if (!minha(w) && w.normalWindow) callDBus(%1, %2, %3, "Estado", "" + w.internalId, w.pid || 0, "" + (w.resourceClass || ""), "" + (w.desktopFileName || ""), !!w.minimized); };
        const prender = (w) => { if (!w.keepAbove) callDBus(%1, %2, %3, "Preso", "" + w.internalId); w.keepAbove = true; levantar(w); };
        const conhecer = (w, nova) => {
            if (minha(w)) {
                if (principal(w)) cobrir(w);
                else if (nova && w.onScreenDisplay) {
                    // O KWin põe os avisos no meio da tela. O teclado e as dicas ficam embaixo.
                    const t = w.output ? w.output.geometry : workspace.clientArea(KWin.FullScreenArea, w), g = w.frameGeometry;
                    w.frameGeometry = { x: t.x + Math.round((t.width - g.width) / 2), y: t.y + Math.round(t.height - g.height - t.height / 27), width: g.width, height: g.height };
                }
                w.captionChanged.connect(() => { if (principal(w)) cobrir(w); });
                w.frameGeometryChanged.connect(() => { if (principal(w)) cobrir(w); });
                return;
            }
            // Só as que abrem depois do launcher. Um jogo em tela cheia já fica acima de tudo sozinho.
            if (nova && programa(w)) prender(w);
            w.minimizedChanged.connect(() => contar(w));
            contar(w);
        };
        todas().forEach((w) => conhecer(w, false));
        (workspace.windowAdded || workspace.clientAdded).connect((w) => conhecer(w, true));
        (workspace.windowRemoved || workspace.clientRemoved).connect((w) => { if (w && !minha(w)) callDBus(%1, %2, %3, "Saiu", "" + w.internalId); });
        (workspace.windowActivated || workspace.clientActivated).connect((w) => {
            if (!w) return;
            if (principal(w)) arrumar();
            // Um programa que já estava aberto antes do launcher e foi chamado agora.
            else if (programa(w) && !w.keepAbove && !w.fullScreen && todas().some((x) => minha(x) && x.caption === cheias[0] && !x.minimized)) prender(w);
        });
        // Trocou a resolução ou o monitor.
        const telas = () => todas().forEach((w) => { if (principal(w)) cobrir(w); });
        if (workspace.screensChanged) workspace.screensChanged.connect(telas);
        if (workspace.virtualScreenGeometryChanged) workspace.virtualScreenGeometryChanged.connect(telas);
    )").arg(texto(m_barramento.baseService()), texto(CAMINHO), texto(PORTA)).arg(::getpid()).arg(lista(m_cheias)), m_ponte);
    return m_pronto;
}

void Kwin::rodar(const QString &codigo, const QString &nome)
{
    if (!m_pronto) return;
    const QString pasta = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation), arq = pasta + '/' + nome + ".js";
    QFile f(arq);
    if (pasta.isEmpty() || !f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { m_pronto = false; return; }
    f.write(codigo.toUtf8());
    f.close();
    const QDBusReply<int> r = m_barramento.call(QDBusMessage::createMethodCall(SERVICO, SCRIPTS, TELA, "loadScript") << arq << nome, QDBus::Block, 3000);
    if (r.isValid() && r.value() >= 0) m_barramento.call(QDBusMessage::createMethodCall(SERVICO, SCRIPTS, TELA, "start"), QDBus::NoBlock);
    else if (nome == m_ponte) m_pronto = false;
    // Os comandos de uma vez só saem da memória do KWin depois de rodar; a ponte fica.
    QTimer::singleShot(3000, this, [this, arq, nome] {
        QFile::remove(arq);
        if (nome != m_ponte) m_barramento.call(QDBusMessage::createMethodCall(SERVICO, SCRIPTS, TELA, "unloadScript") << nome, QDBus::NoBlock);
    });
}

void Kwin::receber(const QString &membro, const QVariantList &a)
{
    if (membro == "Estado" && a.size() >= 5) {
        m_janelas[a[0].toString()] = {a[1].toLongLong(), a[2].toString().toLower(), a[3].toString().toLower(), a[4].toBool()};
        emit minimizadasMudaram();
        return;
    }
    if (membro == "Preso" && a.size() >= 1) { m_presos.insert(a[0].toString()); return; }
    if (membro == "Saiu" && a.size() >= 1) { m_presos.remove(a[0].toString()); if (m_janelas.remove(a[0].toString())) emit minimizadasMudaram(); return; }
    if (membro != "Frente" || a.size() < 6) return;
    const Janela j{a[0].toLongLong(), a[1].toString(), a[2].toString(), a[3].toString(), a[4].toString(), a[5].toBool()};
    if (j == m_frente) return;
    m_frente = j;
    emit mudou();
}

void Kwin::emJanela(const QString &id, double fracao)
{
    // Só mexe em janelas que ocupam (quase) a tela toda. Caixas de diálogo e janelas pequenas ficam como estão.
    rodar(QString(JANELAS) + QString(R"(
        for (const w of janelas) {
            if ("" + w.internalId !== %1 || !w.normalWindow) continue;
            const a = workspace.clientArea(KWin.PlacementArea, w), g = w.frameGeometry;
            if (!w.fullScreen && g.width < a.width * 0.93 && g.height < a.height * 0.93) continue;
            if (w.fullScreen) w.fullScreen = false;
            w.setMaximize(false, false);
            if (!w.resizeable) continue;
            const l = Math.round(a.width * %2), h = Math.round(a.height * %2);
            w.frameGeometry = { x: a.x + Math.round((a.width - l) / 2), y: a.y + Math.round((a.height - h) / 2), width: l, height: h };
        }
    )").arg(texto(id)).arg(fracao), QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

void Kwin::trazer(const QList<qint64> &pids, const QStringList &classes)
{
    rodar(QString(JANELAS) + QString(R"(
        const pids = %1, classes = %2;
        let alvo = null, area = -1;
        for (const w of janelas) {
            if (!w.normalWindow || !(pids.includes(w.pid) || classes.includes(("" + w.resourceClass).toLowerCase()) || classes.includes(("" + w.desktopFileName).toLowerCase()))) continue;
            const g = w.frameGeometry;
            if (g.width * g.height > area) { area = g.width * g.height; alvo = w; }
        }
        if (alvo) { alvo.minimized = false; if ("activeWindow" in workspace) workspace.activeWindow = alvo; else workspace.activeClient = alvo; }
    )").arg(lista(pids), lista(classes)), QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

void Kwin::minimizar(const QList<qint64> &pids, const QStringList &classes)
{
    rodar(QString(JANELAS) + QString("const pids = %1, classes = %2; for (const w of janelas) if (w.normalWindow && (pids.includes(w.pid) || classes.includes((\"\" + w.resourceClass).toLowerCase()) || classes.includes((\"\" + w.desktopFileName).toLowerCase()))) w.minimized = true;").arg(lista(pids), lista(classes)),
          QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

void Kwin::soltar(const QList<qint64> &pids)
{
    if (pids.isEmpty()) return;
    rodar(QString(JANELAS) + QString("const pids = %1; for (const w of janelas) if (pids.includes(w.pid)) w.keepAbove = false;").arg(lista(pids)), QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

bool Kwin::minimizada(const QList<qint64> &pids, const QStringList &classes) const
{
    bool achou = false;
    for (const Estado &e : m_janelas) {
        if (!pids.contains(e.pid) && !combina(e, classes)) continue;
        if (!e.minimizada) return false;
        achou = true;
    }
    return achou;
}

void Kwin::fechar(const QStringList &classes, qint64 menosPid)
{
    rodar(QString(JANELAS) + QString(R"(
        const classes = %1;
        for (const w of janelas) {
            if (!w.normalWindow || w.pid === %2) continue;
            if (!classes.length || classes.includes(("" + w.resourceClass).toLowerCase()) || classes.includes(("" + w.desktopFileName).toLowerCase())) w.closeWindow();
        }
    )").arg(lista(classes)).arg(menosPid), QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

void Kwin::fecharDe(const QList<qint64> &pids, const QStringList &classes)
{
    rodar(QString(JANELAS) + QString("const pids = %1, classes = %2; for (const w of janelas) if (w.normalWindow && (pids.includes(w.pid) || classes.includes((\"\" + w.resourceClass).toLowerCase()) || classes.includes((\"\" + w.desktopFileName).toLowerCase()))) w.closeWindow();").arg(lista(pids), lista(classes)),
          QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

void Kwin::fecharOutras(const QStringList &classes, const QList<qint64> &pids)
{
    rodar(QString(JANELAS) + QString("const classes = %1, pids = %2; for (const w of janelas) if (w.normalWindow && !pids.includes(w.pid) && !classes.includes((\"\" + w.resourceClass).toLowerCase()) && !classes.includes((\"\" + w.desktopFileName).toLowerCase())) w.closeWindow();")
          .arg(lista(classes), lista(pids)), QString("cronos-%1-%2").arg(::getpid()).arg(++m_vez));
}

bool Kwin::combina(const Estado &e, const QStringList &classes) { return (!e.classe.isEmpty() && classes.contains(e.classe)) || (!e.arquivo.isEmpty() && classes.contains(e.arquivo)); }

bool Kwin::tem(const QList<qint64> &pids, const QStringList &classes) const
{
    return std::any_of(m_janelas.cbegin(), m_janelas.cend(), [&](const Estado &e) { return pids.contains(e.pid) || combina(e, classes); });
}

QList<qint64> Kwin::donosDe(const QStringList &classes) const
{
    QList<qint64> l;
    for (const Estado &e : m_janelas) if (e.pid > 0 && combina(e, classes)) l << e.pid;
    return l;
}

void Kwin::mouseSemAceleracao(const QString &nome)
{
    if (!m_pronto) return;
    static constexpr const char *DISPOSITIVO = "org.kde.KWin.InputDevice";
    auto propriedade = [this](const QString &caminho, const QString &interface, const QString &qual) {
        const QDBusReply<QDBusVariant> r = m_barramento.call(QDBusMessage::createMethodCall(SERVICO, caminho, "org.freedesktop.DBus.Properties", "Get") << interface << qual, QDBus::Block, 1000);
        return r.isValid() ? r.value().variant() : QVariant();
    };
    for (const QString &d : propriedade("/org/kde/KWin/InputDevice", "org.kde.KWin.InputDeviceManager", "devicesSysNames").toStringList()) {
        const QString c = "/org/kde/KWin/InputDevice/" + d;
        if (propriedade(c, DISPOSITIVO, "name").toString() != nome) continue;
        // A aceleração do sistema em cima da nossa deixava o ponteiro rápido demais.
        m_barramento.call(QDBusMessage::createMethodCall(SERVICO, c, "org.freedesktop.DBus.Properties", "Set") << DISPOSITIVO << "pointerAccelerationProfileFlat" << QVariant::fromValue(QDBusVariant(true)), QDBus::NoBlock);
        m_barramento.call(QDBusMessage::createMethodCall(SERVICO, c, "org.freedesktop.DBus.Properties", "Set") << DISPOSITIVO << "pointerAcceleration" << QVariant::fromValue(QDBusVariant(0.0)), QDBus::NoBlock);
    }
}
