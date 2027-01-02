// digita ESPERA_MS TEXTO: escreve o texto no programa que está na frente, pelo mesmo caminho do teclado na tela. Só para os ensaios.
#include "janelas.h"
#include <QGuiApplication>
#include <QTimer>

int main(int argc, char **argv)
{
    QGuiApplication a(argc, argv);
    Janelas j;
    // Uma letra de cada vez, como quem usa o controle.
    const QString t = QString::fromUtf8(argc > 2 ? argv[2] : "");
    int i = 0;
    QTimer r;
    QObject::connect(&r, &QTimer::timeout, &a, [&] { if (i >= t.size()) { r.stop(); QTimer::singleShot(600, &a, &QCoreApplication::quit); return; } j.digitar(t.mid(i++, 1)); });
    r.start(argc > 1 ? atoi(argv[1]) : 150);
    return a.exec();
}
