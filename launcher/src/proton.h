#pragma once
#include <QString>
#include <QStringList>
#include <QVariantList>

// Encontra as versões do Proton instaladas no computador.
class Proton {
public:
    struct Versao {
        QString id;       // nome da pasta; é o que fica salvo em cada jogo
        QString nome;     // nome mostrado
        QString caminho;
    };
    // raizes: pastas da Steam; bibliotecas: pastas "steamapps/common"
    static QList<Versao> versoes(const QStringList &raizes, const QStringList &bibliotecas,
                                 const QStringList &sistema = {"/usr/share/steam/compatibilitytools.d", "/usr/local/share/steam/compatibilitytools.d"});
    // Escolha automática: CachyOS, depois GE, depois o Proton da Valve mais novo.
    // Onde ficam os que a pessoa instala. Sem a Steam, é a mesma pasta que ela usaria: o umu também procura lá.
    static QString pasta(const QString &raizSteam);
    static Versao escolher(const QList<Versao> &v, const QString &id);
};
