#include "cursor.h"
#include <QCursor>
#include <QGuiApplication>
#include <QMouseEvent>

void Cursor::esconder()
{
    if (m_escondido || !m_livre) return;
    m_escondido = true;
    m_tem = false;
    QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
}

void Cursor::mostrar()
{
    if (!m_escondido) return;
    m_escondido = false;
    QGuiApplication::restoreOverrideCursor();
}

bool Cursor::eventFilter(QObject *o, QEvent *e)
{
    if (m_escondido && o->isWindowType() && (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Wheel)) {
        // Uma janela que abre ou fecha embaixo do ponteiro gera um "movimento" sem o mouse sair do lugar. A folga é para uma mesa que treme.
        if (e->type() != QEvent::MouseMove) mostrar();
        else {
            const QPoint p = static_cast<QMouseEvent *>(e)->globalPosition().toPoint();
            if (!m_tem) { m_tem = true; m_onde = p; }
            else if ((p - m_onde).manhattanLength() > 6) mostrar();
        }
    }
    return QObject::eventFilter(o, e);
}
