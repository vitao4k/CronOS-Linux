#pragma once
#include <QPainter>
#include <QQuickImageProvider>

// Arte dos jogos: usa a capa do usuário ou pinta uma cena original para quem não tem.
// Formato: image://arte/<tipo>/<dados>/<raio em milésimos da largura>
//   tipo: capa | heroi | fundo
class Arte {
public:
    static QString codificar(const QString &tema, const QString &nome, const QString &capa, const QString &heroi = {});
    static QImage pintar(const QString &tema, const QString &nome, const QSize &t, double foco);
    static QImage fundo(const QSize &t, const QString &tema = {});
    static QImage foto(const QString &arquivo, const QSize &t);   // recortada em círculo
};

class ProvedorArte : public QQuickImageProvider {
public:
    ProvedorArte()
        : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString &id, QSize *tamanho, const QSize &pedido) override;
};
