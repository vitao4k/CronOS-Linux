#pragma once
#include <QLocalSocket>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

// Durante um jogo, pede ao serviço do CronOS (dados/servico/jogo.py) para pausar o que não é dele. A conexão fica aberta o tempo
// todo: se o launcher fechar ou travar, o serviço percebe e devolve tudo sozinho.
class Otimizacao : public QObject {
    Q_OBJECT
    // parada | preparando | espera (o jogo não está na frente: nada pausado) | ativa | ausente | antiga | falhou
    Q_PROPERTY(QString estado READ estado NOTIFY mudou)
    Q_PROPERTY(QVariantMap ultima READ ultima NOTIFY mudou)      // { pausados: [nomes], parados: [serviços], liberado: bytes, quando }
public:
    explicit Otimizacao(const QString &pastaEstado, const QString &raiz = {}, QObject *pai = nullptr);
    ~Otimizacao() override;
    QString estado() const { return m_estado; }
    QVariantMap ultima() const { return m_ultima; }

    // Processos que continuam rodando, além dos do jogo. Perguntado na hora de pausar.
    void definirManter(std::function<QList<qint64>()> f) { m_manter = std::move(f); }
    void definirLigada(bool sim);
    // frente: é o jogo que está na tela. Quando não é, tudo volta a andar na hora; quando volta a ser, espera firmar.
    Q_INVOKABLE void situacao(bool jogo, bool frente);
    void definirEspera(int ms) { m_espera = ms; }

signals:
    void mudou();

private:
    void conferir();
    void ligar();
    void desligar();
    void ler();
    void mandar(bool frente);
    void definir(const QString &e);
    void guardar();
    QByteArray lista() const;
    QString m_raiz, m_arquivo, m_estado = "parada";
    QVariantMap m_ultima;
    QLocalSocket m_conexao;
    QTimer m_firmar, m_denovo;
    std::function<QList<qint64>()> m_manter;
    bool m_ligada = true, m_jogo = false, m_frente = false, m_atende = false, m_pedido = false, m_saindo = false;
    int m_espera = 2500, m_tentativas = 0;
};
