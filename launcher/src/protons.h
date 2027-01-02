#pragma once
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class Rede;

// Versões do Proton: as instaladas, e as que dá para baixar, das mesmas fontes que o ProtonPlus usa.
// Cada pacote vem direto do endereço de quem o publica, com a soma conferida quando ela existe.
class Protons : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
    Q_PROPERTY(QVariantList instalados READ instalados NOTIFY mudou)   // [{ id, nome, caminho, de: "voce" | "steam" | "sistema", bytes, proton }]
    Q_PROPERTY(QVariantList fontes READ fontes NOTIFY mudou)           // [{ id, nome, desc, proton }]
    Q_PROPERTY(QVariantMap baixa READ baixa NOTIFY andou)              // { fonte, tag, nome, fase: preparando | baixando | pausado | conferindo, pct, feito, total }
public:
    enum Tipo { GitHub, Forgejo, Actions };
    struct Fonte { QString id, nome, repo, desc; Tipo tipo = GitHub; bool proton = true; QStringList sem = {}; };
    struct Arquivo { QString nome, url, soma; qint64 bytes = 0; };       // soma: "sha256:...", "sha512:https://..." ou ""
    struct Versao { QString tag, nome, data; bool teste = false; Arquivo arquivo; qint64 execucao = 0; };

    // raiz: a pasta da Steam, ou vazio. bibliotecas: pastas steamapps/common.
    Protons(Rede *rede, const QString &cache, std::function<QString()> raiz, std::function<QStringList()> bibliotecas, QObject *pai = nullptr);
    ~Protons() override;

    int revisao() const { return m_revisao; }
    QVariantList instalados() const { return m_instalados; }
    QVariantList fontes() const;
    QVariantMap baixa() const { return m_baixa; }

    Q_INVOKABLE void atualizar();                                        // olha de novo o que está instalado
    Q_INVOKABLE void carregar(const QString &fonte, bool mais = false);  // a lista de versões; "mais" = as anteriores
    Q_INVOKABLE QVariantMap lista(const QString &fonte) const;           // { versoes: [...], carregando, erro, temMais }
    Q_INVOKABLE void instalar(const QString &fonte, const QString &tag);
    Q_INVOKABLE void cancelar();
    Q_INVOKABLE void remover(const QString &id);
    void pausar(bool sim);                                               // durante um jogo

    static const QList<Fonte> &todas();
    static QList<Versao> ler(const Fonte &f, const QByteArray &json, bool v3, bool *cheia = nullptr);
    static Arquivo escolher(const QJsonArray &arquivos, const Fonte &f, bool v3);
    static bool enderecoCerto(const Fonte &f, const QString &url);
    static bool processadorV3();
    // Abre o pacote ao lado do destino, confere e só então põe no lugar. Devolve o erro, ou "". nome: como ficou.
    static QString montar(const QString &pacote, const QString &destino, const Fonte &f, const QString &tag, QString *nome, const std::atomic_bool *parar = nullptr);
    static QString abrirPacote(const QString &pacote, const QString &destino);      // .tar.* ou .zip; nada sai do destino
    // Para tirar um Proton que a Steam instalou: com ela aberta, quem apaga é ela.
    void definirSteam(std::function<bool()> aberta, std::function<void(const QString &)> pedir) { m_steamAberta = std::move(aberta); m_pedirSteam = std::move(pedir); }
    void definirEndereco(std::function<QString(const QString &)> f) { m_trocar = std::move(f); }     // só nos testes

signals:
    void mudou();
    void andou();
    void avisou(const QString &texto, bool erro);

private:
    struct Lista { QList<Versao> l; int pagina = 0; bool carregando = false, temMais = true; QString erro; qint64 quando = 0; };
    const Fonte *fonte(const QString &id) const;
    void avisar() { ++m_revisao; emit mudou(); }
    void receber(const Fonte &f, int pagina, const QByteArray &corpo);
    void comecar(const Versao &v);
    void baixar();
    void conferir();
    void fim(const QString &erro);
    void medir();
    bool temInstalada(const Fonte &f, const Versao &v, QString *id = nullptr) const;
    QString pasta() const;
    static QString titulo(const Fonte &f, const Versao &v);

    Rede *m_rede;
    QNetworkAccessManager *m_net;
    QString m_cache, m_tmp;
    std::function<QString()> m_raiz;
    std::function<QStringList()> m_bibliotecas;
    std::function<bool()> m_steamAberta;
    std::function<void(const QString &)> m_pedirSteam;
    std::function<QString(const QString &)> m_trocar;
    QHash<QString, Lista> m_listas;
    QHash<QString, qint64> m_bytes;
    QVariantList m_instalados;
    QVariantMap m_baixa;
    Fonte m_fonte;
    Versao m_versao;
    QNetworkReply *m_resposta = nullptr;
    QFile m_arquivo;
    std::shared_ptr<std::atomic_bool> m_parar;
    int m_revisao = 0, m_falhas = 0;
    bool m_pausado = false;
};
