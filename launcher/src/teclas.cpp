#include "teclas.h"
#include <QString>
#include <xcb/xcb_keysyms.h>
#include <X11/keysym.h>

Teclas::Mapa Teclas::ler(xcb_connection_t *x)
{
    Mapa m;
    const xcb_setup_t *c = xcb_get_setup(x);
    xcb_key_symbols_t *s = xcb_key_symbols_alloc(x);
    // Colunas 0 e 1: tecla sozinha e com Shift. 4 e 5: com AltGr. As do meio são de um segundo teclado.
    for (const auto &[coluna, shift, altgr] : {std::tuple{0, false, false}, {1, true, false}, {4, false, true}, {5, true, true}})
        for (int k = c->min_keycode; k <= c->max_keycode; ++k)
            if (const quint32 v = xcb_key_symbols_get_keysym(s, xcb_keycode_t(k), coluna); v != XCB_NO_SYMBOL && !m.contains(v)) m[v] = {k, shift, altgr};
    xcb_key_symbols_free(s);
    return m;
}

QList<Teclas::Toque> Teclas::para(uint c, const Mapa &m)
{
    if (c == '\n') return m.contains(XK_Return) ? QList<Toque>{m[XK_Return]} : QList<Toque>{};
    auto achar = [&m](uint u) { const quint32 v = u < 0x100 ? u : 0x01000000 | u; return m.contains(v) ? m[v] : u == 0x20ac ? m.value(XK_EuroSign) : Toque{}; };
    if (const Toque t = achar(c); t.codigo) return {t};
    static const QHash<uint, quint32> mortas{{0x300, XK_dead_grave}, {0x301, XK_dead_acute}, {0x302, XK_dead_circumflex}, {0x303, XK_dead_tilde}, {0x308, XK_dead_diaeresis}, {0x327, XK_dead_cedilla},
                                             {'`', XK_dead_grave}, {0xb4, XK_dead_acute}, {'^', XK_dead_circumflex}, {'~', XK_dead_tilde}, {0xa8, XK_dead_diaeresis}};
    // Símbolos que o teclado só tem como tecla morta: ela e depois o espaço.
    if (mortas.contains(c) && m.contains(mortas[c])) return {m[mortas[c]], achar(' ')};
    const QList<uint> partes = QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1).normalized(QString::NormalizationForm_D).toUcs4();
    if (partes.size() != 2) return {};
    const Toque letra = achar(partes[0]);
    if (!letra.codigo) return {};
    if (const quint32 morta = mortas.value(partes[1]); morta && m.contains(morta)) return {m[morta], letra};
    return {letra};
}
