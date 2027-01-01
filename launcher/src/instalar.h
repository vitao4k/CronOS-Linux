#pragma once
#include <QString>

// Como instalar um pacote no sistema em que o launcher está rodando.
namespace Instalar {
enum Tipo { Arch, Fedora, FedoraAtomico, Outro };
Tipo tipo(const QByteArray &osRelease, bool ostree);
// "Rode no terminal: ...". Os nomes mudam de uma distro para outra.
QString texto(Tipo t, const QString &arch, const QString &fedora);
Tipo daqui();
QString aqui(const QString &arch, const QString &fedora);
}
