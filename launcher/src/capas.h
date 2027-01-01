#pragma once
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <functional>

class Biblioteca;
class Imagens;
class Rede;

// Encontra capas e artes largas para os jogos adicionados pelo usuário.
// Com uma chave do SteamGridDB, usa o acervo dele; sem chave, usa as artes públicas da loja Steam.
class Capas : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool temChave READ temChave NOTIFY mudou)
    Q_PROPERTY(bool ocupado READ ocupado NOTIFY mudou)
    Q_PROPERTY(QVariantList resultados READ resultados NOTIFY mudou)  // [{ miniatura, url, fonte, jogo }]
    Q_PROPERTY(QString aviso READ aviso NOTIFY mudou)
public:
    struct Achado { QString nome; int id = 0; };

    Capas(Rede *rede, Imagens *imagens, Biblioteca *biblioteca, const QString &dados, QObject *pai = nullptr);

    bool temChave() const { return !m_chave.isEmpty(); }
    bool ocupado() const { return m_pendentes > 0; }
    QVariantList resultados() const { return m_resultados; }
    QString aviso() const { return m_aviso; }

    // Tela de escolha. tipo: capa (em pé) | heroi (deitada)
    Q_INVOKABLE void procurar(const QString &nome, const QString &tipo);
    Q_INVOKABLE void baixar(const QString &url, const QString &tipo);
    Q_INVOKABLE void conferirChave(const QString &chave);  // responde em chaveConferida
    Q_INVOKABLE void removerChave();
    // Preenche o que falta nos jogos do usuário, sem trocar nada que ele tenha escolhido.
    void completar();

    // 0 a 1: quanto dois nomes de jogo se parecem.
    static double semelhanca(const QString &a, const QString &b);
    static Achado melhor(const QList<Achado> &l, const QString &nome, double minimo);

signals:
    void mudou();
    void baixada(const QString &tipo, const QString &arquivo);  // arquivo vazio = falhou
    void chaveConferida(bool ok, const QString &texto);

private:
    using Lista = std::function<void(const QVariantList &, bool falhaDeRede)>;
    void doSteamGridDB(const QString &nome, const QString &tipo, bool escolher, Lista pronto);
    void daSteam(const QString &nome, const QString &tipo, bool escolher, Lista pronto);
    void artesDaSteam(const QList<Achado> &jogos, const QString &tipo, Lista pronto);
    void proximo();
    void procurarUma(const QString &nome, const QString &tipo, std::function<void(const QString &url, bool falhaDeRede)> pronto);

    Rede *m_rede;
    Imagens *m_imagens;
    Biblioteca *m_biblioteca;
    QString m_dados, m_chave, m_aviso;
    QVariantList m_resultados;
    int m_pendentes = 0, m_busca = 0;
    QStringList m_fila;
    bool m_completando = false;
};
