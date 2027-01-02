#include "janelas.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <algorithm>
#include <cmath>
#include <QSet>
#include <QSocketNotifier>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <xcb/xcb.h>
#include <xcb/xcb_aux.h>
#include <xcb/xcb_keysyms.h>
#include <xcb/xtest.h>
#include <X11/keysym.h>

Janelas::Janelas(QObject *pai) : QObject(pai)
{
    m_gamescope = qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY") || qgetenv("XDG_CURRENT_DESKTOP") == "gamescope";
    m_wayland = !m_gamescope && qEnvironmentVariableIsSet("WAYLAND_DISPLAY");
    const bool emJanela = QCoreApplication::arguments().contains("--janela");
    if (!m_gamescope && m_kwin.iniciar(emJanela ? QStringList() : QStringList{NOME_SISTEMA, tr("Painel Rápido")})) {
        m_semBorda = !emJanela;
        connect(&m_kwin, &Kwin::mudou, this, &Janelas::frenteMudou);
        connect(&m_kwin, &Kwin::minimizadasMudaram, this, [this] { ++m_vezMinimizadas; emit minimizadasMudaram(); });
    }
    if (QGuiApplication::platformName() != "xcb") return;
    int tela = 0;
    m_x = xcb_connect(nullptr, &tela);
    if (!m_x || xcb_connection_has_error(m_x)) {
        if (m_x) xcb_disconnect(m_x);
        m_x = nullptr;
        return;
    }
    auto it = xcb_setup_roots_iterator(xcb_get_setup(m_x));
    for (int i = 0; i < tela && it.rem; ++i) xcb_screen_next(&it);
    m_raiz = it.data->root;
    const auto *ext = xcb_get_extension_data(m_x, &xcb_test_id);
    m_xtest = ext && ext->present;
    capturarAtalho();
    xcb_key_symbols_t *s = xcb_key_symbols_alloc(m_x);
    if (xcb_keycode_t *t = xcb_key_symbols_get_keycode(s, XK_Shift_L)) { m_shift = *t; free(t); }
    xcb_key_symbols_free(s);
    m_digita.setSingleShot(true);
    connect(&m_vigia, &QTimer::timeout, this, &Janelas::olharMouse);
    connect(&m_digita, &QTimer::timeout, this, &Janelas::proximaTecla);
    m_aviso = new QSocketNotifier(xcb_get_file_descriptor(m_x), QSocketNotifier::Read, this);
    connect(m_aviso, &QSocketNotifier::activated, this, &Janelas::lerEventos);
}

Janelas::~Janelas()
{
    if (!m_x) return;
    // Nenhuma tecla pode ficar apertada para trás.
    for (const Passo &p : std::as_const(m_passos)) if (!p.aperta) mandar(p);
    // Devolve as teclas emprestadas.
    const xcb_keysym_t nada[2] = {XCB_NO_SYMBOL, XCB_NO_SYMBOL};
    for (const auto &[k, simbolo] : std::as_const(m_emprestadas)) { Q_UNUSED(simbolo) xcb_change_keyboard_mapping(m_x, 1, k, 2, nada); }
    xcb_aux_sync(m_x);
    xcb_disconnect(m_x);
}

quint32 Janelas::atomo(const char *nome) const
{
    auto *r = xcb_intern_atom_reply(m_x, xcb_intern_atom(m_x, 0, uint16_t(strlen(nome)), nome), nullptr);
    const quint32 a = r ? r->atom : 0;
    free(r);
    return a;
}

void Janelas::propriedade(quint32 janela, const char *nome, quint32 valor)
{
    xcb_change_property(m_x, XCB_PROP_MODE_REPLACE, janela, atomo(nome), XCB_ATOM_CARDINAL, 32, 1, &valor);
}

void Janelas::capturarAtalho()
{
    xcb_key_symbols_t *s = xcb_key_symbols_alloc(m_x);
    if (xcb_keycode_t *teclas = xcb_key_symbols_get_keycode(s, XK_Home)) {
        for (const xcb_keycode_t *t = teclas; *t != XCB_NO_SYMBOL; ++t)
            // Num Lock e Caps Lock contam como modificadores no X11.
            for (uint16_t trava : {0, int(XCB_MOD_MASK_LOCK), int(XCB_MOD_MASK_2), int(XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2)})
                xcb_grab_key(m_x, 0, m_raiz, uint16_t(XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | trava), *t, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
        free(teclas);
    }
    xcb_key_symbols_free(s);
    xcb_flush(m_x);
}

void Janelas::lerEventos()
{
    while (xcb_generic_event_t *e = xcb_poll_for_event(m_x)) {
        if ((e->response_type & 0x7f) == XCB_KEY_PRESS) {
            const uint16_t mod = reinterpret_cast<xcb_key_press_event_t *>(e)->state;
            if (mod & XCB_MOD_MASK_CONTROL) emit atalho(); else if (mod & XCB_MOD_MASK_1) emit altF4(); else if (m_pegarEsc) emit escapou();
        }
        free(e);
    }
    if (xcb_connection_has_error(m_x)) m_aviso->setEnabled(false);
}

void Janelas::definirPrincipal(QQuickWindow *w)
{
    m_principal = w;
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &Janelas::conferirFoco);
    connect(w, &QWindow::visibleChanged, this, &Janelas::conferirFoco);
    // Quando a janela some, a memória de vídeo dela é devolvida para o jogo.
    w->setPersistentSceneGraph(false);
    w->setPersistentGraphics(false);
}

QRectF Janelas::lugarDoX(const QSize &tela, const QRect &j, int t, QRectF *zona)
{
    if (tela.isEmpty() || j.isEmpty() || t <= 0) return {};
    // Como o Gamescope põe a janela na tela: no meio, ampliada um número inteiro de vezes, ou reduzida se não couber.
    double e = std::min(double(tela.width()) / j.width(), double(tela.height()) / j.height());
    if (e >= 1) e = std::floor(e);
    const double direita = (tela.width() + j.width() * e) / 2, topo = (tela.height() - j.height() * e) / 2, folga = t * 0.16;
    const QRectF r(std::round(direita - t - folga), std::round(topo + folga), t, t);
    if (zona) *zona = QRectF(j.x() + j.width() - (t + folga * 2) / e, j.y(), (t + folga * 2) / e, (t + folga * 2) / e);
    return r;
}

void Janelas::definirVigiarMouse(bool sim)
{
    sim = sim && m_x && m_gamescope;
    if (sim == m_vigia.isActive()) return;
    xcb_key_symbols_t *s = xcb_key_symbols_alloc(m_x);
    if (xcb_keycode_t *t = xcb_key_symbols_get_keycode(s, XK_F4)) {
        for (uint16_t trava : {0, int(XCB_MOD_MASK_LOCK), int(XCB_MOD_MASK_2), int(XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2)}) {
            if (sim) xcb_grab_key(m_x, 0, m_raiz, uint16_t(XCB_MOD_MASK_1 | trava), *t, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
            else xcb_ungrab_key(m_x, *t, m_raiz, uint16_t(XCB_MOD_MASK_1 | trava));
        }
        free(t);
    }
    xcb_key_symbols_free(s);
    xcb_flush(m_x);
    m_mouseEmUso = m_sobreX = m_apertado = m_comecouNoX = false;
    m_ondeMouse = {-1, -1};
    m_lugarX = {};
    m_voltas = 0;
    if (sim) m_vigia.start(100); else m_vigia.stop();
    emit mouseMudou();
}

void Janelas::olharMouse()
{
    auto *p = xcb_query_pointer_reply(m_x, xcb_query_pointer(m_x, m_raiz), nullptr);
    if (!p) return;
    const QPoint onde(p->root_x, p->root_y);
    const bool apertado = p->mask & XCB_BUTTON_MASK_1;
    free(p);
    bool mudou = false;
    // O controle também move o ponteiro: isso não é um mouse.
    if (m_ondeMouse.x() >= 0 && onde != m_ondeMouse && (!m_moveuControle.isValid() || m_moveuControle.elapsed() > 400)) m_moveuMouse.start();
    m_ondeMouse = onde;
    if (const bool uso = m_moveuMouse.isValid() && m_moveuMouse.elapsed() < 8000; uso != m_mouseEmUso) { m_mouseEmUso = uso; mudou = true; }
    if (m_voltas++ % 8 == 0) {
        QRectF zona, lugar;
        if (const quint32 j = janelaNaFrente()) {
            auto *g = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, j), nullptr), *r = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, m_raiz), nullptr);
            if (g && r) lugar = lugarDoX({r->width, r->height}, {g->x, g->y, g->width, g->height}, m_tamanhoX, &zona);
            free(g);
            free(r);
        }
        m_zonaX = zona;
        if (lugar != m_lugarX) { m_lugarX = lugar; mudou = true; }
    }
    const bool sobre = m_zonaX.contains(onde);
    if (sobre != m_sobreX) { m_sobreX = sobre; mudou = true; }
    if (apertado && !m_apertado) m_comecouNoX = sobre;
    const bool clicou = !apertado && m_apertado && m_comecouNoX && sobre;
    m_apertado = apertado;
    // Em cima do X, olha mais depressa, para não perder um clique curto. Parado, quase não gasta.
    m_vigia.setInterval(sobre ? 12 : m_mouseEmUso ? 40 : 150);
    if (mudou) emit mouseMudou();
    if (clicou) { m_comecouNoX = false; emit cliqueNoX(); }
    // As perguntas acima também trazem as teclas que já tinham chegado, e o aviso de que há algo para ler não vem mais.
    lerEventos();
}

void Janelas::conferirFoco()
{
    const bool a = m_principal && m_principal->isVisible() && QGuiApplication::focusWindow() == m_principal;
    if (a == m_ativo) return;
    m_ativo = a;
    emit launcherAtivoMudou();
}

void Janelas::ativar(QWindow *w)
{
    w->raise();
    w->requestActivate();
    if (!m_x) return;
    // Origem 2 ("pager"): os gerenciadores de janelas aceitam mesmo com um jogo em tela cheia.
    xcb_client_message_event_t e{};
    e.response_type = XCB_CLIENT_MESSAGE;
    e.format = 32;
    e.window = xcb_window_t(w->winId());
    e.type = atomo("_NET_ACTIVE_WINDOW");
    e.data.data32[0] = 2;
    xcb_send_event(m_x, 0, m_raiz, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, reinterpret_cast<const char *>(&e));
    xcb_flush(m_x);
}

void Janelas::mostrarLauncher()
{
    if (!m_principal) return;
    // isActive() não serve: em alguns Qt ela responde "sim" quando o foco está no Painel Rápido.
    if (m_principal->isVisible() && QGuiApplication::focusWindow() == m_principal) return;
    // Reabrir a janela é o que a coloca na frente no Gamescope.
    if (m_principal->isVisible() && m_gamescope) m_principal->setVisible(false);
    if (m_escondido) {
        m_escondido = false;
        emit mudou();  // a interface é remontada antes de aparecer
    }
    m_principal->setVisible(true);
    ativar(m_principal);
}

void Janelas::ajustarImagem(const QString &qual, int valor)
{
    static const QHash<QString, const char *> nomes{{"fps", "GAMESCOPE_FPS_LIMIT"}, {"filtro", "GAMESCOPE_SCALING_FILTER"}, {"nitidez", "GAMESCOPE_FSR_SHARPNESS"}};
    if (!m_x || !m_gamescope || !nomes.contains(qual)) return;
    propriedade(m_raiz, nomes[qual], quint32(std::max(0, valor)));
    xcb_flush(m_x);
}

void Janelas::esconderLauncher()
{
    if (!m_principal || m_escondido) return;
    m_principal->setVisible(false);
    m_escondido = true;
    emit mudou();
}

void Janelas::liberarMemoria()
{
    if (m_principal) m_principal->releaseResources();
    malloc_trim(0);
}

void Janelas::abrirPainel(QQuickWindow *w)
{
    if (!w) return;
    w->setPersistentSceneGraph(false);
    w->setPersistentGraphics(false);
    w->create();
    if (m_x && m_gamescope) {
        // Precisa estar marcada antes de aparecer, senão troca de lugar com o jogo por um instante.
        propriedade(quint32(w->winId()), "STEAM_OVERLAY", 1);
        propriedade(quint32(w->winId()), "STEAM_INPUT_FOCUS", 1);
        xcb_flush(m_x);
        xcb_aux_sync(m_x);
    }
    w->setVisible(true);
    if (!m_gamescope) ativar(w);
}

void Janelas::fecharPainel(QQuickWindow *w)
{
    if (!w) return;
    if (m_x && m_gamescope && w->handle()) {
        // Devolve o teclado ao jogo antes de sumir.
        propriedade(quint32(w->winId()), "STEAM_INPUT_FOCUS", 0);
        propriedade(quint32(w->winId()), "STEAM_OVERLAY", 0);
        xcb_aux_sync(m_x);
    }
    w->setVisible(false);
    // O Qt não avisa quando a janela que tinha o foco é destruída.
    connect(w, &QObject::destroyed, this, &Janelas::conferirFoco, Qt::QueuedConnection);
    conferirFoco();
}

bool Janelas::telaVazia() const
{
    if (!m_x || !m_gamescope) return false;
    auto *r = xcb_get_property_reply(m_x, xcb_get_property(m_x, 0, m_raiz, atomo("GAMESCOPE_FOCUSED_WINDOW"), XCB_ATOM_ANY, 0, 1), nullptr);
    if (!r) return false;
    const bool vazia = r->type != XCB_ATOM_NONE && (r->value_len == 0 || *static_cast<quint32 *>(xcb_get_property_value(r)) == 0);
    free(r);
    return vazia;
}

static QList<quint32> numeros(xcb_connection_t *x, quint32 janela, quint32 atomo, quint32 maximo = 4096)
{
    QList<quint32> l;
    auto *r = xcb_get_property_reply(x, xcb_get_property(x, 0, janela, atomo, XCB_ATOM_ANY, 0, maximo), nullptr);
    if (r && r->format == 32) {
        const auto *v = static_cast<const quint32 *>(xcb_get_property_value(r));
        l = QList<quint32>(v, v + r->value_len);
    }
    free(r);
    return l;
}

QList<Janelas::Janela> Janelas::janelas() const
{
    QList<Janela> l;
    if (!m_x) return l;
    if (m_gamescope) {
        // Trios [janela, app, processo]
        const auto v = numeros(m_x, m_raiz, atomo("GAMESCOPE_FOCUSABLE_WINDOWS"));
        for (qsizetype i = 0; i + 2 < v.size(); i += 3) l.prepend({v[i], qint64(v[i + 2])});
        return l;
    }
    const quint32 pid = atomo("_NET_WM_PID");
    auto v = numeros(m_x, m_raiz, atomo("_NET_CLIENT_LIST_STACKING"));
    if (v.isEmpty()) v = numeros(m_x, m_raiz, atomo("_NET_CLIENT_LIST"));
    for (quint32 j : std::as_const(v)) l << Janela{j, qint64(numeros(m_x, j, pid, 1).value(0))};
    return l;
}

quint32 Janelas::janelaNaFrente() const
{
    return m_x ? numeros(m_x, m_raiz, atomo(m_gamescope ? "GAMESCOPE_FOCUSED_WINDOW" : "_NET_ACTIVE_WINDOW"), 1).value(0) : 0;
}

QStringList Janelas::classes() const
{
    QStringList l;
    if (m_kwin.pronto()) l << m_kwin.frente().classe.toLower() << m_kwin.frente().arquivo.toLower();
    else if (const quint32 j = janelaNaFrente()) return classesDe(j);
    l.removeAll(QString());
    l.removeDuplicates();
    return l;
}

QStringList Janelas::classesDe(quint32 j) const
{
    QStringList l;
    {
        auto *r = xcb_get_property_reply(m_x, xcb_get_property(m_x, 0, j, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0, 256), nullptr);
        if (r) for (const QByteArray &p : QByteArray(static_cast<const char *>(xcb_get_property_value(r)), xcb_get_property_value_length(r)).split('\0')) l << QString::fromLatin1(p).toLower();
        free(r);
    }
    l.removeAll(QString());
    l.removeDuplicates();
    return l;
}

void Janelas::emJanela()
{
    static constexpr double PARTE = 0.84;
    if (m_gamescope) {
        // Lá, quem está na frente é esticado até as bordas. Com a escala inteira, a janela fica do tamanho que tem, no meio.
        const quint32 j = janelaNaFrente();
        if (!j) return;
        esticar(false);
        auto *g = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, j), nullptr), *r = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, m_raiz), nullptr);
        if (g && r && !m_ajustadas.contains(QString::number(j)) && g->width >= r->width * 0.93 && g->height >= r->height * 0.93) {
            const quint32 l = quint32(r->width * PARTE), a = quint32(r->height * PARTE), v[] = {(r->width - l) / 2, (r->height - a) / 2, l, a};
            xcb_configure_window(m_x, j, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, v);
        }
        m_ajustadas.insert(QString::number(j));
        free(g);
        free(r);
        xcb_flush(m_x);
        return;
    }
    if (m_kwin.pronto()) {
        const QString id = m_kwin.frente().id;
        if (id.isEmpty() || !m_kwin.frente().normal || m_ajustadas.contains(id)) return;
        m_ajustadas.insert(id);
        m_kwin.emJanela(id, PARTE);
        return;
    }
    const quint32 j = janelaNaFrente();
    if (!j || m_ajustadas.contains(QString::number(j))) return;
    m_ajustadas.insert(QString::number(j));
    const quint32 estado = atomo("_NET_WM_STATE"), h = atomo("_NET_WM_STATE_MAXIMIZED_HORZ"), v = atomo("_NET_WM_STATE_MAXIMIZED_VERT"), cheia = atomo("_NET_WM_STATE_FULLSCREEN");
    const auto tem = numeros(m_x, j, estado);
    const auto area = numeros(m_x, m_raiz, atomo("_NET_WORKAREA"), 4);
    auto *g = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, j), nullptr);
    const bool grande = g && area.size() == 4 && g->width >= area[2] * 0.93 && g->height >= area[3] * 0.93;
    free(g);
    if (area.size() != 4 || !(grande || tem.contains(h) || tem.contains(v) || tem.contains(cheia))) return;
    auto pedir = [&](quint32 tipo, std::initializer_list<quint32> d) {
        xcb_client_message_event_t e{};
        e.response_type = XCB_CLIENT_MESSAGE;
        e.format = 32;
        e.window = j;
        e.type = tipo;
        std::copy(d.begin(), d.end(), e.data.data32);
        xcb_send_event(m_x, 0, m_raiz, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, reinterpret_cast<const char *>(&e));
    };
    const quint32 l = quint32(area[2] * PARTE), a = quint32(area[3] * PARTE);
    pedir(estado, {0, h, v, 2});
    pedir(estado, {0, cheia, 0, 2});
    pedir(atomo("_NET_MOVERESIZE_WINDOW"), {0x2f00 | 1, area[0] + (area[2] - l) / 2, area[1] + (area[3] - a) / 2, l, a});
    xcb_flush(m_x);
}

void Janelas::esticar(bool sim)
{
    if (!m_x || !m_gamescope || sim == m_esticado) return;
    m_esticado = sim;
    propriedade(m_raiz, "GAMESCOPE_NEW_SCALING_SCALER", sim ? 0 : 1);    // 0 automática, 1 inteira
    xcb_flush(m_x);
}

bool Janelas::pedirFim(quint32 janela)
{
    xcb_client_message_event_t e{};
    e.response_type = XCB_CLIENT_MESSAGE;
    e.format = 32;
    e.window = janela;
    // O Gamescope não atende _NET_CLOSE_WINDOW: o pedido vai direto ao programa.
    e.type = atomo("WM_PROTOCOLS");
    e.data.data32[0] = atomo("WM_DELETE_WINDOW");
    if (!numeros(m_x, janela, e.type).contains(e.data.data32[0])) return false;
    xcb_send_event(m_x, 0, janela, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&e));
    return true;
}

void Janelas::fecharOutras(const QVariantList &pids, const QStringList &classes)
{
    QList<qint64> ficam{QCoreApplication::applicationPid()};
    for (const QVariant &p : pids) ficam << p.toLongLong();
    if (m_kwin.pronto()) { m_kwin.fecharOutras(classes, ficam); return; }
    if (!m_x) return;
    for (const Janela &j : janelas() + escondidas()) {
        if (!j.pid || ficam.contains(j.pid)) continue;
        const QStringList c = classesDe(j.id);
        if (std::none_of(c.cbegin(), c.cend(), [&](const QString &x) { return classes.contains(x); })) pedirFim(j.id);
    }
    xcb_flush(m_x);
}

bool Janelas::temTitulo(const QString &parte) const
{
    if (!m_x) return false;
    for (const Janela &j : janelas())
        for (const quint32 a : {atomo("_NET_WM_NAME"), quint32(XCB_ATOM_WM_NAME)}) {
            auto *r = xcb_get_property_reply(m_x, xcb_get_property(m_x, 0, j.id, a, XCB_ATOM_ANY, 0, 256), nullptr);
            const QString t = r ? QString::fromUtf8(static_cast<const char *>(xcb_get_property_value(r)), xcb_get_property_value_length(r)) : QString();
            free(r);
            if (t.contains(parte, Qt::CaseInsensitive)) return true;
        }
    return false;
}

bool Janelas::temJanela(const QVariantList &pids, const QStringList &classes) const
{
    QList<qint64> l;
    for (const QVariant &p : pids) l << p.toLongLong();
    if (m_kwin.pronto()) return m_kwin.tem(l, classes);
    if (!m_x) return false;
    for (const Janela &j : janelas() + escondidas()) {
        if (l.contains(j.pid)) return true;
        const QStringList c = classesDe(j.id);
        if (std::any_of(c.cbegin(), c.cend(), [&](const QString &x) { return classes.contains(x); })) return true;
    }
    return false;
}

QList<qint64> Janelas::donosDe(const QStringList &classes) const
{
    if (classes.isEmpty()) return {};
    if (m_kwin.pronto()) return m_kwin.donosDe(classes);
    QList<qint64> l;
    if (m_x) for (const Janela &j : janelas() + escondidas()) for (const QString &c : classesDe(j.id)) if (j.pid && classes.contains(c)) { l << j.pid; break; }
    return l;
}

void Janelas::fecharJanelas(const QStringList &classes)
{
    if (m_kwin.pronto()) { m_kwin.fechar(classes, QCoreApplication::applicationPid()); return; }
    if (!m_x) return;
    for (const Janela &j : janelas()) {
        if (!j.pid || j.pid == QCoreApplication::applicationPid()) continue;
        if (!classes.isEmpty()) {
            const QStringList c = classesDe(j.id);
            if (std::none_of(c.cbegin(), c.cend(), [&](const QString &x) { return classes.contains(x); })) continue;
        }
        pedirFim(j.id);
    }
    xcb_flush(m_x);
}

bool Janelas::fecharDe(const QVariantList &pids, const QStringList &classes)
{
    QList<qint64> l;
    for (const QVariant &p : pids) if (p.toLongLong() != QCoreApplication::applicationPid()) l << p.toLongLong();
    if (m_kwin.pronto()) { m_kwin.fecharDe(l, classes); return true; }
    if (!m_x) return false;
    bool pediu = false;
    for (const Janela &j : janelas()) {
        if (!j.pid || j.pid == QCoreApplication::applicationPid()) continue;
        const QStringList c = classesDe(j.id);
        if (l.contains(j.pid) || std::any_of(c.cbegin(), c.cend(), [&](const QString &x) { return classes.contains(x); })) pediu |= pedirFim(j.id);
    }
    xcb_flush(m_x);
    return pediu;
}

void Janelas::prepararMouse()
{
    if (!m_wayland) return;
    const bool antes = semMouse(), novo = !m_ponteiro.pronto() && !m_ponteiro.negado();
    if (m_ponteiro.abrir() && novo) QTimer::singleShot(700, this, [this] { m_kwin.mouseSemAceleracao(Ponteiro::nome()); });
    m_ponteiro.abrirTeclado();
    if (antes != semMouse()) emit mudou();
}

qint64 Janelas::naFrente() const
{
    if (m_kwin.pronto()) return m_kwin.frente().pid;
    if (!m_x) return 0;
    const quint32 j = janelaNaFrente();
    if (!j) return 0;
    for (const Janela &x : janelas())
        if (x.id == j && x.pid) return x.pid;
    return qint64(numeros(m_x, j, atomo("_NET_WM_PID"), 1).value(0));
}

void Janelas::ativarJanela(quint32 janela)
{
    xcb_client_message_event_t e{};
    e.response_type = XCB_CLIENT_MESSAGE;
    e.format = 32;
    e.window = janela;
    e.type = atomo("_NET_ACTIVE_WINDOW");
    e.data.data32[0] = 2;
    xcb_send_event(m_x, 0, m_raiz, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, reinterpret_cast<const char *>(&e));
}

bool Janelas::trazer(const QVariantList &pids, const QStringList &classes)
{
    if (m_kwin.pronto() && !classes.isEmpty()) {
        QList<qint64> l;
        for (const QVariant &p : pids) l << p.toLongLong();
        m_kwin.trazer(l, classes);
        return true;
    }
    if (!m_x) return false;
    QSet<qint64> donos;
    for (const QVariant &p : pids) donos.insert(p.toLongLong());
    quint32 alvo = 0;
    qint64 area = -1;
    QList<Janela> todas = janelas();
    if (std::none_of(todas.cbegin(), todas.cend(), [&](const Janela &j) { return donos.contains(j.pid); })) todas = escondidas();
    for (const Janela &j : std::as_const(todas)) {
        if (!donos.contains(j.pid)) continue;
        // Entre várias janelas do mesmo programa, a principal é a maior.
        auto *g = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, j.id), nullptr);
        const qint64 a = g ? qint64(g->width) * g->height : 0;
        free(g);
        if (a >= area) { area = a; alvo = j.id; }
    }
    if (!alvo) return false;
    if (m_gamescope) {
        ++m_vezMinimizadas;
        QMetaObject::invokeMethod(this, &Janelas::minimizadasMudaram, Qt::QueuedConnection);
        xcb_unmap_window(m_x, alvo);
        xcb_aux_sync(m_x);
        xcb_map_window(m_x, alvo);
        xcb_aux_sync(m_x);
        m_guardadas.removeAll(alvo);
        return true;
    }
    ativarJanela(alvo);
    xcb_flush(m_x);
    return true;
}

void Janelas::recuar(const QVariantList &pids)
{
    if (!m_x || !m_gamescope) return;
    QSet<qint64> donos;
    for (const QVariant &p : pids) donos.insert(p.toLongLong());
    for (const Janela &j : janelas()) {
        if (!donos.contains(j.pid)) continue;
        // É assim que os gerenciadores de janelas clássicos minimizam. O pedido WM_CHANGE_STATE seria
        // mais gentil, mas várias versões do Gamescope o ignoram.
        xcb_unmap_window(m_x, j.id);
        if (!m_guardadas.contains(j.id)) m_guardadas << j.id;
    }
    xcb_aux_sync(m_x);
}

void Janelas::minimizar(const QVariantList &pids, const QStringList &classes)
{
    if (pids.isEmpty() && classes.isEmpty()) return;
    if (m_gamescope) { recuar(pids); ++m_vezMinimizadas; emit minimizadasMudaram(); return; }
    if (m_kwin.pronto()) { QList<qint64> l; for (const QVariant &p : pids) l << p.toLongLong(); m_kwin.minimizar(l, classes); return; }
    if (!m_x) return;
    QSet<qint64> donos;
    for (const QVariant &p : pids) donos.insert(p.toLongLong());
    for (const Janela &j : janelas()) {
        if (!donos.contains(j.pid)) continue;
        xcb_client_message_event_t e{};
        e.response_type = XCB_CLIENT_MESSAGE;
        e.format = 32;
        e.window = j.id;
        e.type = atomo("WM_CHANGE_STATE");
        e.data.data32[0] = 3;   // IconicState
        xcb_send_event(m_x, 0, m_raiz, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, reinterpret_cast<const char *>(&e));
    }
    xcb_flush(m_x);
}

bool Janelas::minimizada(const QVariantList &pids, const QStringList &classes) const
{
    QList<qint64> l;
    for (const QVariant &p : pids) l << p.toLongLong();
    if (m_kwin.pronto()) return m_kwin.minimizada(l, classes);
    if (!m_x) return false;
    bool achou = false;
    if (m_gamescope) {
        for (const Janela &j : janelas()) if (l.contains(j.pid)) return false;
        for (const Janela &j : escondidas()) achou |= l.contains(j.pid);
        return achou;
    }
    const quint32 estado = atomo("_NET_WM_STATE"), oculta = atomo("_NET_WM_STATE_HIDDEN");
    for (const Janela &j : janelas()) {
        if (!l.contains(j.pid)) continue;
        if (!numeros(m_x, j.id, estado).contains(oculta)) return false;
        achou = true;
    }
    return achou;
}

void Janelas::soltar(const QVariantList &pids)
{
    if (!m_semBorda) return;
    QList<qint64> l;
    for (const QVariant &p : pids) l << p.toLongLong();
    m_kwin.soltar(l);
}

void Janelas::tamanhoFixo(QQuickWindow *w, const QSizeF &t)
{
    const QSize s = t.toSize();
    if (!w || s.isEmpty() || (w->size() == s && w->maximumSize() == s)) return;
    w->setMinimumSize({0, 0});
    w->setMaximumSize({16777215, 16777215});
    w->resize(s);
    w->setMinimumSize(s);
    w->setMaximumSize(s);
}

void Janelas::abrirMedidor(QQuickWindow *w)
{
    if (!w) return;
    if (!m_x || !m_gamescope) { abrirPorCima(w); return; }
    w->setPersistentSceneGraph(false);
    w->setPersistentGraphics(false);
    w->create();
    propriedade(quint32(w->winId()), "GAMESCOPE_EXTERNAL_OVERLAY", 1);
    xcb_aux_sync(m_x);
    w->setVisible(true);
}

void Janelas::abrirPorCima(QQuickWindow *w)
{
    if (!w) return;
    w->setPersistentSceneGraph(false);
    w->setPersistentGraphics(false);
    w->create();
    if (m_x && m_gamescope) {
        propriedade(quint32(w->winId()), "STEAM_OVERLAY", 1);
        propriedade(quint32(w->winId()), "STEAM_INPUT_FOCUS", 0);
        xcb_aux_sync(m_x);
    } else if (m_x && m_semBorda) {
        // Para o KWin, é um aviso na tela: fica acima até de um vídeo em tela cheia, sem puxar o launcher junto.
        const quint32 tipos[]{atomo("_KDE_NET_WM_WINDOW_TYPE_ON_SCREEN_DISPLAY"), atomo("_NET_WM_WINDOW_TYPE_NOTIFICATION")};
        xcb_change_property(m_x, XCB_PROP_MODE_REPLACE, quint32(w->winId()), atomo("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM, 32, 2, tipos);
        xcb_aux_sync(m_x);
    }
    w->setVisible(true);
    if (!m_gamescope) w->raise();
}

void Janelas::fecharPorCima(QQuickWindow *w)
{
    if (!w) return;
    if (m_x && m_gamescope && w->handle()) {
        propriedade(quint32(w->winId()), "STEAM_OVERLAY", 0);
        xcb_aux_sync(m_x);
    }
    w->setVisible(false);
}

void Janelas::definirPegarEsc(bool sim)
{
    if (sim == m_pegarEsc) return;
    m_pegarEsc = sim;
    if (m_x) {
        xcb_key_symbols_t *s = xcb_key_symbols_alloc(m_x);
        if (xcb_keycode_t *t = xcb_key_symbols_get_keycode(s, XK_Escape)) {
            if (sim) for (uint16_t trava : {0, int(XCB_MOD_MASK_LOCK), int(XCB_MOD_MASK_2), int(XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2)})
                xcb_grab_key(m_x, 0, m_raiz, trava, *t, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
            else xcb_ungrab_key(m_x, *t, m_raiz, XCB_MOD_MASK_ANY);
            free(t);
        }
        xcb_key_symbols_free(s);
        xcb_flush(m_x);
    }
    emit mudou();
}

// ---- Escrever em outros programas ----
// O X11 só aceita "apertar a tecla número N". Letras que existem no teclado do sistema usam a tecla delas.
// As outras (acentos, símbolos) tomam emprestada uma tecla que não tem nada, que recebe o caractere.
quint8 Janelas::codigoPara(quint32 simbolo, bool &shift, bool &novo)
{
    shift = novo = false;
    const xcb_setup_t *c = xcb_get_setup(m_x);
    xcb_key_symbols_t *s = xcb_key_symbols_alloc(m_x);
    for (qsizetype i = 0; i < m_emprestadas.size(); ++i)
        if (m_emprestadas[i].second == simbolo) {
            const auto e = m_emprestadas.takeAt(i);
            // Usar um teclado ligado ao PC, ou trocar de layout, desfaz o empréstimo.
            if (xcb_key_symbols_get_keysym(s, e.first, 0) != simbolo) break;
            m_emprestadas.append(e);
            xcb_key_symbols_free(s);
            return e.first;
        }
    quint8 achado = 0;
    QList<quint8> livres;
    for (int k = c->min_keycode; k <= c->max_keycode && !achado; ++k) {
        if (xcb_key_symbols_get_keysym(s, xcb_keycode_t(k), 0) == simbolo) achado = quint8(k);
        else if (xcb_key_symbols_get_keysym(s, xcb_keycode_t(k), 1) == simbolo) { achado = quint8(k); shift = true; }
        else {
            bool vazia = true;
            for (int n = 0; n < 4 && vazia; ++n) vazia = xcb_key_symbols_get_keysym(s, xcb_keycode_t(k), n) == XCB_NO_SYMBOL;
            if (vazia) livres.prepend(quint8(k));
        }
    }
    xcb_key_symbols_free(s);
    if (achado) return achado;
    if (m_emprestadas.size() >= 8 || livres.isEmpty()) {
        if (m_emprestadas.isEmpty()) return 0;
        achado = m_emprestadas.takeFirst().first;      // a usada há mais tempo
    } else achado = livres.first();
    const xcb_keysym_t par[2] = {simbolo, simbolo};
    xcb_change_keyboard_mapping(m_x, 1, achado, 2, par);
    xcb_aux_sync(m_x);
    m_emprestadas.append({achado, simbolo});
    novo = true;
    return achado;
}

void Janelas::digitar(const QString &texto)
{
    if (m_x && m_wayland && m_ponteiro.abrirTeclado()) {
        const auto mapa = Teclas::ler(m_x);
        for (uint c : texto.toUcs4()) m_toques << Teclas::para(c, mapa);
        if (!m_digita.isActive()) proximaTecla();
        return;
    }
    if (!m_xtest) return;
    for (uint c : texto.toUcs4()) m_fila << (c == '\n' ? quint32(XK_Return) : c < 0x100 ? c : 0x01000000 | c);
    if (!m_digita.isActive()) proximaTecla();
}

void Janelas::tecla(const QString &nome)
{
    static const QHash<QString, quint32> t{{"apagar", XK_BackSpace}, {"enter", XK_Return}, {"esquerda", XK_Left}, {"direita", XK_Right}, {"tab", XK_Tab}};
    if (!t.contains(nome)) return;
    if (m_x && m_wayland && m_ponteiro.abrirTeclado()) { teclaFalsa(t[nome]); return; }
    if (!m_xtest) return;
    m_fila << t[nome];
    if (!m_digita.isActive()) proximaTecla();
}

void Janelas::proximaTecla()
{
    // No ritmo de uma pessoa. Muitos programas (os da Steam e os feitos em SDL, por exemplo) olham se o Shift está apertado uma vez
    // por quadro: apertado e solto no mesmo instante, a letra sai minúscula e o @ sai 2.
    if (!m_passos.isEmpty()) {
        const Passo p = m_passos.takeFirst();
        mandar(p);
        m_digita.start(p.depois);
        return;
    }
    auto apertar = [this](int k, bool shift, bool altgr, bool nucleo) {
        if (shift) m_passos << Passo{nucleo ? Ponteiro::SHIFT : int(m_shift), true, nucleo, 40};
        if (altgr) m_passos << Passo{Ponteiro::ALTGR, true, nucleo, 40};
        m_passos << Passo{k, true, nucleo, 30} << Passo{k, false, nucleo, shift || altgr ? 40 : 15};
        if (altgr) m_passos << Passo{Ponteiro::ALTGR, false, nucleo, 20};
        if (shift) m_passos << Passo{nucleo ? Ponteiro::SHIFT : int(m_shift), false, nucleo, 20};
    };
    if (!m_toques.isEmpty()) {
        if (const int falta = m_ponteiro.faltaParaTeclas()) { m_digita.start(falta); return; }
        const Teclas::Toque t = m_toques.takeFirst();
        if (t.codigo) apertar(t.codigo, t.shift, t.altgr, true);
        m_digita.start(0);
        return;
    }
    if (m_fila.isEmpty()) return;
    bool shift, novo;
    const quint8 k = codigoPara(m_fila.first(), shift, novo);
    // O programa precisa de um instante para saber que a tecla emprestada mudou.
    if (novo) { m_digita.start(70); return; }
    m_fila.removeFirst();
    if (k) apertar(k, shift, false, false);
    m_digita.start(0);
}

void Janelas::mandar(const Passo &p)
{
    if (p.nucleo) { m_ponteiro.tecla(p.codigo, p.aperta); return; }
    xcb_test_fake_input(m_x, p.aperta ? XCB_KEY_PRESS : XCB_KEY_RELEASE, uint8_t(p.codigo), XCB_CURRENT_TIME, XCB_NONE, 0, 0, 0);
    xcb_flush(m_x);
}

// Janelas guardadas por recuar(). Se o launcher reiniciou e perdeu a lista, procura as que o
// Gamescope já administrou (têm WM_STATE) e estão sem aparecer.
QList<Janelas::Janela> Janelas::escondidas() const
{
    QList<Janela> l;
    if (!m_x || !m_gamescope) return l;
    auto *r = xcb_query_tree_reply(m_x, xcb_query_tree(m_x, m_raiz), nullptr);
    if (!r) return l;
    const quint32 pid = atomo("_NET_WM_PID"), estado = atomo("WM_STATE");
    const xcb_window_t *f = xcb_query_tree_children(r);
    for (int i = 0; i < xcb_query_tree_children_length(r); ++i) {
        auto *a = xcb_get_window_attributes_reply(m_x, xcb_get_window_attributes(m_x, f[i]), nullptr);
        const bool serve = a && a->map_state == XCB_MAP_STATE_UNMAPPED && !a->override_redirect && a->_class == XCB_WINDOW_CLASS_INPUT_OUTPUT;
        free(a);
        if (!serve || (!m_guardadas.contains(f[i]) && numeros(m_x, f[i], estado, 1).isEmpty())) continue;
        if (const qint64 p = qint64(numeros(m_x, f[i], pid, 1).value(0))) l << Janela{f[i], p};
    }
    free(r);
    return l;
}

void Janelas::moverMouse(int dx, int dy)
{
    m_moveuControle.start();
    if (!dx && !dy) return;
    if (m_wayland && m_ponteiro.abrir()) { m_ponteiro.mover(dx, dy); return; }
    if (!m_xtest) return;
    xcb_test_fake_input(m_x, XCB_MOTION_NOTIFY, 1, XCB_CURRENT_TIME, XCB_NONE, int16_t(dx), int16_t(dy), 0);
    xcb_flush(m_x);
}

void Janelas::centrarPonteiro()
{
    m_moveuControle.start();
    if (!m_xtest || m_wayland) return;
    auto *p = xcb_query_pointer_reply(m_x, xcb_query_pointer(m_x, m_raiz), nullptr);
    auto *g = xcb_get_geometry_reply(m_x, xcb_get_geometry(m_x, m_raiz), nullptr);
    if (p && g && p->root_x < 2 && p->root_y < 2) {
        xcb_test_fake_input(m_x, XCB_MOTION_NOTIFY, 0, XCB_CURRENT_TIME, m_raiz, int16_t(g->width / 2), int16_t(g->height / 2), 0);
        xcb_flush(m_x);
    }
    free(p);
    free(g);
}

void Janelas::botaoMouse(int botao, bool apertado)
{
    if (m_wayland && m_ponteiro.abrir()) { m_ponteiro.botao(botao, apertado); return; }
    if (!m_xtest) return;
    xcb_test_fake_input(m_x, apertado ? XCB_BUTTON_PRESS : XCB_BUTTON_RELEASE, uint8_t(botao), XCB_CURRENT_TIME, XCB_NONE, 0, 0, 0);
    xcb_flush(m_x);
}

void Janelas::teclaFalsa(quint32 simbolo)
{
    if (m_x && m_wayland && m_ponteiro.abrirTeclado()) {
        if (const Teclas::Toque t = Teclas::ler(m_x).value(simbolo); t.codigo) { m_toques << t; if (!m_digita.isActive()) proximaTecla(); }
        return;
    }
    if (!m_xtest) return;
    xcb_key_symbols_t *s = xcb_key_symbols_alloc(m_x);
    if (xcb_keycode_t *t = xcb_key_symbols_get_keycode(s, simbolo)) {
        for (uint8_t tipo : {uint8_t(XCB_KEY_PRESS), uint8_t(XCB_KEY_RELEASE)}) xcb_test_fake_input(m_x, tipo, *t, XCB_CURRENT_TIME, XCB_NONE, 0, 0, 0);
        free(t);
    }
    xcb_key_symbols_free(s);
    xcb_flush(m_x);
}
