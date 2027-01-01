#include "terminal.h"
#include <QClipboard>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static constexpr int HISTORICO = 4000;
static const QColor TEXTO("#dbe6ee"), FUNDO("#0a121a");
// As 16 cores básicas, no tom da interface.
static const QColor CORES[16] = {QColor("#1a2733"), QColor("#ff7b7b"), QColor("#4bd488"), QColor("#f4c04f"), QColor("#5aa5f0"), QColor("#c792ea"), QColor("#4fcbe2"), QColor("#c9d5de"),
                                 QColor("#5b6d7c"), QColor("#ff9c9c"), QColor("#7be6a9"), QColor("#ffd57e"), QColor("#86c0ff"), QColor("#ddb3f7"), QColor("#8be3f2"), QColor("#ffffff")};

Terminal::Terminal(const QProcessEnvironment &ambiente, QObject *pai) : QObject(pai), m_ambiente(ambiente)
{
    m_pintura.setSingleShot(true);
    m_pintura.setInterval(16);
    connect(&m_pintura, &QTimer::timeout, this, &Terminal::pintar);
    m_estado.setInterval(300);
    connect(&m_estado, &QTimer::timeout, this, &Terminal::conferir);

    m_vt = vterm_new(m_linhas, m_colunas);
    vterm_set_utf8(m_vt, 1);
    VTermState *e = vterm_obtain_state(m_vt);
    auto cor = [](const QColor &c) { VTermColor v; vterm_color_rgb(&v, uint8_t(c.red()), uint8_t(c.green()), uint8_t(c.blue())); return v; };
    const VTermColor t = cor(TEXTO), f = cor(FUNDO);
    vterm_state_set_default_colors(e, &t, &f);
    for (int i = 0; i < 16; ++i) { const VTermColor c = cor(CORES[i]); vterm_state_set_palette_color(e, i, &c); }
    m_tela = vterm_obtain_screen(m_vt);
    static const VTermScreenCallbacks cb = [] {
        VTermScreenCallbacks c{};
        c.damage = aoDanificar;
        c.movecursor = aoMoverCursor;
        c.settermprop = aoMudar;
        c.sb_pushline = aoGuardarLinha;
        c.sb_popline = aoDevolverLinha;
        return c;
    }();
    vterm_screen_set_callbacks(m_tela, &cb, this);
    vterm_screen_enable_altscreen(m_tela, 1);
    vterm_screen_set_damage_merge(m_tela, VTERM_DAMAGE_SCREEN);
    vterm_output_set_callback(m_vt, aoResponder, this);
    vterm_screen_reset(m_tela, 1);
}

Terminal::~Terminal()
{
    encerrar();
    vterm_free(m_vt);
}

void Terminal::iniciar()
{
    if (ativo()) return;
    vterm_screen_reset(m_tela, 1);
    m_historico.clear();
    m_rolagem = 0;
    m_titulo.clear();

    const passwd *u = getpwuid(getuid());
    QString shell = m_ambiente.value("SHELL", u && u->pw_shell ? QString::fromLocal8Bit(u->pw_shell) : QString());
    if (!QFileInfo(shell).isExecutable()) shell = "/bin/bash";
    QProcessEnvironment e = m_ambiente;
    e.insert("TERM", "xterm-256color");
    e.insert("COLORTERM", "truecolor");
    e.insert("SHELL", shell);
    for (const char *x : {"COLUMNS", "LINES"}) e.remove(x);
    // Tudo é preparado antes do fork: depois dele só dá para chamar o que é seguro.
    const QByteArray prog = shell.toLocal8Bit(), casa = qgetenv("HOME");
    QList<QByteArray> vars;
    for (const QString &s : e.toStringList()) vars << s.toLocal8Bit();
    QVector<char *> env;
    for (QByteArray &v : vars) env << v.data();
    env << nullptr;
    char login[] = "-l";
    char *args[] = {const_cast<char *>(prog.constData()), login, nullptr};
    winsize t{};
    t.ws_row = ushort(m_linhas);
    t.ws_col = ushort(m_colunas);

    const pid_t p = forkpty(&m_mestre, nullptr, nullptr, &t);
    if (p == 0) {
        for (int s = 1; s < 32; ++s) signal(s, SIG_DFL);
        sigset_t nada;
        sigemptyset(&nada);
        sigprocmask(SIG_SETMASK, &nada, nullptr);
        syscall(SYS_close_range, 3u, ~0u, 0u);
        if (!casa.isEmpty() && chdir(casa.constData()) != 0) {}
        execve(prog.constData(), args, env.data());
        _exit(127);
    }
    if (p < 0) { m_mestre = -1; m_erro = tr("Não foi possível abrir o terminal: %1").arg(QString::fromLocal8Bit(strerror(errno))); emit mudou(); return; }
    m_erro.clear();
    m_pid = p;
    fcntl(m_mestre, F_SETFL, fcntl(m_mestre, F_GETFL) | O_NONBLOCK);
    fcntl(m_mestre, F_SETFD, FD_CLOEXEC);
    m_aviso = new QSocketNotifier(m_mestre, QSocketNotifier::Read, this);
    connect(m_aviso, &QSocketNotifier::activated, this, &Terminal::ler);
    m_estado.start();
    emit mudou();
    emit pintar();
}

void Terminal::ler()
{
    char b[65536];
    for (int voltas = 0; voltas < 8; ++voltas) {
        const ssize_t n = ::read(m_mestre, b, sizeof b);
        if (n > 0) {
            vterm_input_write(m_vt, b, size_t(n));
            vterm_screen_flush_damage(m_tela);
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
        encerrar();   // o shell saiu
        emit acabou();
        return;
    }
    if (!m_pintura.isActive()) m_pintura.start();
}

void Terminal::encerrar()
{
    if (m_mestre < 0) return;
    delete std::exchange(m_aviso, nullptr);
    m_estado.stop();
    ::close(std::exchange(m_mestre, -1));   // fechar o pseudoterminal manda SIGHUP para o que está nele
    if (m_pid > 0) {
        ::kill(m_pid, SIGHUP);
        for (int i = 0; i < 20 && ::waitpid(m_pid, nullptr, WNOHANG) == 0; ++i) {
            if (i == 15) ::kill(m_pid, SIGKILL);
            usleep(10000);
        }
    }
    m_pid = 0;
    m_saida.clear();
    m_ocupado = m_semEco = false;
    emit mudou();
    emit pintar();
}

void Terminal::conferir()
{
    if (m_mestre < 0) return;
    if (!m_saida.isEmpty()) enviar(nullptr, 0);
    const pid_t frente = tcgetpgrp(m_mestre);
    const bool ocupado = frente > 0 && frente != m_pid;
    termios t{};
    // Leitura de senha: sem eco, mas ainda lendo linha por linha. Programas de tela cheia desligam os dois.
    const bool semEco = tcgetattr(m_mestre, &t) == 0 && !(t.c_lflag & ECHO) && (t.c_lflag & ICANON);
    if (ocupado == m_ocupado && semEco == m_semEco) return;
    m_ocupado = ocupado;
    m_semEco = semEco;
    emit mudou();
}

void Terminal::enviar(const char *b, size_t n)
{
    if (m_mestre < 0) return;
    if (n) m_saida.append(b, qsizetype(n));
    while (!m_saida.isEmpty()) {
        const ssize_t e = ::write(m_mestre, m_saida.constData(), size_t(m_saida.size()));
        if (e <= 0) break;   // cheio: o relógio tenta de novo
        m_saida.remove(0, e);
    }
}

void Terminal::escrever(const QString &texto)
{
    if (texto.isEmpty()) return;
    m_rolagem = 0;
    const QByteArray b = texto.toUtf8();
    enviar(b.constData(), size_t(b.size()));
}

bool Terminal::executar(const QString &comando)
{
    if (!ativo()) iniciar();
    conferir();
    if (m_ocupado) return false;
    // Ctrl+U apaga o que estivesse digitado pela metade.
    escrever("\x15" + comando + "\r");
    return true;
}

QVariantList Terminal::atalhos() const
{
    QVariantList l;
    const auto tem = [](const char *p) { return !QStandardPaths::findExecutable(p).isEmpty(); };
    auto por = [&](const QString &n, const QString &c, const QString &g) { l << QVariantMap{{"nome", n}, {"comando", c}, {"glifo", g}}; };
    if (tem("ujust")) por(tr("Atualizar o sistema"), "ujust update", "atualizar");
    else if (tem("rpm-ostree")) por(tr("Atualizar o sistema"), "rpm-ostree upgrade", "atualizar");
    else if (tem("pacman")) por(tr("Atualizar o sistema"), "sudo pacman -Syu", "atualizar");
    else if (tem("dnf")) por(tr("Atualizar o sistema"), "sudo dnf upgrade", "atualizar");
    else if (tem("apt")) por(tr("Atualizar o sistema"), "sudo apt update && sudo apt upgrade", "atualizar");
    if (tem("btop")) por(tr("Ver o que está usando o PC"), "btop", "engrenagem");
    else if (tem("htop")) por(tr("Ver o que está usando o PC"), "htop", "engrenagem");
    else if (tem("top")) por(tr("Ver o que está usando o PC"), "top", "engrenagem");
    if (tem("fastfetch")) por(tr("Informações do sistema"), "fastfetch", "info");
    if (tem("journalctl")) por(tr("Erros desde que o PC ligou"), "journalctl -b -p err --no-pager | tail -n 60", "alerta");
    return l;
}

void Terminal::colar()
{
    vterm_keyboard_start_paste(m_vt);
    escrever(QGuiApplication::clipboard()->text().replace("\r\n", "\r").replace('\n', '\r'));
    vterm_keyboard_end_paste(m_vt);
}

void Terminal::tecla(int k, int mods, const QString &texto)
{
    m_rolagem = 0;
    int m = VTERM_MOD_NONE;
    if (mods & Qt::ShiftModifier) m |= VTERM_MOD_SHIFT;
    if (mods & Qt::AltModifier) m |= VTERM_MOD_ALT;
    if (mods & Qt::ControlModifier) m |= VTERM_MOD_CTRL;
    static const QHash<int, VTermKey> especiais{
        {Qt::Key_Return, VTERM_KEY_ENTER}, {Qt::Key_Enter, VTERM_KEY_ENTER}, {Qt::Key_Select, VTERM_KEY_ENTER}, {Qt::Key_Tab, VTERM_KEY_TAB}, {Qt::Key_Backtab, VTERM_KEY_TAB},
        {Qt::Key_Backspace, VTERM_KEY_BACKSPACE}, {Qt::Key_Escape, VTERM_KEY_ESCAPE}, {Qt::Key_Back, VTERM_KEY_ESCAPE}, {Qt::Key_Up, VTERM_KEY_UP}, {Qt::Key_Down, VTERM_KEY_DOWN},
        {Qt::Key_Left, VTERM_KEY_LEFT}, {Qt::Key_Right, VTERM_KEY_RIGHT}, {Qt::Key_Insert, VTERM_KEY_INS}, {Qt::Key_Delete, VTERM_KEY_DEL},
        {Qt::Key_Home, VTERM_KEY_HOME}, {Qt::Key_End, VTERM_KEY_END}, {Qt::Key_PageUp, VTERM_KEY_PAGEUP}, {Qt::Key_PageDown, VTERM_KEY_PAGEDOWN}};
    if (especiais.contains(k)) vterm_keyboard_key(m_vt, especiais[k], VTermModifier(k == Qt::Key_Backtab ? m | VTERM_MOD_SHIFT : m));
    else if (k >= Qt::Key_F1 && k <= Qt::Key_F12) vterm_keyboard_key(m_vt, VTermKey(VTERM_KEY_FUNCTION(k - Qt::Key_F1 + 1)), VTermModifier(m));
    else if ((m & VTERM_MOD_CTRL) && k > 0x1f && k < 0x7f) vterm_keyboard_unichar(m_vt, uint32_t(QChar(k).toLower().unicode()), VTermModifier(m & ~VTERM_MOD_SHIFT));
    else for (const uint c : texto.toUcs4()) if (c >= 32) vterm_keyboard_unichar(m_vt, c, VTermModifier(m & VTERM_MOD_ALT));
}

void Terminal::rolar(int linhas)
{
    // Em programas de tela cheia não há histórico: a rolagem vira setas, como nos outros terminais.
    if (m_alternativa) { for (int i = 0; i < qAbs(linhas); ++i) tecla(linhas > 0 ? Qt::Key_Up : Qt::Key_Down, 0, {}); return; }
    m_rolagem = std::clamp(m_rolagem + linhas, 0, int(m_historico.size()));
    emit pintar();
}

void Terminal::redimensionar(int colunas, int linhas)
{
    colunas = std::clamp(colunas, 20, 400);
    linhas = std::clamp(linhas, 5, 200);
    if (colunas == m_colunas && linhas == m_linhas) return;
    m_colunas = colunas;
    m_linhas = linhas;
    vterm_set_size(m_vt, linhas, colunas);
    if (m_mestre >= 0) {
        winsize t{};
        t.ws_row = ushort(linhas);
        t.ws_col = ushort(colunas);
        ioctl(m_mestre, TIOCSWINSZ, &t);
    }
    emit pintar();
}

Terminal::Celula Terminal::converter(const VTermScreenCell &c) const
{
    Celula s;
    for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && c.chars[i] && c.chars[i] != uint32_t(-1); ++i) s.texto += QString::fromUcs4(reinterpret_cast<const char32_t *>(&c.chars[i]), 1);
    auto cor = [this](VTermColor v) { vterm_screen_convert_color_to_rgb(m_tela, &v); return QColor(v.rgb.red, v.rgb.green, v.rgb.blue); };
    s.cor = cor(c.fg);
    s.fundo = cor(c.bg);
    if (c.attrs.reverse) std::swap(s.cor, s.fundo);
    if (c.attrs.conceal) s.texto.clear();
    s.negrito = c.attrs.bold;
    s.italico = c.attrs.italic;
    s.sublinhado = c.attrs.underline;
    s.largura = std::max<int>(1, c.width);
    return s;
}

Terminal::Celula Terminal::celula(int linha, int coluna) const
{
    const int l = linha - m_rolagem;
    if (l < 0) {
        const auto &h = m_historico[m_historico.size() + l];
        return coluna < h.size() ? converter(h[coluna]) : Celula{{}, TEXTO, FUNDO};
    }
    VTermScreenCell c{};
    vterm_screen_get_cell(m_tela, {l, coluna}, &c);
    return converter(c);
}

bool Terminal::cursor(int *linha, int *coluna) const
{
    *linha = m_cursor.row + m_rolagem;
    *coluna = m_cursor.col;
    return m_visivel && ativo() && *linha < m_linhas;
}

QString Terminal::tela() const
{
    QString s;
    for (int l = 0; l < m_linhas; ++l) {
        QString x;
        for (int c = 0; c < m_colunas; ++c) { const Celula k = celula(l, c); x += k.texto.isEmpty() ? QString(" ") : k.texto; }
        while (x.endsWith(' ')) x.chop(1);
        s += x + '\n';
    }
    return s;
}

int Terminal::aoDanificar(VTermRect, void *) { return 1; }
int Terminal::aoMoverCursor(VTermPos p, VTermPos, int visivel, void *u) { auto *t = static_cast<Terminal *>(u); t->m_cursor = p; Q_UNUSED(visivel) return 1; }
void Terminal::aoResponder(const char *b, size_t n, void *u) { static_cast<Terminal *>(u)->enviar(b, n); }

int Terminal::aoMudar(VTermProp p, VTermValue *v, void *u)
{
    auto *t = static_cast<Terminal *>(u);
    if (p == VTERM_PROP_CURSORVISIBLE) t->m_visivel = v->boolean;
    else if (p == VTERM_PROP_ALTSCREEN) { t->m_alternativa = v->boolean; t->m_rolagem = 0; }
    else if (p == VTERM_PROP_TITLE) {
        const QString parte = QString::fromUtf8(v->string.str, int(v->string.len));
        t->m_titulo = (v->string.initial ? QString() : t->m_titulo) + parte;
        if (v->string.final) emit t->mudou();
    }
    return 1;
}

int Terminal::aoGuardarLinha(int n, const VTermScreenCell *c, void *u)
{
    auto *t = static_cast<Terminal *>(u);
    t->m_historico.append(QVector<VTermScreenCell>(c, c + n));
    if (t->m_historico.size() > HISTORICO) t->m_historico.removeFirst();
    else if (t->m_rolagem) ++t->m_rolagem;   // quem está lendo o histórico não é empurrado
    return 1;
}

int Terminal::aoDevolverLinha(int n, VTermScreenCell *c, void *u)
{
    auto *t = static_cast<Terminal *>(u);
    if (t->m_historico.isEmpty()) return 0;
    const auto h = t->m_historico.takeLast();
    for (int i = 0; i < n; ++i) {
        if (i < h.size()) { c[i] = h[i]; continue; }
        c[i] = VTermScreenCell{};
        c[i].width = 1;
        if (!h.isEmpty()) { c[i].fg = h.last().fg; c[i].bg = h.last().bg; }
    }
    return 1;
}

// ---- Desenho ----
TelaTerminal::TelaTerminal(QQuickItem *pai) : QQuickPaintedItem(pai)
{
    setFlag(ItemAcceptsInputMethod);   // acentos do teclado físico
    setAcceptedMouseButtons(Qt::NoButton);
    setFillColor(FUNDO);
    ajustar();
}

void TelaTerminal::definirTerminal(Terminal *t)
{
    if (m_terminal == t) return;
    if (m_terminal) m_terminal->disconnect(this);
    m_terminal = t;
    if (t) connect(t, &Terminal::pintar, this, [this] { update(); });
    ajustar();
    emit mudou();
}

void TelaTerminal::definirLetra(qreal l) { if (l == m_letra || l < 6) return; m_letra = l; ajustar(); emit mudou(); }
void TelaTerminal::definirDigitando(bool d) { if (d == m_digitando) return; m_digitando = d; update(); emit mudou(); }

void TelaTerminal::ajustar()
{
    m_fonte = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_fonte.setPixelSize(qRound(m_letra));
    m_fonte.setStyleHint(QFont::Monospace);
    m_fonte.setLetterSpacing(QFont::AbsoluteSpacing, 0);
    m_fonte.setKerning(false);
    const QFontMetricsF f(m_fonte);
    // Cada letra ocupa um número inteiro de pixels, senão as colunas desalinham.
    m_lc = std::max(4, qRound(f.horizontalAdvance('0')));
    m_fonte.setLetterSpacing(QFont::AbsoluteSpacing, m_lc - f.horizontalAdvance('0'));
    m_ac = qCeil(f.height() * 1.08);
    m_base = qRound((m_ac - f.height()) / 2 + f.ascent());
    if (m_terminal && width() > 40 && height() > 40) m_terminal->redimensionar(int(width()) / m_lc, int(height()) / m_ac);
    update();
}

void TelaTerminal::geometryChange(const QRectF &n, const QRectF &v)
{
    QQuickPaintedItem::geometryChange(n, v);
    if (n.size() != v.size()) ajustar();
}

void TelaTerminal::wheelEvent(QWheelEvent *e)
{
    if (m_terminal) m_terminal->rolar(e->angleDelta().y() > 0 ? 3 : -3);
    e->accept();
}

void TelaTerminal::inputMethodEvent(QInputMethodEvent *e)
{
    if (m_terminal && m_digitando) m_terminal->escrever(e->commitString());
    e->accept();
}

QVariant TelaTerminal::inputMethodQuery(Qt::InputMethodQuery q) const
{
    return q == Qt::ImEnabled ? QVariant(m_digitando) : QQuickPaintedItem::inputMethodQuery(q);
}

void TelaTerminal::paint(QPainter *p)
{
    if (!m_terminal) return;
    p->setRenderHint(QPainter::TextAntialiasing);
    QFont f = m_fonte;
    for (int l = 0; l < m_terminal->linhas(); ++l) {
        // Junta letras vizinhas de mesmo estilo: bem mais rápido do que desenhar uma a uma.
        QString texto;
        Terminal::Celula estilo;
        int inicio = 0;
        auto soltar = [&](int fim) {
            if (fim <= inicio) return;
            const QRect r(inicio * m_lc, l * m_ac, (fim - inicio) * m_lc, m_ac);
            if (estilo.fundo != FUNDO) p->fillRect(r, estilo.fundo);
            if (!texto.trimmed().isEmpty() || estilo.sublinhado) {
                f.setBold(estilo.negrito);
                f.setItalic(estilo.italico);
                f.setUnderline(estilo.sublinhado);
                p->setFont(f);
                p->setPen(estilo.cor);
                p->drawText(r.x(), r.y() + m_base, texto);
            }
            texto.clear();
        };
        for (int c = 0; c < m_terminal->colunas();) {
            const Terminal::Celula k = m_terminal->celula(l, c);
            const bool simples = k.texto.isEmpty() || (k.texto.size() == 1 && k.texto[0].unicode() < 0x250);
            if (c == inicio) estilo = k;
            else if (!simples || k.cor != estilo.cor || k.fundo != estilo.fundo || k.negrito != estilo.negrito || k.sublinhado != estilo.sublinhado || k.italico != estilo.italico) { soltar(c); inicio = c; estilo = k; }
            texto += k.texto.isEmpty() ? QString(" ") : k.texto;
            c += k.largura;
            if (!simples) { soltar(c); inicio = c; }   // desenhos, emojis: cada um na sua coluna
        }
        soltar(m_terminal->colunas());
    }
    int l, c;
    if (!m_terminal->cursor(&l, &c)) return;
    const QRect r(c * m_lc, l * m_ac, m_lc, m_ac);
    if (!m_digitando) { p->setPen(QColor("#4fcbe2")); p->drawRect(r.adjusted(0, 0, -1, -1)); return; }
    p->fillRect(r, QColor("#4fcbe2"));
    const Terminal::Celula k = m_terminal->celula(l, c);
    p->setFont(m_fonte);
    p->setPen(FUNDO);
    p->drawText(r.x(), r.y() + m_base, k.texto);
}
