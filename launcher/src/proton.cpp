#include "proton.h"
#include "vdf.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

static int prioridade(const QString &n)
{
    if (n.contains("cachyos", Qt::CaseInsensitive)) return 0;
    if (n.contains("GE-Proton", Qt::CaseInsensitive) || n.contains("Proton-GE", Qt::CaseInsensitive)) return 1;
    if (n.contains("Hotfix", Qt::CaseInsensitive) || n.contains("Next", Qt::CaseInsensitive)) return 5;
    if (n.contains("Experimental", Qt::CaseInsensitive)) return 2;
    return n.startsWith("Proton", Qt::CaseInsensitive) ? 3 : 4;
}

// Compara os números pelo valor: GE-Proton10-28 é mais nova que GE-Proton10-9.
static bool maisNova(const QString &a, const QString &b)
{
    static const QRegularExpression num("\\d+");
    auto ia = num.globalMatch(a), ib = num.globalMatch(b);
    while (ia.hasNext() && ib.hasNext()) {
        const qlonglong x = ia.next().captured().toLongLong(), y = ib.next().captured().toLongLong();
        if (x != y) return x > y;
    }
    return ia.hasNext() != ib.hasNext() ? ia.hasNext() : a > b;
}

static QString &padrao() { static QString p; return p; }
void Proton::definirPadrao(const QString &id) { padrao() = id; }

QList<Proton::Versao> Proton::versoes(const QStringList &raizes, const QStringList &bibliotecas, const QStringList &sistema)
{
    QStringList pastas = sistema;
    for (const QString &r : raizes) pastas << pasta(r);
    pastas << bibliotecas;

    QList<Versao> l;
    QStringList vistos;
    for (const QString &p : std::as_const(pastas)) {
        const auto itens = QDir(p).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &f : itens) {
            const QString real = f.canonicalFilePath();
            // Um Proton de verdade tem o script "proton" e o manifesto que o umu exige.
            if (vistos.contains(real) || !QFileInfo(real + "/proton").isFile() || !QFileInfo::exists(real + "/toolmanifest.vdf")) continue;
            vistos << real;
            Versao v{f.fileName(), f.fileName(), real};
            const QVariantMap ferramentas = Vdf::ler(real + "/compatibilitytool.vdf")["compatibilitytools"].toMap()["compat_tools"].toMap();
            if (!ferramentas.isEmpty()) {
                const QString n = ferramentas.first().toMap()["display_name"].toString();
                if (!n.isEmpty()) v.nome = n;
            }
            l.append(v);
        }
    }
    std::stable_sort(l.begin(), l.end(), [](const Versao &a, const Versao &b) {
        const int pa = prioridade(a.id), pb = prioridade(b.id);
        return pa != pb ? pa < pb : maisNova(a.id, b.id);
    });
    if (!padrao().isEmpty()) std::stable_partition(l.begin(), l.end(), [](const Versao &v) { return v.id == padrao(); });
    return l;
}

QString Proton::pasta(const QString &raizSteam)
{
    return (raizSteam.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Steam" : raizSteam) + "/compatibilitytools.d";
}

Proton::Versao Proton::escolher(const QList<Versao> &v, const QString &id)
{
    for (const Versao &x : v)
        if (!id.isEmpty() && x.id == id) return x;
    return v.isEmpty() ? Versao() : v.first();
}
