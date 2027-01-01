#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QWindow>

typedef struct _SDL_GameController SDL_GameController;

// Lê o controle via SDL2 e o transforma em teclas do Qt, para a interface
// ter um único caminho de entrada (controle e teclado passam pelo mesmo código).
class Controle : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool conectado READ conectado NOTIFY mudou)
    Q_PROPERTY(int bateria READ bateria NOTIFY mudou)        // 0 a 4; -1 = desconhecida ou cabo
    Q_PROPERTY(QString estilo READ estilo NOTIFY mudou)      // teclado | xbox | playstation
    Q_PROPERTY(QString nome READ nome NOTIFY mudou)
    Q_PROPERTY(QVariantList lista READ lista NOTIFY mudou)    // [{ nome, bateria }]
    // Confirmar com o botão da direita e voltar com o de baixo, como nos consoles japoneses.
    Q_PROPERTY(bool trocarAB READ trocarAB WRITE definirTrocarAB NOTIFY mudou)
    // Só o launcher recebe o controle; o jogo que está atrás não percebe os botões.
    Q_PROPERTY(bool exclusivo READ exclusivo WRITE definirExclusivo NOTIFY exclusivoMudou)
    // Analógico move o mouse e A clica: para o login das lojas e aplicativos sem suporte a controle.
    // Com o mouse ligado, B pede para fechar a janela em vez de ser o Esc dela.
    Q_PROPERTY(bool bFecha MEMBER m_bFecha NOTIFY exclusivoMudou)
    // Com o mouse ligado, segurar B pede para fechar o programa. O toque continua sendo o Esc dele.
    Q_PROPERTY(bool bSegura MEMBER m_bSegura NOTIFY exclusivoMudou)
    // Há um teclado aberto dentro da janela de login ou de sites: os botões só saem por acao(), e vão para ela.
    Q_PROPERTY(bool desviar MEMBER m_desviar NOTIFY exclusivoMudou)
    // Com o mouse ligado, Y pede o teclado na tela em vez de ser o Enter.
    Q_PROPERTY(bool yTeclado MEMBER m_yTeclado NOTIFY exclusivoMudou)
    // Janela que recebe os botões mesmo sem estar com o foco (o teclado na tela).
    Q_PROPERTY(QObject *alvo READ alvo WRITE definirAlvo NOTIFY exclusivoMudou)
    // O launcher está escondido atrás de um jogo: lê o controle mais devagar.
    Q_PROPERTY(bool calmo MEMBER m_calmo NOTIFY exclusivoMudou)
    // Velocidade do ponteiro com o analógico no limite, em pontos por segundo numa tela de 1080 linhas.
    Q_PROPERTY(int velocidade MEMBER m_velocidade NOTIFY exclusivoMudou)
    Q_PROPERTY(bool mouse READ mouse WRITE definirMouse NOTIFY exclusivoMudou)
public:
    explicit Controle(QObject *pai = nullptr);
    ~Controle() override;

    bool conectado() const { return !m_abertos.isEmpty(); }
    int bateria() const { return m_bateria; }
    QString estilo() const { return m_estilo; }
    QString nome() const { return m_nome; }
    QVariantList lista() const;
    bool trocarAB() const { return m_trocarAB; }
    void definirTrocarAB(bool t) { if (t == m_trocarAB) return; m_trocarAB = t; emit mudou(); }
    Q_INVOKABLE void vibrar();
    bool exclusivo() const { return m_querExclusivo; }
    void definirExclusivo(bool e);
    bool mouse() const { return m_mouse; }
    void definirMouse(bool m);
    QObject *alvo() const { return m_alvo; }
    void definirAlvo(QObject *o);

    // Reserva (ou libera) um /dev/input/eventN já aberto por este processo.
    static int reservar(const QByteArray &dispositivo, bool sim);
    // Porcentagem lida do kernel, ou -1.
    // Endereço Bluetooth do aparelho, ou "" (cabo, adaptador USB).
    static QString enderecoDoSistema(const QByteArray &dispositivo, const QString &sys = QStringLiteral("/sys"));
    // O do controle usado por último. "" = não está no Bluetooth.
    Q_INVOKABLE QString semFio() const;
    static int bateriaDoSistema(const QByteArray &dispositivo, const QString &sys = QStringLiteral("/sys"));

    bool eventFilter(QObject *o, QEvent *e) override;

signals:
    void moverMouse(int dx, int dy);
    void botaoMouse(int botao, bool apertado);  // numeração do X11: 1 esquerdo, 3 direito, 4 a 7 rolagem
    void teclaMouse(quint32 simbolo);           // setas e Esc
    void fecharPedido();                        // B, com bFecha ligado, ou segurando B, com bSegura
    void tecladoPedido();                       // Y, com yTeclado ligado
    void mudou();
    void exclusivoMudou();
    void atividade();       // alguém está usando: controle, teclado ou mouse
    void usado();           // qualquer botão ou analógico, com o launcher ou não na frente
    void guia(bool longo);  // botão central: toque ou segurar (Select+Start também conta como segurar)
    void acao(int tecla, bool repetida);  // útil para testes e, depois, sons de navegação

private:
    void ler();
    void ajustarRitmo();
    void pressionar(int tecla);
    void soltar(int tecla);
    void enviar(int tecla, bool repetida);
    void eixo(int id, bool horizontal, int valor);
    void atualizarBateria();
    void definirEstilo(const QString &e);
    void aplicarExclusivo();
    void iniciarGuia();
    void passoMouse();
    void botaoComoMouse(int botao, bool apertado);

    QHash<int, SDL_GameController *> m_abertos;
    QHash<int, int> m_direcao;  // (id do controle * 2 + eixo) -> tecla ativa
    QTimer m_leitura, m_repeticao, m_guia, m_troca, m_segurarB;
    int m_ultimo = -1;
    int m_repetindo = 0, m_bateria = -1, m_ciclos = 0;
    bool m_enviando = false, m_guiaApertado = false, m_querExclusivo = false, m_temExclusivo = false;
    int teclaDoBotao(int botao) const;
    bool m_bFecha = false, m_bSegura = false, m_desviar = false, m_yTeclado = false, m_calmo = false;
    QPointer<QWindow> m_alvo;
    QElapsedTimer m_uso;
    bool m_mouse = false, m_trocarAB = false;
    int m_velocidade = 750;
    QElapsedTimer m_passo;
    double m_restoX = 0, m_restoY = 0, m_rolagem = 0;
    QTimer m_relogioMouse;
    int m_tentativas = 0;
    QString m_estilo = "teclado", m_estiloControle = "xbox", m_nome;
};
