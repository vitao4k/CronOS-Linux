#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

// Enquanto a Steam fica em segundo plano, passa para a swap o que ela não está usando (quase tudo é o navegador interno dela).
// O kernel cobra a memória do grupo em que ela foi pedida, então quem decide é a abertura: a Steam que o launcher abre já nasce em
// um grupo só dela, e cada jogo, em outro. Só o grupo da Steam é recolhido, e só se não houver mais ninguém nele.
// O que ela precisar volta sozinho quando for usada.
class SteamLeve : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString estado READ estado NOTIFY mudou)       // parado | ativo | semSwap | misturada | semSuporte
    Q_PROPERTY(QVariantMap medida READ medida NOTIFY mudou)   // { antes, agora, guardado, ocupa, ganho, quando }: bytes; {} = ainda não houve
public:
    explicit SteamLeve(const QString &estado, const QString &raiz = {}, QObject *pai = nullptr);
    ~SteamLeve() override;
    QString estado() const { return m_estado; }
    QVariantMap medida() const { return m_medida; }

    // fundo: ninguém está olhando para ela (há um jogo, ou o launcher, na frente).
    void situacao(qint64 steam, bool fundo);          // steam: o processo dela, ou 0
    void passo();
    void definirTempos(int esperaMs, int passoMs) { m_espera = esperaMs; m_passo = passoMs; }

    // Comando dentro de um grupo próprio, se o systemd do usuário estiver disponível.
    static QStringList separado(const QStringList &comando, const QString &nome);
    // Processos do grupo que não são da Steam. jogos: os que são de um jogo aberto por ela.
    static QList<qint64> estranhos(const QList<qint64> &doGrupo, qint64 steam, QList<qint64> *jogos);
    static QString grupoDe(const QString &cgroup);                      // "0::/caminho" -> "/caminho"
    struct Uso { qint64 total = 0, anonima = 0, naSwap = 0, voltou = 0; bool ok = false; };
    static QList<qint64> processosDe(const QString &grupo);
    static Uso lerUso(const QString &grupo);
    double compressao() const;       // quanto da memória original a compactada ocupa, medido na zram; 1 = sem zram
    // Põe em um grupo próprio um jogo que nasceu no da Steam. Trocável nos testes.
    void definirAgrupar(std::function<bool(const QList<qint64> &)> f) { m_agrupar = std::move(f); }

signals:
    void mudou();

private:
    bool temSwap() const;
    void recolher(const QString &grupo, qint64 bytes);
    void definir(const QString &e);
    void guardar();
    static bool agruparNoSystemd(const QList<qint64> &pids);
    QString m_raiz, m_arquivo, m_estado = "parado";
    QVariantMap m_medida;
    QTimer m_relogio;
    std::function<bool(const QList<qint64> &)> m_agrupar;
    bool m_recolhendo = false, m_fundo = false;
    qint64 m_steam = 0;
    qint64 m_menor = 0, m_voltou = -1;
    int m_espera = 15000, m_passo = 30000, m_pausa = 0, m_falhas = 0;
};
