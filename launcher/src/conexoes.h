#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QDBusMessage>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <functional>

// Wi-Fi e cabo, pelo NetworkManager. A senha vai por D-Bus: nunca aparece na lista de processos nem em registro.
class RedeLocal : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool disponivel READ disponivel NOTIFY mudou)
    Q_PROPERTY(bool temWifi READ temWifi NOTIFY mudou)
    Q_PROPERTY(bool wifiLigado READ wifiLigado NOTIFY mudou)
    Q_PROPERTY(bool procurando READ procurando NOTIFY mudou)
    Q_PROPERTY(QString conectando READ conectando NOTIFY mudou)
    Q_PROPERTY(QString cabo READ cabo NOTIFY mudou)            // nome da conexão por cabo, ou ""
    Q_PROPERTY(QVariantList redes READ redes NOTIFY mudou)     // [{ nome, sinal, protegida, conectada, salva, caminho, empresa }]
public:
    explicit RedeLocal(QObject *pai = nullptr);
    bool disponivel() const { return m_disponivel; }
    bool temWifi() const { return !m_wifi.isEmpty(); }
    bool wifiLigado() const { return m_ligado; }
    bool procurando() const { return m_procurando; }
    QString conectando() const { return m_conectando; }
    QString cabo() const { return m_cabo; }
    QVariantList redes() const { return m_redes; }

    Q_INVOKABLE void atualizar(bool procurar = false);
    Q_INVOKABLE void conectar(const QVariantMap &rede, const QString &senha = {});
    Q_INVOKABLE void desconectar();
    Q_INVOKABLE void esquecer(const QString &nome);
    Q_INVOKABLE void ligarWifi(bool sim);

    static QStringList campos(const QString &linha);   // linha do nmcli -t, com ":" escapado
    static QVariantList lerRedes(const QByteArray &lista, const QStringList &salvas);

signals:
    void mudou();
    void terminou(const QString &rede, bool ok, const QString &texto);

private:
    void rodar(const QStringList &args, std::function<void(int, const QByteArray &, const QByteArray &)> pronto = {});
    void acompanhar(const QString &nome, const QDBusObjectPath &ativa, const QDBusObjectPath &conexao, int vezes);
    void acabar(const QString &nome, bool ok, const QString &texto);
    bool m_disponivel = false, m_ligado = false, m_procurando = false;
    QString m_wifi, m_conectando, m_cabo;
    QStringList m_salvas;
    QVariantList m_redes;
};

// Pareamento sem PIN: controles, fones e a maioria dos teclados.
class AgenteBluetooth : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
public:
    explicit AgenteBluetooth(QObject *pai) : QDBusAbstractAdaptor(pai) {}
    QString esperado;   // só aceita o aparelho que o usuário escolheu
public slots:
    void Release() {}
    void Cancel() {}
    void RequestAuthorization(const QDBusObjectPath &d, const QDBusMessage &m) { conferir(d, m); }
    void AuthorizeService(const QDBusObjectPath &d, const QString &, const QDBusMessage &m) { conferir(d, m); }
    void RequestConfirmation(const QDBusObjectPath &d, uint, const QDBusMessage &m) { conferir(d, m); }
private:
    void conferir(const QDBusObjectPath &d, const QDBusMessage &m);
};

class Bluetooth : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool disponivel READ disponivel NOTIFY mudou)
    Q_PROPERTY(bool ligado READ ligado NOTIFY mudou)
    Q_PROPERTY(bool procurando READ procurando NOTIFY mudou)
    Q_PROPERTY(QString ocupado READ ocupado NOTIFY mudou)       // aparelho em conexão, ou ""
    Q_PROPERTY(bool observando READ observando WRITE observar NOTIFY mudou)   // atualiza sozinho enquanto a tela está aberta
    Q_PROPERTY(QVariantList aparelhos READ aparelhos NOTIFY mudou)  // [{ id, nome, tipo, pareado, conectado, bateria }]
public:
    explicit Bluetooth(QObject *pai = nullptr);
    bool disponivel() const { return !m_adaptador.isEmpty(); }
    bool ligado() const { return m_ligado; }
    bool procurando() const { return m_procurando; }
    QString ocupado() const { return m_ocupado; }
    QVariantList aparelhos() const { return m_aparelhos; }
    bool observando() const { return m_observando; }
    void observar(bool sim);

    Q_INVOKABLE void atualizar();
    Q_INVOKABLE void ligar(bool sim);
    Q_INVOKABLE void procurar(bool sim);
    Q_INVOKABLE void conectar(const QString &id);      // pareia antes, se for novo
    Q_INVOKABLE void desconectar(const QString &id);
    // Pelo endereço. Sem conexão, o controle se desliga sozinho.
    Q_INVOKABLE void desligarControle(const QString &endereco);
    Q_INVOKABLE void esquecer(const QString &id);

signals:
    void mudou();
    void terminou(const QString &nome, bool ok, const QString &texto);

private slots:
    void aoMudarAlgo() { if (!m_logo.isActive()) m_logo.start(); }

private:
    void chamar(const QString &caminho, const QString &interface, const QString &metodo, const QVariantList &args, std::function<void(const QDBusMessage &)> pronto, int limite = 30000);
    void propriedade(const QString &caminho, const QString &interface, const QString &nome, const QVariant &valor, std::function<void(const QDBusMessage &)> pronto = {});
    void acabar(const QString &id, const QDBusMessage &r);
    QString nomeDe(const QString &id) const;
    AgenteBluetooth *m_agente;
    QTimer m_relogio, m_logo;
    QString m_adaptador, m_ocupado;
    QVariantList m_aparelhos;
    bool m_ligado = false, m_procurando = false, m_temAgente = false, m_observando = false;
    int m_restam = 0;
};

// Suspender, reiniciar e desligar, pelo logind. Só mostra o que o sistema permite.
class Energia : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList pode READ pode NOTIFY mudou)     // suspender | reiniciar | desligar
public:
    explicit Energia(QObject *pai = nullptr) : QObject(pai) {}
    QStringList pode() const { return m_pode; }
    Q_INVOKABLE void atualizar();
    Q_INVOKABLE void fazer(const QString &acao);
signals:
    void mudou();
    void saindo();   // o PC vai reiniciar ou desligar a pedido do usuário
    void falhou(const QString &texto);
private:
    QStringList m_pode;
};
