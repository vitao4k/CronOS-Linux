#pragma once
#include <QHash>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QUrl>
#include <functional>

// Acesso à internet: só HTTPS, com limite de tempo e de tamanho.
// Endereços e respostas nunca vão para o registro, porque podem conter códigos de acesso.
class Rede : public QObject {
    Q_OBJECT
public:
    struct Resposta {
        int status = 0;
        QByteArray corpo;
        bool ok() const { return status >= 200 && status < 300; }
        bool semInternet() const { return status == 0; }
        QJsonDocument json() const { return QJsonDocument::fromJson(corpo); }
    };
    using Retorno = std::function<void(const Resposta &)>;

    explicit Rede(QObject *pai = nullptr);
    // dono: se ele for destruído antes, o retorno não é chamado. token: vai no cabeçalho, nunca no endereço.
    void obter(const QUrl &url, QObject *dono, Retorno r, const QString &token = {}, const QHash<QByteArray, QByteArray> &cabecalhos = {});

private:
    QNetworkAccessManager m_rede;
};

// Capas vindas da internet, guardadas em disco. A interface pede o que está na tela.
class Imagens : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
public:
    Imagens(Rede *rede, const QString &pasta, QObject *pai = nullptr);
    int revisao() const { return m_revisao; }
    // Caminho local, ou "" enquanto baixa.
    Q_INVOKABLE QString pedir(const QString &url);
    // Texto para image://arte/...; igual ao da biblioteca, mas a partir de endereços.
    Q_INVOKABLE QString arte(const QString &nome, const QString &capa, const QString &heroi = {});
    Q_INVOKABLE bool pronta(const QString &url) const;
    // Várias opções para a mesma capa, da melhor para a pior: mostra a primeira que existir e, se uma falhar, tenta a seguinte.
    Q_INVOKABLE QString arteDe(const QString &nome, const QStringList &urls);
    Q_INVOKABLE bool algumaPronta(const QStringList &urls) const;
    QString pedirUma(const QStringList &urls);
    // Baixa para um lugar definitivo (capas escolhidas). retorno: caminho final com a extensão certa, ou "".
    void salvar(const QString &url, const QString &destinoSemExtensao, QObject *dono, std::function<void(const QString &)> retorno);
    static QString extensao(const QByteArray &dados);  // jpg, png, webp, gif ou "" se não for imagem

signals:
    void mudou();

private:
    QString caminho(const QString &url) const;
    void proxima();
    void avisar();
    void limpar();
    Rede *m_rede;
    QString m_pasta;
    QQueue<QString> m_fila;
    QHash<QString, bool> m_vistos;  // na fila ou baixando
    QHash<QString, int> m_tentativas;
    QSet<QString> m_falhas;         // desistiu nesta execução
    int m_ativos = 0, m_revisao = 0;
    bool m_avisando = false;
};
