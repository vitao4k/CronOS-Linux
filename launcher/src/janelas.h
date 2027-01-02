#pragma once
#include "kwin.h"
#include "ponteiro.h"
#include "teclas.h"
#include <QElapsedTimer>
#include <QRectF>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <QVariantList>

struct xcb_connection_t;
class QSocketNotifier;

// Quem aparece na tela: launcher, jogo ou Painel Rápido.
// No Gamescope a janela aberta por último fica na frente, e uma janela marcada como
// STEAM_OVERLAY é desenhada por cima do jogo e recebe o teclado. Fora dele usa o padrão X11.
class Janelas : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool gamescope READ gamescope CONSTANT)
    // No KDE o launcher é uma janela sem borda do tamanho da tela: a tela cheia comum perde para a barra de tarefas.
    Q_PROPERTY(bool semBorda READ semBorda CONSTANT)
    Q_PROPERTY(int minimizadas READ minimizadas NOTIFY minimizadasMudaram)     // muda quando alguma janela é minimizada ou volta
    Q_PROPERTY(bool escondido READ escondido NOTIFY mudou)
    // A janela do launcher é a que recebe o teclado. O "active" do Qt não serve: quando o Painel Rápido fecha, em alguns
    // Qt ele continua dizendo "sim", e o launcher ficava com o controle do jogo.
    Q_PROPERTY(bool launcherAtivo READ launcherAtivo NOTIFY launcherAtivoMudou)
    // Wayland sem KDE: não há como saber qual programa está na frente.
    Q_PROPERTY(bool cego READ cego CONSTANT)
    // O sistema não deixou o launcher criar o mouse virtual.
    Q_PROPERTY(bool semMouse READ semMouse NOTIFY mudou)
    // Enquanto ligado, o Esc do teclado vem para cá e não para a janela que está na frente.
    Q_PROPERTY(bool pegarEsc MEMBER m_pegarEsc WRITE definirPegarEsc NOTIFY mudou)
    // ---- Mouse e teclado em um programa, no Gamescope ----
    // Enquanto ligado, acompanha o mouse para o X de fechar, e Alt+F4 vem para cá.
    Q_PROPERTY(bool vigiarMouse READ vigiarMouse WRITE definirVigiarMouse NOTIFY mouseMudou)
    Q_PROPERTY(int tamanhoX MEMBER m_tamanhoX NOTIFY mouseMudou)
    Q_PROPERTY(bool mouseEmUso READ mouseEmUso NOTIFY mouseMudou)     // um mouse de verdade se mexeu há pouco
    Q_PROPERTY(bool sobreX READ sobreX NOTIFY mouseMudou)
    Q_PROPERTY(QRectF lugarX READ lugarX NOTIFY mouseMudou)           // onde desenhar o X, na tela
public:
    bool vigiarMouse() const { return m_vigia.isActive(); }
    void definirVigiarMouse(bool sim);
    bool mouseEmUso() const { return m_mouseEmUso; }
    bool sobreX() const { return m_sobreX; }
    QRectF lugarX() const { return m_lugarX; }
    // O X fica no canto de cima, à direita, da janela da frente. zona: o mesmo lugar, nas coordenadas dela.
    static QRectF lugarDoX(const QSize &tela, const QRect &janela, int tamanho, QRectF *zona);
    explicit Janelas(QObject *pai = nullptr);
    ~Janelas() override;

    bool gamescope() const { return m_gamescope; }
    bool escondido() const { return m_escondido; }
    bool launcherAtivo() const { return m_ativo; }
    bool semBorda() const { return m_semBorda; }
    int minimizadas() const { return m_vezMinimizadas; }

    void definirPrincipal(QQuickWindow *w);
    Q_INVOKABLE void mostrarLauncher();
    Q_INVOKABLE void esconderLauncher();
    Q_INVOKABLE void abrirPainel(QQuickWindow *w);
    Q_INVOKABLE void fecharPainel(QQuickWindow *w);
    // Verdadeiro se o Gamescope não tem nenhuma janela para mostrar (tela preta).
    Q_INVOKABLE bool telaVazia() const;
    Q_INVOKABLE void liberarMemoria();
    // Processo dono da janela que está na frente, ou 0.
    Q_INVOKABLE qint64 naFrente() const;
    // Nomes pelos quais o programa da frente se identifica, em minúsculas.
    Q_INVOKABLE QStringList classes() const;
    bool cego() const { return m_wayland && !m_kwin.pronto(); }
    bool semMouse() const { return m_wayland && m_ponteiro.negado(); }
    // Se a janela da frente ocupa a tela toda, passa a ser uma janela no meio dela. Só na primeira vez de cada uma.
    // No Gamescope, esticar(true) desfaz: jogos voltam a ocupar a tela.
    Q_INVOKABLE void emJanela();
    Q_INVOKABLE void esticar(bool sim);
    // Pede para as janelas fecharem, como ao clicar no X. Sem classes: todas, menos as do launcher.
    Q_INVOKABLE void fecharJanelas(const QStringList &classes = {});
    // Só as de um programa, como no X de cada janela: ele pode perguntar se há algo por salvar.
    // Falso: nenhuma janela dele aceita o pedido.
    Q_INVOKABLE bool fecharDe(const QVariantList &pids, const QStringList &classes);
    // O contrário: todas, menos as do launcher e as destes programas.
    Q_INVOKABLE void fecharOutras(const QVariantList &pids, const QStringList &classes);
    // Este programa ainda tem alguma janela, mesmo minimizada? (um pedido de "salvar antes de sair", por exemplo)
    Q_INVOKABLE bool temTitulo(const QString &parte) const;      // alguma janela aberta tem isto no título
    Q_INVOKABLE bool temJanela(const QVariantList &pids, const QStringList &classes) const;
    QList<qint64> donosDe(const QStringList &classes) const;     // processos das janelas destes programas
    Q_INVOKABLE void prepararMouse();
    // Traz para a frente a janela de um aplicativo. No Gamescope, remapear é o que muda a ordem.
    Q_INVOKABLE bool trazer(const QVariantList &pids, const QStringList &classes = {});
    // Volta para o jogo: as janelas dos aplicativos são guardadas (como ao minimizar) e a do jogo não é tocada.
    Q_INVOKABLE void recuar(const QVariantList &pids);
    // Tira da tela sem fechar, dentro ou fora do Gamescope.
    Q_INVOKABLE void minimizar(const QVariantList &pids, const QStringList &classes = {});
    Q_INVOKABLE bool minimizada(const QVariantList &pids, const QStringList &classes = {}) const;
    // Os programas ficam por cima do launcher; um jogo, não.
    Q_INVOKABLE void soltar(const QVariantList &pids);
    // Teclado e dicas por cima de outro programa, que continua recebendo as teclas.
    Q_INVOKABLE void abrirPorCima(QQuickWindow *w);
    // O medidor de desempenho tem um lugar só dele no Gamescope: não disputa com o teclado, as dicas e os avisos.
    Q_INVOKABLE void abrirMedidor(QQuickWindow *w);
    Q_INVOKABLE void tamanhoFixo(QQuickWindow *w, const QSizeF &t);
    Q_INVOKABLE void fecharPorCima(QQuickWindow *w);
    // Escreve no programa que está na frente. Aceita qualquer caractere.
    Q_INVOKABLE void digitar(const QString &texto);
    Q_INVOKABLE void tecla(const QString &nome);     // apagar | enter | esquerda | direita | tab
    void definirPegarEsc(bool sim);

    // Ajustes de imagem do Gamescope, na hora: "fps" (0 = sem limite), "filtro" (0 linear, 1 pixel, 3 FSR, 4 NIS), "nitidez" (0 = mais nítido, 20 = menos).
    Q_INVOKABLE void ajustarImagem(const QString &qual, int valor);

    // Controle usado como mouse em aplicativos que só entendem mouse.
    void moverMouse(int dx, int dy);
    Q_INVOKABLE void centrarPonteiro();   // se ele nunca saiu do canto da tela
    void botaoMouse(int botao, bool apertado);
    void teclaFalsa(quint32 simbolo);

signals:
    void mouseMudou();
    void cliqueNoX();
    void altF4();
    void launcherAtivoMudou();
    void mudou();
    void frenteMudou();
    void minimizadasMudaram();
    void escapou();  // Esc, com pegarEsc ligado
    void atalho();   // Ctrl+Alt+Home, de qualquer lugar

private:
    void conferirFoco();
    bool m_ativo = false;
    void olharMouse();
    QTimer m_vigia;
    QElapsedTimer m_moveuControle, m_moveuMouse;      // a última vez de cada um
    QPoint m_ondeMouse{-1, -1};
    QRectF m_lugarX, m_zonaX;
    int m_tamanhoX = 46, m_voltas = 0;
    bool m_mouseEmUso = false, m_sobreX = false, m_apertado = false, m_comecouNoX = false;
    quint32 atomo(const char *nome) const;
    bool pedirFim(quint32 janela);
    void propriedade(quint32 janela, const char *nome, quint32 valor);
    void ativar(QWindow *w);
    void capturarAtalho();
    void lerEventos();
    void ativarJanela(quint32 janela);
    void proximaTecla();
    quint8 codigoPara(quint32 simbolo, bool &shift, bool &novo);
    quint32 janelaNaFrente() const;
    QStringList classesDe(quint32 janela) const;
    Kwin m_kwin;
    Ponteiro m_ponteiro;
    QList<Teclas::Toque> m_toques;               // teclas por apertar no teclado virtual
    struct Passo { int codigo; bool aperta, nucleo; int depois; };      // código do X11; nucleo: pelo teclado virtual do kernel
    QList<Passo> m_passos;                       // o que falta da tecla que está sendo apertada agora
    void mandar(const Passo &p);
    QSet<QString> m_ajustadas;
    bool m_pegarEsc = false, m_wayland = false;
    quint8 m_shift = 50;
    QTimer m_digita;
    QList<quint32> m_fila;                       // símbolos por escrever
    QList<QPair<quint8, quint32>> m_emprestadas; // teclas sem uso que viraram outro caractere
    struct Janela { quint32 id; qint64 pid; };
    QList<Janela> janelas() const;   // da mais ao fundo para a mais à frente
    QList<Janela> escondidas() const;

    xcb_connection_t *m_x = nullptr;
    quint32 m_raiz = 0;
    QList<quint32> m_guardadas;
    QSocketNotifier *m_aviso = nullptr;
    QPointer<QQuickWindow> m_principal;
    int m_vezMinimizadas = 0;
    bool m_semBorda = false;
    bool m_gamescope = false, m_escondido = false, m_xtest = false, m_esticado = true;
};
