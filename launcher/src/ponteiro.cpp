#include "ponteiro.h"
#include <cstring>
#include <fcntl.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>

QString Ponteiro::nome() { return QStringLiteral(NOME_SISTEMA " (controle como mouse)"); }

Ponteiro::~Ponteiro()
{
    for (int fd : {m_fd, m_teclas}) {
        if (fd < 0) continue;
        ::ioctl(fd, UI_DEV_DESTROY);
        ::close(fd);
    }
}

int Ponteiro::criar(bool teclado)
{
    const int fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    bool ok = ::ioctl(fd, UI_SET_EVBIT, EV_KEY) == 0;
    if (teclado) {
        for (int k = 1; k < 248 && ok; ++k) ok = ::ioctl(fd, UI_SET_KEYBIT, k) == 0;
    } else {
        ok = ok && ::ioctl(fd, UI_SET_EVBIT, EV_REL) == 0;
        for (int b : {BTN_LEFT, BTN_RIGHT, BTN_MIDDLE, BTN_SIDE, BTN_EXTRA}) ok = ok && ::ioctl(fd, UI_SET_KEYBIT, b) == 0;
        for (int r : {REL_X, REL_Y, REL_WHEEL}) ok = ok && ::ioctl(fd, UI_SET_RELBIT, r) == 0;
    }
    uinput_setup s{};
    s.id.bustype = BUS_VIRTUAL;
    std::strncpy(s.name, teclado ? NOME_SISTEMA " (teclado na tela)" : nome().toUtf8().constData(), sizeof s.name - 1);
    ok = ok && ::ioctl(fd, UI_DEV_SETUP, &s) == 0 && ::ioctl(fd, UI_DEV_CREATE) == 0;
    if (ok) return fd;
    ::close(fd);
    return -1;
}

bool Ponteiro::abrir()
{
    if (!m_tentou) { m_tentou = true; m_fd = criar(false); }
    return pronto();
}

bool Ponteiro::abrirTeclado()
{
    if (!m_tentouTeclas) { m_tentouTeclas = true; m_teclas = criar(true); }
    return m_teclas >= 0;
}

void Ponteiro::enviar(int fd, int tipo, int codigo, int valor)
{
    input_event e{};
    e.type = __u16(tipo);
    e.code = __u16(codigo);
    e.value = valor;
    [[maybe_unused]] const ssize_t n = ::write(fd, &e, sizeof e);
}

void Ponteiro::mover(int dx, int dy)
{
    if (dx) enviar(m_fd, EV_REL, REL_X, dx);
    if (dy) enviar(m_fd, EV_REL, REL_Y, dy);
    enviar(m_fd, EV_SYN, SYN_REPORT, 0);
}

void Ponteiro::botao(int b, bool apertado)
{
    if (b == 4 || b == 5) { if (!apertado) return; enviar(m_fd, EV_REL, REL_WHEEL, b == 4 ? 1 : -1); }
    else enviar(m_fd, EV_KEY, b == 3 ? BTN_RIGHT : b == 2 ? BTN_MIDDLE : b == 8 ? BTN_SIDE : b == 9 ? BTN_EXTRA : BTN_LEFT, apertado);
    enviar(m_fd, EV_SYN, SYN_REPORT, 0);
}

void Ponteiro::tecla(int codigoX11, bool shift, bool altgr)
{
    auto uma = [this](int k, bool aperta) { enviar(m_teclas, EV_KEY, k, aperta); enviar(m_teclas, EV_SYN, SYN_REPORT, 0); };
    const int k = codigoX11 - 8;     // o X11 numera as teclas 8 acima do kernel
    if (k < 1 || k > 247) return;
    if (shift) uma(KEY_LEFTSHIFT, true);
    if (altgr) uma(KEY_RIGHTALT, true);
    uma(k, true);
    uma(k, false);
    if (altgr) uma(KEY_RIGHTALT, false);
    if (shift) uma(KEY_LEFTSHIFT, false);
}
