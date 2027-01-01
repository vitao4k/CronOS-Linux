#pragma once
#include "biblioteca.h"
#include <QFile>
#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class Rede;

// Jogos do RecompLauncher (elripalda, GPL-3.0). A conta, os saves na nuvem e as atualizações continuam com ele:
// aqui só se lê a lista do que está instalado e se abre cada jogo pelo comando dele (--play), sem mostrar a janela.
class Recomp : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool instalado READ instalado NOTIFY mudou)
    Q_PROPERTY(QString usuario READ usuario NOTIFY mudou)       // "" = sem conta
    Q_PROPERTY(int total READ total NOTIFY mudou)
    // Um AppImage dele que ainda não pode abrir, porque o navegador baixa sem a permissão de executar. "" = nenhum.
    Q_PROPERTY(QString parado READ parado NOTIFY mudou)
    Q_PROPERTY(QVariantMap baixa READ baixa NOTIFY andou)      // { fase: procurando | baixando | conferindo, pct, versao }; {} = nada
public:
    explicit Recomp(const QString &casa, QObject *pai = nullptr);
    ~Recomp() override;
    // rede: para baixar. preferencia: onde fica anotado o arquivo que a pessoa escolheu.
    void definirRede(Rede *rede, const QString &preferencia) { m_rede = rede; m_preferencia = preferencia; atualizar(); }
    void definirEndereco(std::function<QString(const QString &)> f) { m_trocar = std::move(f); }     // só nos testes
    QString parado() const { return m_parado; }
    QVariantMap baixa() const { return m_baixa; }
    // Passa a usar este arquivo, de qualquer pasta, e dá a ele a permissão de executar. Devolve o erro, ou "".
    Q_INVOKABLE QString usar(const QString &arquivo);
    // A versão mais nova, do GitHub de quem o faz, com a soma conferida. Responde por baixou().
    Q_INVOKABLE void baixar();
    Q_INVOKABLE void cancelar();
    struct Pacote { QString versao, nome, url, soma; qint64 bytes = 0; };
    static Pacote escolher(const QByteArray &json);
    bool instalado() const { return !m_programa.isEmpty(); }
    QString usuario() const { return m_usuario; }
    int total() const { return int(m_itens.size()); }
    const QList<Item> &itens() const { return m_itens; }
    Q_INVOKABLE QString programa() const { return m_programa; }
    QString pasta() const { return m_pasta; }
    // Pede algo à janela dele, aberta ou não: install/<id>, uninstall/<id> ou game/<id>. Ele sempre pergunta antes de fazer.
    Q_INVOKABLE QStringList comando(const QString &pedido = {}) const { QStringList c{m_programa}; if (!pedido.isEmpty()) c << "recomplauncher://" + pedido; return c; }
    Q_INVOKABLE void atualizar();
    static QString achar(const QString &casa, QString *parado = nullptr);
    // Catálogo que o launcher baixou: completa o que falta na lista dele (nome do jogo, capa).
    // paginas: o que foi lido da página de cada jogo, para os que nem o catálogo tem.
    void definirCatalogo(const QString &arquivo, const QString &paginas = {}) { m_nosso = arquivo; m_paginas = paginas; atualizar(); }
    QStringList semFicha() const { return m_semFicha; }

    struct Ficha { QString jogo, projeto, capa, heroi, versao, versaoLinux; };
    // A mesma regra que ele usa: a versão que a lista dele aprovou é outra, e mais nova que a instalada.
    static bool temVersaoNova(const QJsonObject &instalado, const Ficha &ficha, const QString &pasta);
    static QJsonArray jogosDoCatalogo(const QByteArray &json);
    static QHash<QString, Ficha> lerFichas(const QByteArray &json);
    static Ficha lerPagina(const QString &html, const QString &id);
    // Pelo código e, se não houver, pelo nome do projeto: quem adiciona um jogo à mão ganha um código diferente.
    static Ficha fichaDe(const QHash<QString, Ficha> &fichas, const QString &id, const QString &nome);

signals:
    void mudou();
    void andou();
    void baixou(bool ok, const QString &texto);

private:
    void receber();
    void fim(const QString &erro);
    Rede *m_rede = nullptr;
    QNetworkAccessManager *m_net = nullptr;
    QNetworkReply *m_resposta = nullptr;
    std::function<QString(const QString &)> m_trocar;
    Pacote m_pacote;
    QFile m_arquivo;
    QVariantMap m_baixa;
    QString m_preferencia, m_parado;
    QString m_casa, m_pasta, m_programa, m_usuario, m_nosso, m_paginas;
    QStringList m_semFicha;
    struct Lido { QDateTime quando; QHash<QString, Ficha> fichas; };
    QHash<QString, Lido> m_catalogos;       // são grandes: só lê de novo se mudarem
    const QHash<QString, Ficha> &catalogo(const QString &arquivo);
    QList<Item> m_itens;
    QFileSystemWatcher m_vigia, m_chegada;       // m_chegada: onde o AppImage costuma aparecer, enquanto não há um
    QTimer m_espera, m_procura;
};
