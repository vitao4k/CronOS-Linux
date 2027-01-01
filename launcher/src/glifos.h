#pragma once
#include <QQuickImageProvider>

// Ícones de linha do sistema: image://glifo/<nome>/<rrggbb>
class ProvedorGlifos : public QQuickImageProvider {
public:
    ProvedorGlifos() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *tamanho, const QSize &pedido) override;
    static bool tem(const QString &nome);
};

// Ícones dos programas instalados: image://icone/<nome no tema>
class ProvedorIcones : public QQuickImageProvider {
public:
    ProvedorIcones() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *tamanho, const QSize &pedido) override;
};
