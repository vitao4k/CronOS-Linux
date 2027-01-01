#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>
#include <QHash>
#include <QVariantMap>
#include <functional>

class Steam;

// Abre um jogo ou aplicativo, acompanha enquanto ele existe e avisa quando termina.
// Só há uma sessão por vez, como em um console.
class Executor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString estado READ estado NOTIFY mudou)        // parado | abrindo | rodando | fechando
    Q_PROPERTY(bool ativo READ ativo NOTIFY mudou)
    Q_PROPERTY(QVariantMap atual READ atual NOTIFY mudou)
    Q_PROPERTY(QString atualId READ atualId NOTIFY mudou)
    Q_PROPERTY(QString preparo READ preparo NOTIFY preparoMudou)  // o que está acontecendo enquanto abre
public:
    struct Comando {
        QStringList partes;                 // programa e argumentos, sem shell
        QList<QPair<QString, QString>> ambiente;
        QString pasta, prefixo, erro;
        bool steam = false;
    };

    // Quem sabe abrir jogos de uma loja (Epic, GOG).
    class Loja {
    public:
        using Texto = std::function<void(const QString &)>;
        using Pronto = std::function<void(const QString &motivo)>;  // "" = pode abrir
        virtual ~Loja() = default;
        virtual Comando montarJogo(const QVariantMap &item, const Executor &executor) = 0;
        // Antes de abrir: baixar saves, preparar o Windows do jogo. Não trava a tela.
        virtual void preparar(const QVariantMap &item, const Executor &executor, Texto texto, Pronto pronto) = 0;
        virtual void cancelarPreparo() = 0;
    };
    static constexpr const char *MARCA = "CRONOS_SESSAO";
    static inline const QStringList LEVE{"-nofriendsui", "-cef-disable-gpu"};

    Executor(Steam *steam, const QProcessEnvironment &ambiente, const QString &dados, const QString &estado, QObject *pai = nullptr);
    ~Executor() override;

    QString estado() const;
    bool ativo() const { return m_estado != Parado; }
    QVariantMap atual() const { return m_atual; }
    QString atualId() const { return m_atual["id"].toString(); }
    QString preparo() const { return m_preparo; }
    qint64 inicioMs() const { return m_inicioMs; }

    // Preferências que valem para todo jogo que o launcher abre. Aos da Steam elas chegam por OpcoesSteam.
    struct Melhorias { bool gamemode = false; QString mangohud; };
    void definirMelhorias(std::function<Melhorias()> f) { m_melhorias = std::move(f); }
    static void melhorar(Comando &c, const Melhorias &m, bool temGamemode, bool temMangohud);
    // Variáveis a mais para um jogo específico (FSR 4).
    void definirExtras(std::function<QList<QPair<QString, QString>>(const QVariantMap &item)> f) { m_extras = std::move(f); }
    void definirBloqueio(std::function<QString(const QString &id)> f) { m_bloqueio = std::move(f); }   // por que não abrir agora
    void definirLoja(const QString &origem, Loja *l) { m_lojas.insert(origem, l); }
    void definirAntesDaSteam(Loja *l) { m_antesDaSteam = l; }        // o que fazer antes de pedir um jogo à Steam
    QProcessEnvironment ambiente() const { return m_ambiente; }
    QString arquivoRegistro(const QString &id) const;
    Q_INVOKABLE QVariantList pids() const;
    // Como rodar um programa de Windows no ambiente deste jogo: partes = o que vem antes do .exe.
    Comando proton(const QString &id, const QString &versao, const QString &loja = "none", const QString &umu = "umu-default") const;
    QString pastaWindows(const QString &id) const;  // onde fica o "drive_c" do jogo

    Comando montar(const QVariantMap &item) const;
    Q_INVOKABLE QStringList comando(const QVariantMap &item) const;  // para mostrar na tela
    Q_INVOKABLE QString abrir(const QVariantMap &item);              // devolve o erro, ou ""
    Q_INVOKABLE void fechar();
    Q_INVOKABLE int segundos() const;
    Q_INVOKABLE QVariantList versoesProton() const;
    Q_INVOKABLE bool temUmu() const;
    Q_INVOKABLE QString registro(const QString &id) const;           // fim do arquivo de registro
    Q_INVOKABLE bool temRegistro(const QString &id) const;
    // A Steam só está aberta porque um jogo pediu: pode fechar depois dele.
    bool steamNossa() const { return m_steamNossa; }
    Q_INVOKABLE void abrirSteam(const QString &url = {});  // sem acompanhar. Sem endereço: a janela principal dela
    Q_INVOKABLE void sairDoBigPicture();
    // A Steam em janela: o modo de jogo se anuncia como "gamescope", o mesmo nome do SteamOS, e ela abriria em tela cheia.
    static QProcessEnvironment ambienteDaSteam(QProcessEnvironment e);
    Q_INVOKABLE void fecharSteam();
    void adotar(const QVariantMap &item);  // jogo aberto por dentro da própria Steam
    void retomar();                     // continua acompanhando um jogo que já estava aberto

    static QProcessEnvironment limpar(QProcessEnvironment e);
    static void separarOpcoes(const QString &texto, QList<QPair<QString, QString>> &ambiente, QStringList &antes, QStringList &depois);

signals:
    void mudou();
    void preparoMudou();
    void jogoExterno(quint32 appid);
    void retomado();   // o jogo já estava na tela quando o launcher abriu
    // motivo: "" (normal) | "erro" | "saves" (conflito na nuvem) | "login" | "cancelado"
    void terminou(const QVariantMap &item, int segundos, const QString &motivo);

private:
    enum Estado { Parado, Abrindo, Rodando, Fechando };
    void verificar();
    void definir(Estado e);
    void finalizar(const QString &motivo);
    void gravarSessao() const;
    void definirPreparo(const QString &t);
    QList<qint64> processos() const;
    void iniciar(const Comando &c);
    bool ehSteam() const;

    Steam *m_steam;
    QProcessEnvironment m_ambiente;
    QString m_dados, m_pastaEstado, m_preparo, m_prefixo, m_erroInicio;
    QVariantMap m_atual;
    QByteArray m_marca;
    Estado m_estado = Parado;
    QProcess *m_processo = nullptr;
    QTimer m_verificacao, m_vigia;
    QElapsedTimer m_relogio, m_desdeAbertura, m_fechando;
    qint64 m_inicioMs = 0, m_segundosAntes = 0;
    int m_vazio = 0, m_codigo = 0;
    bool m_forcado = false;
    QHash<QString, Loja *> m_lojas;
    std::function<Melhorias()> m_melhorias;
    std::function<QList<QPair<QString, QString>>(const QVariantMap &)> m_extras;
    bool m_steamNossa = false;
    std::function<QString(const QString &)> m_bloqueio;
    Loja *m_preparando = nullptr, *m_antesDaSteam = nullptr;
};
