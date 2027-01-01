#pragma once
#include <QObject>
#include <QProcessEnvironment>
#include <QSize>
#include <QTimer>
#include <QVariantList>
#include <functional>

// Resolução em que o PC manda a imagem para o monitor. Lista só o que o monitor diz que aceita.
// Quem troca é o próprio ambiente: kscreen no KDE, xrandr no X11. No modo de jogo, o Gamescope só muda ao abrir a sessão de novo.
class Telas : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString monitor READ monitor NOTIFY mudou)             // "Samsung LF27", ou o nome da saída
    Q_PROPERTY(QString nativa READ nativa NOTIFY mudou)               // "2560x1440"
    Q_PROPERTY(QString proporcao READ proporcao NOTIFY mudou)         // do monitor
    Q_PROPERTY(QString atual READ atual NOTIFY mudou)                 // "1920x1080"
    Q_PROPERTY(double taxa READ taxa NOTIFY mudou)
    Q_PROPERTY(bool automatica READ automatica NOTIFY mudou)
    Q_PROPERTY(bool podeMudar READ podeMudar NOTIFY mudou)
    Q_PROPERTY(bool naProxima READ naProxima CONSTANT)                // só vale quando a sessão abrir de novo
    Q_PROPERTY(QVariantList resolucoes READ resolucoes NOTIFY mudou)  // [{ res, proporcao, nativa }]
    Q_PROPERTY(QVariantList taxas READ taxas NOTIFY mudou)            // da resolução atual
    Q_PROPERTY(int faltam READ faltam NOTIFY contagem)                // segundos para confirmar; 0 = nada pendente
public:
    static constexpr int PRAZO = 15;
    struct Modo { QString id; QSize tamanho; double hz = 0; bool preferido = false; };
    struct Tela { QString saida, nome, modo; QList<Modo> modos; bool principal = false; };

    Telas(const QProcessEnvironment &ambiente, bool gamescope, const QString &configuracao, QObject *pai = nullptr);
    ~Telas() override;
    void definirSaida(std::function<QString()> f) { m_qual = std::move(f); }      // a saída em que o launcher está
    void definirSys(const QString &p) { m_sys = p; }

    QString monitor() const { return m_tela.nome; }
    QString nativa() const { return texto(nativo().tamanho); }
    QString proporcao() const { return proporcaoDe(nativo().tamanho); }
    QString atual() const { return texto(modo().tamanho); }
    double taxa() const { return modo().hz; }
    bool automatica() const;
    bool podeMudar() const { return m_como != Nada && m_tela.modos.size() > 1; }
    bool naProxima() const { return m_gamescope; }
    QVariantList resolucoes() const;
    QVariantList taxas() const;
    int faltam() const { return m_faltam; }

    Q_INVOKABLE void atualizar();
    Q_INVOKABLE void usar(const QString &resolucao, double hz = 0);   // "" = automática; hz 0 = a maior que ela aceita
    Q_INVOKABLE void confirmar();
    Q_INVOKABLE void desfazer();

    static QString texto(QSize s) { return s.isEmpty() ? QString() : QString("%1x%2").arg(s.width()).arg(s.height()); }
    static QString proporcaoDe(QSize s);
    static QList<Tela> lerKscreen(const QByteArray &json);
    static QList<Tela> lerXrandr(const QString &texto);
    static QList<Tela> lerSys(const QString &pasta);
    static QString nomeNoEdid(const QByteArray &edid);
    static const Modo *escolher(const Tela &t, const QString &resolucao, double hz);

signals:
    void mudou();
    void contagem();
    void avisou(const QString &texto, bool erro);

private:
    enum Como { Nada, Kscreen, Xrandr, Sessao };
    Modo modo() const;
    Modo nativo() const;
    bool aplicar(const QString &modo);
    void rodar(const QStringList &c, std::function<void(bool, QByteArray)> pronto);
    void receber(const QList<Tela> &l);
    QProcessEnvironment m_ambiente;
    bool m_gamescope;
    QString m_arquivo, m_sys = "/sys/class/drm", m_antes;
    Como m_como = Nada;
    Tela m_tela;
    std::function<QString()> m_qual;
    QTimer m_prazo;
    int m_faltam = 0;
};
