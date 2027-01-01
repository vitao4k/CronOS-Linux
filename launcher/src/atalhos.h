#pragma once
#include <QList>
#include <QString>
#include <QStringList>

// Programas instalados, encontrados pelos arquivos .desktop (inclui Flatpak).
class Atalhos {
public:
    struct Atalho {
        QStringList comando;
        QString icone, id, nome, descricao, categorias, janela;
        bool escondido = false, terminal = false;
        bool valido() const { return !comando.isEmpty(); }
    };
    // ids: nomes de .desktop sem extensão; programas: executáveis no PATH, usados se não houver .desktop
    static Atalho achar(const QStringList &ids, const QStringList &programas, const QStringList &pastas = pastasPadrao());
    static QStringList pastasPadrao();
    // Tudo o que o menu de aplicativos do sistema mostraria, em ordem alfabética.
    static QList<Atalho> todos(const QStringList &pastas = pastasPadrao(), const QString &idioma = QStringLiteral("pt_BR"));
    static Atalho ler(const QString &arquivo, const QString &idioma = QStringLiteral("pt_BR"));
};
