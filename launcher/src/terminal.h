#pragma once
#include <QColor>
#include <QObject>
#include <QProcessEnvironment>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariantList>
#include <QVector>
#include <vterm.h>

class QSocketNotifier;

// Um terminal de verdade: shell em um pseudoterminal, com as telas interpretadas pela libvterm.
// A sessão vive aqui, fora da interface: continua rodando com a aba fechada ou com um jogo na frente.
class Terminal : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ativo READ ativo NOTIFY mudou)
    Q_PROPERTY(bool ocupado READ ocupado NOTIFY mudou)      // há um programa rodando além do shell
    Q_PROPERTY(bool semEco READ semEco NOTIFY mudou)        // pedindo senha
    Q_PROPERTY(QString titulo READ titulo NOTIFY mudou)
    Q_PROPERTY(QString erro READ erro NOTIFY mudou)         // por que não abriu
    Q_PROPERTY(int rolagem READ rolagem NOTIFY pintar)      // linhas acima do fim
public:
    struct Celula { QString texto; QColor cor, fundo; bool negrito = false, sublinhado = false, italico = false; int largura = 1; };

    explicit Terminal(const QProcessEnvironment &ambiente, QObject *pai = nullptr);
    ~Terminal() override;

    bool ativo() const { return m_pid > 0; }
    bool ocupado() const { return m_ocupado; }
    bool semEco() const { return m_semEco; }
    QString titulo() const { return m_titulo; }
    int rolagem() const { return m_rolagem; }
    QString erro() const { return m_erro; }

    Q_INVOKABLE void iniciar();
    Q_INVOKABLE bool executar(const QString &comando);   // digita e dá Enter; falso se outro programa está rodando
    Q_INVOKABLE void escrever(const QString &texto);
    Q_INVOKABLE void enter() { tecla(Qt::Key_Return, 0, {}); }
    Q_INVOKABLE void tecla(int tecla, int modificadores, const QString &texto);
    Q_INVOKABLE void colar();
    Q_INVOKABLE void rolar(int linhas);
    Q_INVOKABLE void encerrar();
    Q_INVOKABLE QVariantList atalhos() const;             // comandos úteis neste sistema: [{ nome, comando, glifo }]
    void redimensionar(int colunas, int linhas);

    int linhas() const { return m_linhas; }
    int colunas() const { return m_colunas; }
    Celula celula(int linha, int coluna) const;   // já considera a rolagem
    bool cursor(int *linha, int *coluna) const;
    QString tela() const;                         // texto puro, para testes

signals:
    void mudou();
    void pintar();
    void acabou();

private:
    void ler();
    void conferir();
    void enviar(const char *b, size_t n);
    Celula converter(const VTermScreenCell &c) const;
    static int aoDanificar(VTermRect, void *u);
    static int aoMoverCursor(VTermPos p, VTermPos, int visivel, void *u);
    static int aoMudar(VTermProp p, VTermValue *v, void *u);
    static int aoGuardarLinha(int n, const VTermScreenCell *c, void *u);
    static int aoDevolverLinha(int n, VTermScreenCell *c, void *u);
    static void aoResponder(const char *b, size_t n, void *u);

    QProcessEnvironment m_ambiente;
    VTerm *m_vt = nullptr;
    VTermScreen *m_tela = nullptr;
    VTermPos m_cursor{0, 0};
    QList<QVector<VTermScreenCell>> m_historico;
    QSocketNotifier *m_aviso = nullptr;
    QTimer m_pintura, m_estado;
    QByteArray m_saida;
    QString m_titulo, m_erro;
    int m_mestre = -1, m_pid = 0, m_linhas = 30, m_colunas = 100, m_rolagem = 0;
    bool m_visivel = true, m_ocupado = false, m_semEco = false, m_alternativa = false;
};

// Desenha o Terminal e recebe o teclado.
class TelaTerminal : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(Terminal *terminal READ terminal WRITE definirTerminal NOTIFY mudou)
    Q_PROPERTY(qreal letra READ letra WRITE definirLetra NOTIFY mudou)
    Q_PROPERTY(bool digitando READ digitando WRITE definirDigitando NOTIFY mudou)
public:
    explicit TelaTerminal(QQuickItem *pai = nullptr);
    Terminal *terminal() const { return m_terminal; }
    void definirTerminal(Terminal *t);
    qreal letra() const { return m_letra; }
    void definirLetra(qreal l);
    bool digitando() const { return m_digitando; }
    void definirDigitando(bool d);
    void paint(QPainter *p) override;

signals:
    void mudou();

protected:
    void geometryChange(const QRectF &n, const QRectF &v) override;
    void wheelEvent(QWheelEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;

private:
    void ajustar();
    Terminal *m_terminal = nullptr;
    QFont m_fonte;
    qreal m_letra = 22;
    int m_lc = 11, m_ac = 26, m_base = 20;
    bool m_digitando = false;
};
