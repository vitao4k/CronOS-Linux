#pragma once
#include <QHash>
#include <QList>
#include <xcb/xcb.h>

// Quais teclas apertar para escrever um caractere, conforme o teclado configurado no sistema.
namespace Teclas {
struct Toque { int codigo = 0; bool shift = false, altgr = false; bool operator==(const Toque &) const = default; };   // código do X11
using Mapa = QHash<quint32, Toque>;                 // símbolo do X11 -> toque mais simples
Mapa ler(xcb_connection_t *x);
// Vazio se não der. Acentos que não têm tecla própria usam a tecla morta (´ e depois a); sem ela, sai a letra sem acento.
QList<Toque> para(uint caractere, const Mapa &m);
}
