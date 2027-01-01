// Abre a janela de login (entrar.qml) ou a de sites (site.qml) usando o Qt do sistema, que é quem tem o QtWebEngine.
// Existe para não depender do programa "qml": em várias distros (Fedora, Bazzite) ele só vem no pacote de
// desenvolvimento. Não leva RPATH de propósito: dentro do AppImage não pode usar o Qt empacotado.
#include <QGuiApplication>
#include <QInputMethodQueryEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSocketNotifier>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <xcb/xcb.h>
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

// Leva o endereço final do login ao launcher pela saída padrão. Não usa console.log de propósito: o Fedora e o
// Bazzite desligam as mensagens de depuração do Qt, e o aviso nunca chegaria.
class Canal : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString ir READ ir NOTIFY irMudou)
    Q_PROPERTY(bool gamescope READ gamescope CONSTANT)
public:
    Q_INVOKABLE void enviar(const QString &endereco)
    {
        std::fprintf(stdout, "\nCRONOS-ENDERECO %s\n", QUrl(endereco).toEncoded().constData());
        std::fflush(stdout);
    }
    // ---- Teclado na tela (TecladoPagina.qml) ----
    // O launcher precisa saber: com ele aberto, o direcional anda pelas teclas em vez de mexer na página.
    Q_INVOKABLE void avisarTeclado(bool aberto) { std::fprintf(stdout, "\nCRONOS-TECLADO %d\n", aberto ? 1 : 0); std::fflush(stdout); }
    Q_INVOKABLE void digitar(const QString &t) { for (const QChar c : t) enviarTecla(c.toUpper().unicode(), c.isUpper() ? Qt::ShiftModifier : Qt::NoModifier, c); }
    Q_INVOKABLE void apertar(int tecla) { enviarTecla(tecla, Qt::NoModifier, tecla == Qt::Key_Return ? QString("\r") : tecla == Qt::Key_Tab ? QString("\t") : QString()); }
    bool noCampo() const       // há um campo de texto selecionado?
    {
        QObject *o = QGuiApplication::focusObject();
        QInputMethodQueryEvent q(Qt::ImEnabled);
        return o && QCoreApplication::sendEvent(o, &q) && q.value(Qt::ImEnabled).toBool();
    }
    // A, no controle, acabou de clicar. A página leva um instante para selecionar o campo.
    void clicou(int vez = 0)
    {
        QTimer::singleShot(vez ? 450 : 180, this, [this, vez] {
            if (noCampo()) emit campo(m_clique);
            else if (!vez) clicou(1);
        });
    }
    void enviarTecla(int tecla, Qt::KeyboardModifiers m, const QString &texto)
    {
        QWindow *w = QGuiApplication::focusWindow();
        if (!w) w = QGuiApplication::topLevelWindows().value(0);
        if (!w) return;
        QKeyEvent a(QEvent::KeyPress, tecla, m, texto), s(QEvent::KeyRelease, tecla, m, texto);
        QCoreApplication::sendEvent(w, &a);
        QCoreApplication::sendEvent(w, &s);
    }
    // Com um campo de texto selecionado, a página fica com todas as teclas. O Esc é pego antes de chegar nela.
    bool pegarEsc = false;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::MouseButtonRelease && o->isWindowType()) m_clique = static_cast<QMouseEvent *>(e)->position().y();
        if (!pegarEsc || !o->isWindowType() || (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease) || static_cast<QKeyEvent *>(e)->key() != Qt::Key_Escape) return false;
        if (e->type() == QEvent::KeyPress && !static_cast<QKeyEvent *>(e)->isAutoRepeat()) emit esc();
        return true;
    }
    // O launcher manda os botões do controle por aqui: "voltar" (B), "anterior" (LB), "teclado" (Y), "clique" (A) e, com
    // o teclado aberto, "tecla N".
    void ouvir()
    {
        ::fcntl(0, F_SETFL, ::fcntl(0, F_GETFL) | O_NONBLOCK);
        auto *n = new QSocketNotifier(0, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, [this, n] {
            char b[4096];
            const ssize_t t = ::read(0, b, sizeof b);
            if (t <= 0) { if (t == 0) n->setEnabled(false); return; }
            m_lido += QByteArray(b, t);
            for (qsizetype i; (i = m_lido.indexOf('\n')) >= 0; m_lido.remove(0, i + 1)) {
                const QByteArray x = m_lido.left(i);
                if (x == "voltar") emit esc();
                else if (x == "anterior") emit anterior();
                else if (x == "teclado") emit campo(noCampo() ? m_clique : -1);
                else if (x == "clique") clicou();
                else if (x.startsWith("tecla ")) emit tecla(x.mid(6).toInt());
                else if (x == "sair") QCoreApplication::quit();      // saída normal: o navegador grava a sessão
                // Endereço de uso único que abre a página já conectada. Vem por aqui, e não na linha de comando, que outros programas podem ler.
                else if (x.startsWith("ir https://")) { m_ir = QString::fromUtf8(x.mid(3)); emit irMudou(); }
            }
        });
    }
    QString ir() const { return m_ir; }
    bool gamescope() const { return qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY"); }
private:
    QByteArray m_lido;
    QString m_ir;
    double m_clique = -1;
signals:
    void tecla(int k);
    void campo(double y);       // abrir o teclado; y: onde foi o clique, ou -1
    void irMudou();
    void anterior();
    void esc();
};

static void porCima(quint32 janela)
{
    int tela = 0;
    xcb_connection_t *x = xcb_connect(nullptr, &tela);
    for (const char *nome : {"STEAM_OVERLAY", "STEAM_INPUT_FOCUS"}) {
        auto *r = xcb_intern_atom_reply(x, xcb_intern_atom(x, 0, uint16_t(qstrlen(nome)), nome), nullptr);
        const quint32 um = 1;
        if (r) xcb_change_property(x, XCB_PROP_MODE_REPLACE, janela, r->atom, XCB_ATOM_CARDINAL, 32, 1, &um);
        free(r);
    }
    free(xcb_get_input_focus_reply(x, xcb_get_input_focus(x), nullptr));   // espera o servidor receber
    xcb_disconnect(x);
}

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);  // exigido pelo QtWebEngine
    QGuiApplication app(argc, argv);
    if (argc < 2) return 2;
    Canal canal;
    canal.pegarEsc = QByteArray(argv[1]).endsWith("site.qml");   // no login, quem trata o Esc é a própria tela
    app.installEventFilter(&canal);
    canal.ouvir();
    QQmlApplicationEngine motor;
    motor.rootContext()->setContextProperty("Canal", &canal);
    motor.load(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1])));
    if (motor.rootObjects().isEmpty()) return 3;  // falta algum módulo
    if (auto *w = qobject_cast<QWindow *>(motor.rootObjects().first())) {
        // No Gamescope só a janela da frente aparece, e sempre em tela cheia. Marcada como "por cima", ela pode ter
        // bordas transparentes, com o launcher aparecendo atrás.
        w->create();
        if (canal.gamescope()) porCima(w->winId());
        w->show();
        w->requestActivate();
    }
    const int r = app.exec();
    // As páginas precisam sumir antes do perfil, e o perfil antes do programa: é na saída dele que os cookies vão para o disco.
    for (QObject *o : motor.rootObjects()) delete o;
    QCoreApplication::processEvents();
    return r;
}
#include "entrar.moc"
