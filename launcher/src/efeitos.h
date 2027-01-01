#pragma once
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <vector>

// Sons da interface: um ao se mover, outro ao selecionar. Usa a SDL, que já está no launcher por causa do controle.
class Efeitos : public QObject {
    Q_OBJECT
    // Ligado pela interface quando as teclas são texto de verdade (Terminal).
    Q_PROPERTY(bool silencio MEMBER m_silencio NOTIFY mudou)
public:
    enum Som { Mover, Selecionar };
    explicit Efeitos(QObject *pai = nullptr);
    ~Efeitos() override;

    void definir(bool ligado, int volume);     // volume: 0 a 100
    void definirTema(const QString &tema);     // "" ou sem sons próprios: os normais
    void definirJogo(bool aberto);             // com um jogo aberto, nem o dispositivo de som fica em uso
    // Chamado quando a borda de foco aparece em um lugar novo. Só toca se foi a pessoa que se moveu agora.
    Q_INVOKABLE void focou();
    Q_INVOKABLE void tocar(int som);
    int tocados(int som) const { return m_contagem[som]; }   // para os testes
    bool eventFilter(QObject *o, QEvent *e) override;

    // Soma as vozes ativas em "saida" (estéreo, 16 bits), com limite para não distorcer.
    struct Voz { int som = -1; size_t onde = 0; };
    static void misturar(qint16 *saida, size_t amostras, std::vector<Voz> &vozes, const std::vector<qint16> *sons, int volume);
    static std::vector<qint16> lerWav(const QString &arquivo);

signals:
    void mudou();

private:
    bool abrir();
    void fechar();
    static void retorno(void *eu, unsigned char *saida, int bytes);
    std::vector<qint16> m_sons[2];
    QString m_tema;
    std::vector<Voz> m_vozes;
    quint32 m_dispositivo = 0;
    std::atomic_int m_volume{50};
    int m_contagem[2] = {0, 0};
    bool m_ligado = true, m_jogo = false, m_silencio = false;
    QElapsedTimer m_ultimaTecla, m_ultimoClique, m_falhou, m_ultimoMover;
    QTimer m_ocioso;
};
