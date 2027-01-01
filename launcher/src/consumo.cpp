#include "consumo.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <algorithm>

Consumo::Consumo(const QString &proc, QObject *pai) : QObject(pai), m_proc(proc)
{
    m_relogio.setInterval(2000);
    connect(&m_relogio, &QTimer::timeout, this, &Consumo::medir);
}

void Consumo::observar(bool sim)
{
    if (sim == observando()) return;
    if (sim) { m_antes.clear(); m_total = 0; medir(); m_relogio.start(); }
    else { m_relogio.stop(); m_lista.clear(); m_antes.clear(); m_shaders = false; emit mudou(); }
    emit observandoMudou();
}

QString Consumo::programa(const QString &p)
{
    // O kernel corta os nomes em 15 letras.
    if (p.startsWith("fossilize")) return tr("Steam: preparando shaders");
    if (p.startsWith("steam") || p == "reaper" || p.startsWith("srt-") || p.startsWith("pressure-vessel") || p.startsWith("pv-")) return "Steam";
    if (p.startsWith("QtWebEngine") || p == "abrir-login") return tr("Janela de site");
    if (p.startsWith("firefox") || p == "Web Content" || p == "Isolated Web Co" || p == "WebExtensions" || p == "Privileged Cont" || p == "Isolated Servic") return "Firefox";
    if (p.startsWith("gamescope")) return "Gamescope";
    if (p.startsWith("plasmashell") || p.startsWith("kwin")) return "KDE Plasma";
    if (p == "wineserver" || p == "services.exe" || p == "winedevice.exe" || p == "explorer.exe" || p == "umu-run") return "Proton";
    if (p.startsWith("kworker") || p.startsWith("ksoftirqd") || p.startsWith("migration/") || p.startsWith("irq/") || p.startsWith("kswapd")) return tr("Kernel do Linux");
    return p;
}

void Consumo::medir()
{
    QFile s(m_proc + "/stat");
    if (!s.open(QIODevice::ReadOnly)) return;
    qint64 total = 0;
    // Os dois últimos campos (máquinas virtuais) já estão somados nos primeiros.
    const QList<QByteArray> campos = s.readLine().simplified().split(' ');
    for (int i = 1; i < campos.size() && i <= 8; ++i) total += campos[i].toLongLong();
    const qint64 passou = total - m_total, eu = QCoreApplication::applicationPid();
    QHash<qint64, qint64> agora;
    QHash<QString, qint64> soma;
    for (const QString &d : QDir(m_proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok;
        const qint64 pid = d.toLongLong(&ok);
        QFile f(m_proc + '/' + d + "/stat");
        if (!ok || !f.open(QIODevice::ReadOnly)) continue;
        const QByteArray t = f.readAll();
        const qsizetype a = t.indexOf('('), b = t.lastIndexOf(')');   // o nome pode ter espaços e parênteses
        if (a < 0 || b < a) continue;
        const QList<QByteArray> c = t.mid(b + 2).split(' ');
        const qint64 uso = c.value(11).toLongLong() + c.value(12).toLongLong();
        agora.insert(pid, uso);
        const auto antes = m_antes.constFind(pid);
        if (m_total && antes != m_antes.cend() && uso > *antes)
            soma[pid == eu ? tr("Este launcher") : programa(QString::fromUtf8(t.mid(a + 1, b - a - 1)))] += uso - *antes;
    }
    const bool primeira = m_total == 0;
    m_antes = agora;
    m_total = total;
    if (primeira || passou <= 0) return;
    QVariantList l;
    m_shaders = false;
    for (auto it = soma.cbegin(); it != soma.cend(); ++it) {
        const double uso = 100.0 * double(it.value()) / double(passou);
        if (it.key() == programa("fossilize") && uso >= 5) m_shaders = true;
        if (uso >= 0.5) l << QVariantMap{{"nome", it.key()}, {"uso", uso}};
    }
    std::sort(l.begin(), l.end(), [](const QVariant &x, const QVariant &y) { return x.toMap()["uso"].toDouble() > y.toMap()["uso"].toDouble(); });
    m_lista = l.mid(0, 5);
    emit mudou();
}
