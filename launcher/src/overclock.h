#pragma once
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class Hardware;

// Frequência da GPU da BC-250, pelo cyan-skillfish-governor-smu (D-Bus, sem administrador).
// O governador escolhe a tensão pela tabela dele; daqui só se muda a faixa de frequência e o limite de temperatura.
//
// Proteções:
//  - nada passa do que o governador permite, nem de 2230 MHz ou 85 graus;
//  - toda mudança é um teste: sem confirmação, volta sozinha;
//  - se a GPU passar de 90 graus, volta ao padrão;
//  - se o PC cair com overclock ligado, ele não é religado na próxima vez.
class Overclock : public QObject {
    Q_OBJECT
    // outra (não é BC-250) | procurando | ausente (sem governador) | parado (instalado, mas sem responder) | pronto
    Q_PROPERTY(QString estado READ estado NOTIFY mudou)
    Q_PROPERTY(QString perfil READ perfil NOTIFY mudou)          // padrao | silencioso | desempenho | manual
    Q_PROPERTY(int maximo READ maximo NOTIFY mudou)              // MHz valendo agora
    Q_PROPERTY(int minimo READ minimo NOTIFY mudou)
    Q_PROPERTY(int permitidoMin READ permitidoMin NOTIFY mudou)
    Q_PROPERTY(int permitidoMax READ permitidoMax NOTIFY mudou)
    Q_PROPERTY(int limiteTemp READ limiteTemp NOTIFY mudou)
    Q_PROPERTY(int faltam READ faltam NOTIFY contagem)           // segundos até desfazer; 0 = nada em teste
    Q_PROPERTY(QString aviso READ aviso NOTIFY mudou)
    Q_PROPERTY(QVariantList divergencias READ divergencias NOTIFY mudou)   // salvo x valendo: [{ chave: gpu | tensao, salvo, real, motivo }]
public:
    static constexpr int TETO_MHZ = 2230, TETO_MV = 1125, TETO_TEMP = 85, PERIGO = 90, PRAZO = 20;

    Overclock(Hardware *hw, const QString &pasta, const QString &raiz = {}, bool servico = false, QObject *pai = nullptr);
    void definirSalvo(bool servico, const QVariantMap &gpu, const QVariantMap &tensao);   // o que o serviço de ajustes guardou
    QVariantList divergencias() const { return m_divergencias; }

    QString estado() const { return m_estado; }
    QString perfil() const { return m_perfil; }
    int maximo() const { return m_max; }
    int minimo() const { return m_min; }
    int permitidoMin() const { return m_pMin; }
    int permitidoMax() const { return m_pMax; }
    int limiteTemp() const { return m_temp; }
    int faltam() const { return m_faltam; }
    QString aviso() const { return m_aviso; }

    void iniciar();                                   // procura o governador e religa o perfil confirmado
    Q_INVOKABLE void atualizar();
    Q_INVOKABLE void testar(const QString &perfil, int max = 0, int temp = 0);
    Q_INVOKABLE void confirmar();
    Q_INVOKABLE void desfazer();
    Q_INVOKABLE void limparAviso();
    void encerrarLimpo();                             // o launcher fechou normalmente: não foi uma queda

    // ---- Ajuste avançado: tensões e pontos acima de 2000 MHz. Quem muda o arquivo do governador é o serviço de ajustes.
    struct Ponto { int mhz, mv; };
    static QList<Ponto> fabrica();                                   // a tabela que vem com o governador
    Q_INVOKABLE static int padrao(int mhz);                          // a tensão dela nessa frequência
    static QList<Ponto> lerPontos(const QString &config);            // os safe points do config.toml, até o teto
    // Para a tela: listas de { mhz, mv }, sempre subindo.
    Q_INVOKABLE QVariantList pontosSalvos() const;
    Q_INVOKABLE static QVariantList comTopo(const QVariantList &pontos, int topo);            // os mesmos, terminando em outra frequência
    Q_INVOKABLE static QVariantList soMaximo(const QVariantList &pontos, int mv);             // a curva padrão, esticada até esta tensão no último
    Q_INVOKABLE static QVariantList trocar(const QVariantList &pontos, int qual, int mv);     // muda um; os vizinhos acompanham se precisar
    Q_INVOKABLE QString comandoInstalar() const;       // "servico" = pelo serviço de ajustes; "" = não sei nesta distro

signals:
    void mudou();
    void contagem();
    void avisou(const QString &texto, bool erro);
    void confirmou(const QVariantMap &gpu);            // { perfil, min, max, temp }: para valer também ao ligar o PC

private:
    struct Alvo { QString perfil; int min = 0, max = 0, temp = 0; };
    Alvo alvo(const QString &perfil, int max, int temp) const;
    void aplicar(const Alvo &a, std::function<void(bool, const QString &)> pronto);
    void ler(std::function<void()> depois = {});
    void vigiar();
    void comparar();
    void gravar(int risco);   // risco: MHz acima do padrão em uso agora, ou 0
    void definirAviso(const QString &t);

    Hardware *m_hw;
    QString m_raiz;
    bool m_servico = false;
    QString m_arquivo, m_estado = "procurando", m_perfil = "padrao", m_aviso;
    int m_min = 0, m_max = 0, m_pMin = 0, m_pMax = 0, m_iMin = 0, m_iMax = 0, m_temp = 0, m_tempInicial = 0, m_faltam = 0, m_quente = 0;
    Alvo m_antes, m_confirmado, m_teste;
    QTimer m_prazo, m_vigia;
    bool m_religar = false;
    QVariantMap m_salvo, m_tensao;
    QVariantList m_divergencias;
};
