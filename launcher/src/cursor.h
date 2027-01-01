#pragma once
#include <QObject>
#include <QPoint>

// O cursor some das janelas do launcher quando o controle é usado, e volta quando o mouse se mexe de verdade.
// Vale só para o launcher: em cima de um programa, o cursor é dele.
class Cursor : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Cursor() override { mostrar(); }
    void esconder();
    void mostrar();
    bool escondido() const { return m_escondido; }
    // Enquanto o controle move o ponteiro, ele precisa aparecer.
    void definirMouse(bool controleMove) { m_livre = !controleMove; if (controleMove) mostrar(); }
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    bool m_escondido = false, m_livre = true, m_tem = false;
    QPoint m_onde;
};
