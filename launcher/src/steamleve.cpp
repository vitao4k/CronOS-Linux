#include "steamleve.h"
#include "processos.h"
#include <QDateTime>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QThreadPool>
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// Propriedades de uma unidade do systemd: a(sv).
struct Propriedade { QString nome; QDBusVariant valor; };
Q_DECLARE_METATYPE(Propriedade)
static QDBusArgument &operator<<(QDBusArgument &a, const Propriedade &p) { a.beginStructure(); a << p.nome << p.valor; a.endStructure(); return a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Propriedade &p) { a.beginStructure(); a >> p.nome >> p.valor; a.endStructure(); return a; }
struct Auxiliar { QString nome; QList<Propriedade> propriedades; };
Q_DECLARE_METATYPE(Auxiliar)
static QDBusArgument &operator<<(QDBusArgument &a, const Auxiliar &x) { a.beginStructure(); a << x.nome << x.propriedades; a.endStructure(); return a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Auxiliar &x) { a.beginStructure(); a >> x.nome >> x.propriedades; a.endStructure(); return a; }

static constexpr qint64 MB = 1024 * 1024;

static QByteArray ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

SteamLeve::SteamLeve(const QString &estado, const QString &raiz, QObject *pai)
    : QObject(pai), m_raiz(raiz), m_arquivo(estado + "/steam-leve.json"), m_agrupar(&SteamLeve::agruparNoSystemd)
{
    m_medida = QJsonDocument::fromJson(ler(m_arquivo)).object().toVariantMap();
    m_relogio.setSingleShot(true);
    connect(&m_relogio, &QTimer::timeout, this, &SteamLeve::passo);
}

SteamLeve::~SteamLeve() { QThreadPool::globalInstance()->waitForDone(3000); }

void SteamLeve::definir(const QString &e)
{
    if (m_estado == e) return;
    m_estado = e;
    emit mudou();
}

void SteamLeve::guardar()
{
    QDir().mkpath(QFileInfo(m_arquivo).path());
    QSaveFile f(m_arquivo);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject::fromVariantMap(m_medida)).toJson()); f.commit(); }
}

void SteamLeve::situacao(qint64 steam, bool fundo)
{
    if (steam == m_steam && fundo == m_fundo) return;
    if (steam != m_steam) { m_menor = 0; m_voltou = -1; m_pausa = m_falhas = 0; }
    m_steam = steam;
    m_fundo = fundo;
    if (!steam || !fundo) { m_relogio.stop(); definir("parado"); return; }
    // Um tempo para a Steam terminar o que estava fazendo: recolher o que está em uso só a deixaria lenta.
    if (!m_relogio.isActive()) m_relogio.start(m_espera);
}

QStringList SteamLeve::separado(const QStringList &comando, const QString &nome)
{
    static const QString programa = QStandardPaths::findExecutable("systemd-run");
    const QString pasta = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (programa.isEmpty() || pasta.isEmpty() || !QFileInfo::exists(pasta + "/systemd/private") || !QFileInfo::exists(pasta + "/bus")) return comando;
    return QStringList{programa, "--user", "--scope", "--quiet", "--collect", "--unit=" + nome + '-' + QString::number(QDateTime::currentMSecsSinceEpoch()), "--"} + comando;
}

QList<qint64> SteamLeve::estranhos(const QList<qint64> &doGrupo, qint64 steam, QList<qint64> *jogos)
{
    QSet<qint64> dela;
    for (qint64 p : Processos::arvore(steam)) dela.insert(p);
    for (quint32 app : Processos::jogosSteam()) for (qint64 p : Processos::arvore(Processos::jogoSteam(app))) { dela.remove(p); if (doGrupo.contains(p)) *jogos << p; }
    QList<qint64> l;
    for (qint64 p : doGrupo) {
        if (dela.contains(p) || jogos->contains(p)) continue;
        // Os roteiros que abrem a Steam ficam acima dela na árvore: steam.sh, srt-logger...
        const QByteArray n = Processos::nome(p);
        if (n.startsWith("steam") || n.startsWith("srt-") || n.isEmpty()) continue;
        l << p;
    }
    return l;
}

QList<qint64> SteamLeve::processosDe(const QString &grupo)
{
    QList<qint64> l;
    for (const QByteArray &x : ler(grupo + "/cgroup.procs").split('\n')) if (const qint64 p = x.toLongLong()) l << p;
    for (const QString &d : QDir(grupo).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) l += processosDe(grupo + '/' + d);
    return l;
}

QString SteamLeve::grupoDe(const QString &cgroup)
{
    for (const QString &l : cgroup.split('\n')) if (l.startsWith("0::/")) return l.mid(3).trimmed();
    return {};
}

SteamLeve::Uso SteamLeve::lerUso(const QString &grupo)
{
    Uso u;
    u.total = ler(grupo + "/memory.current").trimmed().toLongLong(&u.ok);
    u.naSwap = ler(grupo + "/memory.swap.current").trimmed().toLongLong();
    for (const QByteArray &l : ler(grupo + "/memory.stat").split('\n')) {
        if (l.startsWith("anon ")) u.anonima = l.mid(5).toLongLong();
        else if (l.startsWith("workingset_refault_anon ")) u.voltou = l.mid(24).toLongLong();
    }
    return u;
}

bool SteamLeve::temSwap() const
{
    qint64 livre = 0;
    for (const QByteArray &l : ler(m_raiz + "/proc/swaps").split('\n').mid(1)) {
        const QList<QByteArray> c = l.simplified().split(' ');
        if (c.size() >= 4) livre += c[2].toLongLong() - c[3].toLongLong();
    }
    return livre > 64 * 1024;       // em KiB
}

double SteamLeve::compressao() const
{
    // mm_stat: tamanho original, tamanho compactado, memória ocupada de verdade...
    double original = 0, ocupa = 0;
    bool zram = false;
    for (const QByteArray &l : ler(m_raiz + "/proc/swaps").split('\n')) zram |= l.startsWith("/dev/zram");
    if (!zram) return 0;            // vai para o disco: não ocupa RAM
    for (const QString &d : QDir(m_raiz + "/sys/block").entryList({"zram*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QList<QByteArray> c = ler(m_raiz + "/sys/block/" + d + "/mm_stat").simplified().split(' ');
        if (c.size() >= 3) { original += c[0].toDouble(); ocupa += c[2].toDouble(); }
    }
    // Pouca coisa guardada não diz nada; um terço é o comum.
    return original > 32.0 * MB ? std::clamp(ocupa / original, 0.05, 1.0) : 0.35;
}

// Pede ao systemd do usuário um grupo novo com estes processos.
bool SteamLeve::agruparNoSystemd(const QList<qint64> &pids)
{
    static const bool registrado = [] { qDBusRegisterMetaType<Propriedade>(); qDBusRegisterMetaType<QList<Propriedade>>(); qDBusRegisterMetaType<Auxiliar>(); qDBusRegisterMetaType<QList<Auxiliar>>(); return true; }();
    Q_UNUSED(registrado);
    QList<uint> u;
    for (qint64 p : pids) u << uint(p);
    QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.systemd1", "/org/freedesktop/systemd1", "org.freedesktop.systemd1.Manager", "StartTransientUnit");
    const QList<Propriedade> props{{"PIDs", QDBusVariant(QVariant::fromValue(u))}, {"Description", QDBusVariant(QString("Jogo da Steam, separado pelo CronOS"))},
                                   {"MemoryAccounting", QDBusVariant(true)}, {"CollectMode", QDBusVariant(QString("inactive-or-failed"))}};
    m << QString("cronos-jogo-") + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".scope" << QString("fail") << QVariant::fromValue(props) << QVariant::fromValue(QList<Auxiliar>());
    return QDBusConnection::sessionBus().call(m, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage;
}

void SteamLeve::passo()
{
    if (!m_steam || !m_fundo || m_recolhendo) return;
    m_relogio.start(m_passo);
    if (m_pausa > 0) { --m_pausa; return; }
    if (!temSwap()) { definir("semSwap"); return; }
    const QString grupo = grupoDe(QString::fromUtf8(ler(m_raiz + "/proc/" + QString::number(m_steam) + "/cgroup")));
    const QString pasta = m_raiz + "/sys/fs/cgroup" + grupo;
    const Uso u = lerUso(pasta);
    if (grupo.size() < 2 || !u.ok) { definir("semSuporte"); return; }
    QList<qint64> jogos;
    const QList<qint64> outros = estranhos(processosDe(pasta), m_steam, &jogos);
    if (!outros.isEmpty()) { definir("misturada"); return; }        // aberta junto com outros programas: vale da próxima vez que ela abrir
    if (!jogos.isEmpty()) {
        // O jogo nasceu no grupo da Steam (sem a nossa chamada nas opções dele): ganha um próprio, antes de qualquer coisa.
        if (++m_falhas > 3 || !m_agrupar(jogos)) { definir("misturada"); return; }
        m_relogio.start(std::min(2000, m_passo));
        return;
    }
    if (!QFileInfo(pasta + "/memory.reclaim").isWritable()) { definir("semSuporte"); return; }
    m_falhas = 0;
    definir("ativo");
    // Muita coisa voltou da swap desde a última vez: a Steam está usando essa memória. Insistir só gastaria processador.
    const qint64 pagina = ::sysconf(_SC_PAGESIZE);
    if (m_voltou >= 0 && (u.voltou - m_voltou) * pagina > 80 * MB) { m_voltou = u.voltou; m_pausa = 4; return; }
    m_voltou = u.voltou;
    if (m_menor > 0 && u.total < m_menor + 60 * MB) return;       // não cresceu
    recolher(pasta, u.total - 40 * MB);
}

void SteamLeve::recolher(const QString &grupo, qint64 bytes)
{
    if (bytes < 20 * MB) return;
    m_recolhendo = true;
    const Uso antes = lerUso(grupo);
    QThreadPool::globalInstance()->start([eu = QPointer<SteamLeve>(this), grupo, bytes, antes] {
        // Em pedaços, para não segurar o disco nem o processador. Para quando o kernel diz que o resto está em uso.
        const QByteArray arq = QFile::encodeName(grupo + "/memory.reclaim");
        bool escolhe = true;                     // núcleos antigos não aceitam dizer o que recolher
        int recusas = 0;
        for (qint64 feito = 0; feito < bytes && recusas < 2;) {
            const int f = ::open(arq.constData(), O_WRONLY | O_CLOEXEC);
            if (f < 0) break;
            const QByteArray p = QByteArray::number(32 * MB) + (escolhe ? " swappiness=200" : "");
            const ssize_t n = ::write(f, p.constData(), size_t(p.size()));
            const int erro = errno;
            ::close(f);
            if (n < 0 && erro == EINVAL && escolhe) { escolhe = false; continue; }
            if (n < 0 && erro != EAGAIN) break;
            if (n < 0) ++recusas; else recusas = 0;
            feito += 32 * MB;
            ::usleep(20000);
        }
        const Uso depois = lerUso(grupo);
        if (!eu) return;
        QMetaObject::invokeMethod(eu, [eu, antes, depois] {
            if (!eu) return;
            eu->m_recolhendo = false;
            eu->m_menor = depois.total;
            eu->m_voltou = depois.voltou;
            const qint64 guardado = depois.naSwap, ocupa = qint64(double(guardado) * eu->compressao());
            // O "antes" é tudo o que ele tem: o que está na RAM e o que já tinha ido.
            const qint64 tudo = std::max(antes.total + antes.naSwap, depois.total + depois.naSwap);
            eu->m_medida = {{"antes", tudo}, {"agora", depois.total}, {"guardado", guardado}, {"ocupa", ocupa}, {"ganho", std::max<qint64>(0, tudo - depois.total - ocupa)}, {"quando", QDateTime::currentMSecsSinceEpoch()}};
            eu->guardar();
            emit eu->mudou();
        }, Qt::QueuedConnection);
    });
}
