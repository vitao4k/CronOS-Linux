#include "controle.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QScreen>
#include <QWindow>
#include <cstdlib>
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>
#include <sys/ioctl.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>

// Botão do controle -> tecla do Qt. Key_Select e Key_Back existem para diferenciar
// o controle do Enter/Esc físicos quando for preciso (ex.: teclado virtual).
static int teclaDe(int botao)
{
    switch (botao) {
    case SDL_CONTROLLER_BUTTON_A: return Qt::Key_Select;
    case SDL_CONTROLLER_BUTTON_B: return Qt::Key_Back;
    case SDL_CONTROLLER_BUTTON_X: return Qt::Key_F2;
    case SDL_CONTROLLER_BUTTON_Y: return Qt::Key_F3;
    case SDL_CONTROLLER_BUTTON_START: return Qt::Key_F10;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Qt::Key_PageUp;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Qt::Key_PageDown;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return Qt::Key_Up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Qt::Key_Down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Qt::Key_Left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Qt::Key_Right;
    }
    return 0;
}

static bool repete(int t)
{
    return t == Qt::Key_Up || t == Qt::Key_Down || t == Qt::Key_Left || t == Qt::Key_Right || t == Qt::Key_F2;
}

Controle::Controle(QObject *pai) : QObject(pai)
{
    connect(&m_relogioMouse, &QTimer::timeout, this, &Controle::passoMouse);
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    // A janela é do Qt, então a SDL acha que nunca tem foco. O foco é conferido em enviar().
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // Lê pelo driver do kernel (evdev). É o que permite reservar o controle enquanto o Painel Rápido está aberto.
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
        qWarning("Controle desativado: %s", SDL_GetError());
        return;
    }
    connect(&m_leitura, &QTimer::timeout, this, &Controle::ler);
    m_leitura.setTimerType(Qt::PreciseTimer);
    m_leitura.start(200);  // devagar até um controle aparecer
    m_repeticao.setSingleShot(true);
    connect(&m_repeticao, &QTimer::timeout, this, [this] {
        if (!m_repetindo) return;
        enviar(m_repetindo, true);
        m_repeticao.start(85);
    });
    m_guia.setSingleShot(true);
    m_guia.setInterval(550);
    connect(&m_guia, &QTimer::timeout, this, [this] {
        m_guiaApertado = false;
        definirEstilo(m_estiloControle);
        emit guia(true);
    });
    m_segurarB.setSingleShot(true);
    m_segurarB.setInterval(650);
    connect(&m_segurarB, &QTimer::timeout, this, [this] { if (m_mouse && m_bSegura) { vibrar(); emit fecharPedido(); } });
    m_troca.setInterval(25);
    connect(&m_troca, &QTimer::timeout, this, &Controle::aplicarExclusivo);
    ler();
}

Controle::~Controle()
{
    for (auto *c : std::as_const(m_abertos)) SDL_GameControllerClose(c);
    SDL_Quit();
}

// Em uso, 125 leituras por segundo. Parado, 60. Atrás de um jogo, só o botão central interessa: 25.
void Controle::ajustarRitmo()
{
    if (!conectado()) return;
    const int ms = m_calmo && !m_mouse && !m_alvo && !m_desviar ? 40 : m_uso.isValid() && m_uso.elapsed() < 4000 ? 8 : 16;
    if (m_leitura.interval() != ms) m_leitura.start(ms);
}

void Controle::definirAlvo(QObject *o)
{
    auto *w = qobject_cast<QWindow *>(o);
    if (w == m_alvo) return;
    m_alvo = w;
    m_repetindo = 0;
    m_repeticao.stop();
    emit exclusivoMudou();
}

void Controle::ler()
{
    SDL_Event e;
    ajustarRitmo();
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERAXISMOTION) m_uso.start();
        // Um analógico gasto treme sozinho perto do centro: não conta como uso.
        if (e.type == SDL_CONTROLLERBUTTONDOWN || (e.type == SDL_CONTROLLERAXISMOTION && std::abs(int(e.caxis.value)) > 11000)) {
            m_ultimo = e.type == SDL_CONTROLLERBUTTONDOWN ? e.cbutton.which : e.caxis.which;
            emit usado();
        }
        switch (e.type) {
        case SDL_CONTROLLERDEVICEADDED:
            if (auto *c = SDL_GameControllerOpen(e.cdevice.which)) {
                const int id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
                if (m_abertos.contains(id)) { SDL_GameControllerClose(c); break; }
                m_abertos.insert(id, c);
                m_nome = QString::fromUtf8(SDL_GameControllerName(c));
                const auto t = SDL_GameControllerGetType(c);
                m_estiloControle = (t == SDL_CONTROLLER_TYPE_PS3 || t == SDL_CONTROLLER_TYPE_PS4 || t == SDL_CONTROLLER_TYPE_PS5)
                                       ? "playstation" : "xbox";
                m_estilo = m_estiloControle;
                m_leitura.start(8);
                // Chega sempre livre. Se o launcher está com o controle, este também passa a ser dele; os outros não mudam.
                if (m_querExclusivo) { m_tentativas = 0; m_troca.start(); }
                atualizarBateria();
                emit mudou();
            }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (auto *c = m_abertos.take(e.cdevice.which)) {
                SDL_GameControllerClose(c);
                m_direcao.remove(e.cdevice.which * 2);
                m_direcao.remove(e.cdevice.which * 2 + 1);
                m_repetindo = 0;
                m_guia.stop();
                m_segurarB.stop();
                m_guiaApertado = false;
                if (m_abertos.isEmpty()) {
                    m_estilo = "teclado";
                    m_nome.clear();
                    m_leitura.start(200);
                }
                atualizarBateria();
                emit mudou();
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) {
                m_guiaApertado = true;
                m_guia.start();
            } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                iniciarGuia();
            }
            if (m_mouse) botaoComoMouse(e.cbutton.button, true);
            else pressionar(teclaDoBotao(e.cbutton.button));
            break;
        case SDL_CONTROLLERBUTTONUP:
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) {
                m_guia.stop();
                if (m_guiaApertado) {
                    m_guiaApertado = false;
                    definirEstilo(m_estiloControle);
                    emit guia(false);
                }
            } else if ((e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) && !m_guiaApertado) {
                m_guia.stop();
            }
            if (m_mouse) botaoComoMouse(e.cbutton.button, false);
            soltar(teclaDoBotao(e.cbutton.button));
            break;
        case SDL_CONTROLLERAXISMOTION:
            if (m_mouse) break;  // lido em passoMouse
            if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) eixo(e.caxis.which, true, e.caxis.value);
            if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) eixo(e.caxis.which, false, e.caxis.value);
            break;
        }
    }
    if (conectado() && ++m_ciclos >= 7500) {  // ~1 minuto
        m_ciclos = 0;
        atualizarBateria();
    }
}

int Controle::teclaDoBotao(int b) const
{
    if (m_trocarAB) b = b == SDL_CONTROLLER_BUTTON_A ? SDL_CONTROLLER_BUTTON_B : b == SDL_CONTROLLER_BUTTON_B ? SDL_CONTROLLER_BUTTON_A : b;
    return teclaDe(b);
}

QVariantList Controle::lista() const
{
    QVariantList l;
    for (auto *c : m_abertos) {
        SDL_Joystick *j = SDL_GameControllerGetJoystick(c);
        const auto n = SDL_JoystickCurrentPowerLevel(j);
        l << QVariantMap{{"nome", QString::fromUtf8(SDL_GameControllerName(c))}, {"bateria", n == SDL_JOYSTICK_POWER_UNKNOWN || n == SDL_JOYSTICK_POWER_WIRED ? -1 : int(n)}};
    }
    return l;
}

void Controle::vibrar() { for (auto *c : std::as_const(m_abertos)) SDL_GameControllerRumble(c, 0x9000, 0x9000, 450); }

void Controle::eixo(int id, bool horizontal, int v)
{
    // Limiar maior para ativar do que para soltar: evita tremer no meio do caminho.
    const int chave = id * 2 + (horizontal ? 0 : 1);
    const int atual = m_direcao.value(chave);
    const int limiar = atual ? 11000 : 19000;
    int nova = 0;
    if (v > limiar) nova = horizontal ? Qt::Key_Right : Qt::Key_Down;
    if (v < -limiar) nova = horizontal ? Qt::Key_Left : Qt::Key_Up;
    if (nova == atual) return;
    if (atual) soltar(atual);
    m_direcao[chave] = nova;
    if (nova) pressionar(nova);
}

void Controle::pressionar(int t)
{
    if (!t) return;
    definirEstilo(m_estiloControle);
    enviar(t, false);
    if (repete(t)) {
        m_repetindo = t;
        m_repeticao.start(380);
    }
}

void Controle::soltar(int t)
{
    if (t && t == m_repetindo) {
        m_repetindo = 0;
        m_repeticao.stop();
    }
}

void Controle::enviar(int t, bool repetida)
{
    emit acao(t, repetida);
    // O teclado na tela não tem o foco, que é do programa de baixo: recebe os botões por uma chamada direta.
    if (m_alvo) { QMetaObject::invokeMethod(m_alvo, "receber", Q_ARG(QVariant, t)); return; }
    if (m_desviar) return;
    // Sem foco (um jogo na frente, por exemplo) o launcher ignora o controle.
    QWindow *j = QGuiApplication::focusWindow();
    if (!j) return;
    m_enviando = true;
    QKeyEvent p(QEvent::KeyPress, t, Qt::NoModifier, QString(), repetida);
    QCoreApplication::sendEvent(j, &p);
    QKeyEvent s(QEvent::KeyRelease, t, Qt::NoModifier, QString(), repetida);
    QCoreApplication::sendEvent(j, &s);
    m_enviando = false;
}

bool Controle::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress && !m_enviando) definirEstilo("teclado");
    if ((e->type() == QEvent::KeyPress || e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Wheel) && o->isWindowType()) emit atividade();
    return QObject::eventFilter(o, e);
}

void Controle::definirEstilo(const QString &e)
{
    if (m_estilo == e) return;
    m_estilo = e;
    emit mudou();
}

QString Controle::enderecoDoSistema(const QByteArray &dispositivo, const QString &sys)
{
    if (!dispositivo.startsWith("/dev/input/event")) return {};
    const QString d = sys + "/class/input/" + QString::fromLatin1(dispositivo.mid(11)) + "/device/";
    auto ler = [&](const char *a) { QFile f(d + a); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed().toUpper() : QString(); };
    static const QRegularExpression mac("^([0-9A-F]{2}:){5}[0-9A-F]{2}$");
    const QString e = ler("uniq");
    return ler("id/bustype") == "0005" && mac.match(e).hasMatch() ? e : QString();      // 0005 = Bluetooth
}

QString Controle::semFio() const
{
    auto *c = m_abertos.value(m_ultimo, m_abertos.isEmpty() ? nullptr : *m_abertos.cbegin());
    return c ? enderecoDoSistema(SDL_GameControllerPath(c)) : QString();
}

// Controles sem botão central: Select e Start juntos.
void Controle::iniciarGuia()
{
    for (auto *c : std::as_const(m_abertos))
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK) && SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START)) {
            m_guia.start();
            return;
        }
}

int Controle::reservar(const QByteArray &dispositivo, bool sim)
{
    if (!dispositivo.startsWith("/dev/input/event")) return 0;
    int n = 0;
    // A reserva vale por descritor aberto, então precisa ser feita no que a SDL está lendo.
    const QDir fds("/proc/self/fd");
    for (const QString &f : fds.entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
        char alvo[256];
        const ssize_t t = ::readlink(QFile::encodeName(fds.filePath(f)).constData(), alvo, sizeof alvo);
        if (t > 0 && QByteArray(alvo, t) == dispositivo && ::ioctl(f.toInt(), EVIOCGRAB, sim ? 1 : 0) == 0) ++n;
    }
    return n;
}

void Controle::definirExclusivo(bool e)
{
    if (m_querExclusivo == e) return;
    m_querExclusivo = e;
    m_tentativas = 0;
    m_troca.start();
    emit exclusivoMudou();
}

void Controle::aplicarExclusivo()
{
    // Espera soltar os botões: senão o jogo ficaria achando que um deles continua apertado
    // (ou receberia o "soltar" do botão que fechou o painel). No máximo um segundo.
    if (++m_tentativas < 40)
        for (auto *c : std::as_const(m_abertos))
            for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
                if (SDL_GameControllerGetButton(c, SDL_GameControllerButton(b))) return;
    m_troca.stop();
    // Vale sempre para todos os ligados, sem confiar em uma lembrança do que foi feito antes: um controle que apareceu
    // com o painel aberto fazia o launcher achar que nada estava reservado, e o jogo nunca mais recebia os botões.
    for (auto *c : std::as_const(m_abertos))
        if (const char *d = SDL_GameControllerPath(c)) reservar(d, m_querExclusivo);
}

int Controle::bateriaDoSistema(const QByteArray &dispositivo, const QString &sys)
{
    const QString evento = QString::fromLatin1(dispositivo).section('/', -1);
    if (!evento.startsWith("event")) return -1;
    const QDir p(sys + "/class/input/" + evento + "/device/device/power_supply");
    for (const QString &n : p.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile f(p.filePath(n + "/capacity"));
        bool ok = false;
        const int v = f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toInt(&ok) : 0;
        if (ok) return v;
    }
    return -1;
}

void Controle::atualizarBateria()
{
    int b = -1;
    const char *dispositivo = m_abertos.isEmpty() ? nullptr : SDL_GameControllerPath(m_abertos.begin().value());
    if (const int pct = dispositivo ? bateriaDoSistema(dispositivo) : -1; pct >= 0) {
        b = pct <= 5 ? 0 : (pct + 24) / 25;
    } else if (!m_abertos.isEmpty()) {
        const auto n = SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(m_abertos.begin().value()));
        if (n >= SDL_JOYSTICK_POWER_EMPTY && n <= SDL_JOYSTICK_POWER_FULL) b = n + 1;
    }
    if (b == m_bateria) return;
    m_bateria = b;
    emit mudou();
}

void Controle::definirMouse(bool m)
{
    if (m_mouse == m) return;
    m_mouse = m;
    m_restoX = m_restoY = m_rolagem = 0;
    m_passo.invalidate();
    if (m) {
        m_direcao.clear();
        m_repetindo = 0;
        m_repeticao.stop();
        m_relogioMouse.start(8);
    } else {
        m_relogioMouse.stop();
        m_segurarB.stop();
    }
    emit exclusivoMudou();
}

// Curva suave: perto do centro é bem devagar, para acertar alvos pequenos; só no limite chega à velocidade escolhida.
static double velocidade(int v)
{
    constexpr int zona = 5000;
    if (qAbs(v) < zona) return 0;
    const double n = double(qAbs(v) - zona) / (32767 - zona);
    return (v < 0 ? -1 : 1) * (0.25 * n + 0.75 * n * n * n);
}

void Controle::passoMouse()
{
    double x = 0, y = 0, rolar = 0;
    bool fino = false;
    for (auto *c : std::as_const(m_abertos)) {
        x += velocidade(SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX));
        y += velocidade(SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY));
        rolar += velocidade(SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTY));
        fino |= SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000;    // LT: precisão
    }
    // Pelo tempo que passou, e não por passo: assim a velocidade não muda se o PC estiver ocupado.
    const double dt = m_passo.isValid() ? std::min(m_passo.nsecsElapsed() / 1e9, 0.05) : 0.008;
    m_passo.start();
    const QScreen *tela = QGuiApplication::primaryScreen();
    const double px = m_velocidade * dt * (fino ? 0.35 : 1) * (tela ? tela->size().height() * tela->devicePixelRatio() / 1080.0 : 1);
    m_restoX += x * px;
    m_restoY += y * px;
    const int dx = int(m_restoX), dy = int(m_restoY);
    m_restoX -= dx;
    m_restoY -= dy;
    if (dx || dy) emit moverMouse(dx, dy);
    m_rolagem += rolar * dt * 14;
    while (qAbs(m_rolagem) >= 1) {
        const int b = m_rolagem > 0 ? 5 : 4;
        emit botaoMouse(b, true);
        emit botaoMouse(b, false);
        m_rolagem += m_rolagem > 0 ? -1 : 1;
    }
}

void Controle::botaoComoMouse(int b, bool apertado)
{
    // Símbolos de tecla do X11
    constexpr quint32 ESC = 0xff1b, CIMA = 0xff52, BAIXO = 0xff54, ESQ = 0xff51, DIR = 0xff53, TAB = 0xff09, ENTER = 0xff0d, VOLTAR = 0x1008ff26;   // o último é a tecla "página anterior" dos teclados
    switch (b) {
    case SDL_CONTROLLER_BUTTON_A: emit botaoMouse(1, apertado); return;
    case SDL_CONTROLLER_BUTTON_X: emit botaoMouse(3, apertado); return;
    default: break;
    }
    // Start só vale ao soltar: junto com Select ele abre o Painel Rápido.
    if (b == SDL_CONTROLLER_BUTTON_START && !apertado && !m_guiaApertado) {
        for (auto *c : std::as_const(m_abertos)) if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK)) return;
        emit teclaMouse(ENTER);
        return;
    }
    if (b == SDL_CONTROLLER_BUTTON_B && m_bSegura && !m_bFecha) {
        if (apertado) m_segurarB.start();
        else if (m_segurarB.isActive()) { m_segurarB.stop(); emit teclaMouse(ESC); }     // foi só um toque
        return;
    }
    if (!apertado) return;
    switch (b) {
    case SDL_CONTROLLER_BUTTON_B: if (m_bFecha) emit fecharPedido(); else emit teclaMouse(ESC); break;
    case SDL_CONTROLLER_BUTTON_Y: if (m_yTeclado) emit tecladoPedido(); else emit teclaMouse(ENTER); break;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: emit teclaMouse(VOLTAR); break;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: emit teclaMouse(TAB); break;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: emit teclaMouse(CIMA); break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: emit teclaMouse(BAIXO); break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: emit teclaMouse(ESQ); break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: emit teclaMouse(DIR); break;
    default: break;
    }
}
