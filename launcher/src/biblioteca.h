#pragma once
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QVariantList>
#include <functional>

class Steam;

struct Item {
    QString id, nome;
    QString categoria = "jogo";     // jogo | app
    QString origem = "executavel";  // steam | epic | gog | recomp | executavel
    QString execucao = "nativo";    // nativo | proton
    QString arquivo, argumentos, capa, tema, descricao;
    QString versaoProton;  // vazio = automática
    qint64 adicionadoEm = 0, ultimoUso = 0;
    int segundos = 0;
    bool favorito = false;
    QString heroi;         // arte larga do fundo
    QString projeto;       // no RecompLauncher, o nome de quem refez o jogo ("Longshot"), e não o do jogo
    QString nomeOriginal;  // antes do nome que a pessoa deu, em jogos que não são salvos aqui
    qint64 arteBuscada = 0;  // quando a busca automática de capas terminou
    // Só para jogos lidos da Steam, Epic e GOG (não são gravados no arquivo)
    quint32 appid = 0;
    QVariantMap loja;      // dados da Epic ou da GOG
    bool atualizar = false;  // há uma versão mais nova

    QJsonObject paraJson() const;
    static Item deJson(const QJsonObject &o);
};

// Guarda jogos e aplicativos em ~/.local/share/cronos/biblioteca.json
class Biblioteca : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
    Q_PROPERTY(QString erro READ erro NOTIFY mudou)
public:
    explicit Biblioteca(const QString &pasta, Steam *steam = nullptr, QObject *pai = nullptr);

    // Ignora acentos e maiúsculas: "acao" encontra "Ação".
    static QString normal(const QString &t);
    // O nome combina com o que foi digitado, mesmo com pontuação, acentos ou ordem diferentes?
    static bool combina(const QString &nome, const QString &busca);

    int revisao() const { return m_revisao; }
    Q_INVOKABLE QVariantMap desatualizados() const;       // id -> nome
    QString erro() const { return m_erro; }

    Q_INVOKABLE QVariantList recentes(int limite) const;
    Q_INVOKABLE QVariantList jogos(const QString &filtro, const QString &busca) const;
    // Só os aplicativos que o usuário adicionou.
    QVariantList apps() const;
    Q_INVOKABLE QString arteDe(const QString &nome, const QString &capa, const QString &heroi = {}) const;
    Q_INVOKABLE QVariantMap item(const QString &id) const;
    // Cria (sem id) ou edita (com id). Devolve o id, ou "" se não conseguiu salvar.
    Q_INVOKABLE QString salvar(const QVariantMap &dados);
    Q_INVOKABLE bool remover(const QString &id);
    Q_INVOKABLE bool alternarFavorito(const QString &id);
    // Busca automática de capas: jogos do usuário em que ainda falta alguma arte.
    QStringList semArte() const;
    void definirArte(const QString &id, const QString &nome, const QString &capa, const QString &heroi, bool concluida);
    Q_INVOKABLE bool jaAbriu(const QString &id) const;      // pelo launcher, e não por outro programa
    void esquecerBuscasDeArte();
    // Jogos instalados da Epic e da GOG entram aqui, vindos de fora.
    void definirLojas(std::function<QList<Item>()> f) { m_lojas = std::move(f); }
    void alterado();
    // Ajustes de um jogo que não é salvo aqui (Steam, Epic, GOG, RecompLauncher): favorito, argumentos, Proton, e também
    // nome, capa e heroi, que mudam só o que aparece no launcher ("" = o original).
    Q_INVOKABLE bool ajustar(const QString &id, const QVariantMap &dados);
    // Chamado quando um jogo abre (segundos = 0) e quando termina.
    bool registrarUso(const QString &id, qint64 inicioMs, int segundos);

signals:
    void mudou();
    void salvou();   // o usuário adicionou ou editou um item

private:
    void carregar();
    bool gravar();
    int indice(const QString &id) const;
    QList<Item> todos() const;         // salvos + Steam
    QVariantMap paraMapa(const Item &i) const;

    QString m_arquivo, m_erro;
    QList<Item> m_itens;
    Steam *m_steam = nullptr;
    struct Externo { bool favorito = false; qint64 ultimoUso = 0; int segundos = 0; QString argumentos, versaoProton, nome, capa, heroi; };
    QHash<QString, Externo> m_externos;  // o que o usuário marcou em jogos da Steam
    int m_revisao = 0;
    std::function<QList<Item>()> m_lojas;
};
