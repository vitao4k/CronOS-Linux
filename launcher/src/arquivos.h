#pragma once
#include <QObject>
#include <QVariantList>

// Navegação de pastas e identificação de executáveis para a tela "Adicionar".
class Arquivos : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    // filtro: "executavel" ou "imagem". Com tudo=true mostra todos os arquivos.
    Q_INVOKABLE QVariantList listar(const QString &pasta, const QString &filtro, bool tudo) const;
    Q_INVOKABLE QVariantList lugares() const;
    Q_INVOKABLE QString pai(const QString &caminho) const;
    Q_INVOKABLE QString pastaInicial() const;
    Q_INVOKABLE bool existe(const QString &caminho) const;
    // Devolve { valido, erro, tipo, execucao, semPermissao, nome }
    Q_INVOKABLE QVariantMap analisar(const QString &arquivo) const;
    // Dá permissão de execução só ao dono do arquivo.
    Q_INVOKABLE bool permitirExecucao(const QString &arquivo) const;

    static bool ehElf(const QString &arquivo);
    static QString nomeSugerido(const QString &arquivo);
};
