#include "instalar.h"
#include <QCoreApplication>
#include <QFile>

Instalar::Tipo Instalar::tipo(const QByteArray &osRelease, bool ostree)
{
    QStringList ids;
    for (const QByteArray &l : osRelease.split('\n'))
        if (l.startsWith("ID=") || l.startsWith("ID_LIKE="))
            ids += QString::fromUtf8(l.mid(l.indexOf('=') + 1)).remove('"').remove('\'').split(' ', Qt::SkipEmptyParts);
    if (ids.contains("fedora")) return ostree ? FedoraAtomico : Fedora;
    return ids.contains("arch") || ids.contains("cachyos") ? Arch : Outro;
}

QString Instalar::texto(Tipo t, const QString &arch, const QString &fedora)
{
    const auto tr = [](const char *s) { return QCoreApplication::translate("Instalar", s); };
    switch (t) {
    case Arch: return tr("Rode no terminal: sudo pacman -S --needed %1").arg(arch);
    case Fedora: return tr("Rode no terminal: sudo dnf install %1").arg(fedora);
    case FedoraAtomico: return tr("Rode no terminal: rpm-ostree install %1 e depois reinicie o computador. Se já instalou, só falta reiniciar.").arg(fedora);
    case Outro: break;
    }
    return tr("Instale pelo gerenciador de pacotes do seu sistema: %1").arg(arch);
}

Instalar::Tipo Instalar::daqui()
{
    QFile f("/etc/os-release");
    return tipo(f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(), QFile::exists("/run/ostree-booted"));
}

QString Instalar::aqui(const QString &arch, const QString &fedora) { return texto(daqui(), arch, fedora); }
