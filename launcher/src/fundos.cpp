#include "fundos.h"
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>

static QColor alfa(QColor c, double a) { c.setAlphaF(float(a)); return c; }

static void luz(QPainter &p, QPointF c, double rx, double ry, const QColor &cor, double forca)
{
    p.save();
    p.translate(c);
    p.scale(rx, ry);
    QRadialGradient g(QPointF(0, 0), 1);
    for (int i = 0; i <= 8; ++i) { const double d = i / 8.0; g.setColorAt(d, alfa(cor, forca * (1 - d) * (1 - d) * (1 + 2 * d))); }   // sem borda visível
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QPointF(0, 0), 1, 1);
    p.restore();
}

// Ruído leve: sem ele, um degradê escuro fica em faixas na TV.
static void granular(QImage &i, int forca)
{
    QRandomGenerator r(11);
    for (int y = 0; y < i.height(); ++y) {
        auto *l = reinterpret_cast<QRgb *>(i.scanLine(y));
        for (int x = 0; x < i.width(); ++x) {
            const int n = int(r.bounded(2 * forca + 1)) - forca;
            l[x] = qRgb(qBound(0, qRed(l[x]) + n, 255), qBound(0, qGreen(l[x]) + n, 255), qBound(0, qBlue(l[x]) + n, 255));
        }
    }
}

bool Fundos::tem(const QString &t) { return t == "nucleo" || t == "laminas" || t == "cinza" || t == "cristal" || t == "onda"; }

// Uma faixa curva que atravessa a tela de cima a baixo.
static QPainterPath faixa(double x0, double x1, double barriga, double larg, double A)
{
    QPainterPath c(QPointF(x0, 0));
    c.quadTo(x0 + barriga, A * 0.5, x1, A);
    c.lineTo(x1 + larg, A);
    c.quadTo(x0 + barriga + larg * 1.35, A * 0.5, x0 + larg, 0);
    c.closeSubpath();
    return c;
}

QImage Fundos::base(const QString &tema, const QSize &t)
{
    QImage img(t, QImage::Format_RGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double L = t.width(), A = t.height();
    auto ceu = [&](QPointF a, QPointF b, std::initializer_list<std::pair<double, QColor>> cores) {
        QLinearGradient g(a, b);
        for (const auto &[o, c] : cores) g.setColorAt(o, c);
        p.fillRect(img.rect(), g);
    };
    if (tema == "nucleo") {
        ceu({0, 0}, {0, A}, {{0, "#040a04"}, {0.5, "#061006"}, {1, "#010301"}});
        luz(p, {L * 0.82, A * 0.42}, A * 0.95, A * 0.8, "#3f8f1c", 0.55);
        luz(p, {L * 0.05, A * 1.0}, A * 0.9, A * 0.5, "#1f5a12", 0.4);
        // Uma malha de placas, só onde há luz
        const double h = A * 0.055, w = h * std::sqrt(3.0) / 2;
        for (int j = 0; j * h * 0.75 < A + h; ++j)
            for (int i = 0; i * w * 2 < L + 2 * w; ++i) {
                const QPointF c(i * 2 * w + (j % 2 ? w : 0), j * h * 0.75);
                const double d = std::hypot(c.x() - L * 0.82, (c.y() - A * 0.42) * 1.15) / (A * 0.85);
                if (d >= 1) continue;
                QPolygonF f;
                for (int k = 0; k < 6; ++k) { const double a = M_PI / 3 * k + M_PI / 6; f << c + QPointF(std::cos(a), std::sin(a)) * (h * 0.47); }
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(alfa(QColor("#9be33a"), 0.17 * (1 - d) * (1 - d)), std::max(1.0, A * 0.0012)));
                p.drawPolygon(f);
            }
    } else if (tema == "laminas") {
        ceu({0, 0}, {0, A}, {{0, "#f7f9fa"}, {0.45, "#e4e8eb"}, {1, "#cdd4d9"}});
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 4; ++i) {
            QLinearGradient g(L * (0.5 + i * 0.12), 0, L * (0.72 + i * 0.12), 0);
            g.setColorAt(0, alfa(Qt::white, 0.75));
            g.setColorAt(1, alfa(QColor("#b9c3ca"), 0.28));
            p.setBrush(g);
            p.drawPath(faixa(L * (0.56 + i * 0.12), L * (0.46 + i * 0.13), L * 0.1, L * 0.11, A));
        }
        luz(p, {L * 0.02, A * 0.05}, A * 0.8, A * 0.5, Qt::white, 0.8);
    } else if (tema == "cinza") {
        ceu({0, 0}, {L * 0.4, A}, {{0, "#d2d1cd"}, {0.6, "#c4c3bf"}, {1, "#b3b2ad"}});
        // Ranhuras de plástico moldado, na direita e embaixo
        auto ranhura = [&](const QRectF &r) {
            p.fillRect(r, QColor("#b8b7b2"));
            p.fillRect(QRectF(r.left(), r.top(), r.width(), r.height() * 0.4), QColor("#a5a49f"));
            p.fillRect(QRectF(r.left(), r.bottom(), r.width(), std::max(1.0, A * 0.002)), QColor("#dddcd8"));
        };
        for (int i = 0; i < 9; ++i) ranhura({L * 0.79, A * (0.15 + i * 0.028), L * 0.21, A * 0.009});
        p.setPen(Qt::NoPen);
        // Relevo redondo, como a tampa de um leitor de disco
        const QPointF c(L * 0.62, A * 0.62);
        for (int k = 0; k < 2; ++k) {
            const double R = A * (k ? 0.29 : 0.44);
            QLinearGradient g(c - QPointF(R, R), c + QPointF(R, R));
            g.setColorAt(0, QColor(k ? "#b9b8b3" : "#dad9d5"));
            g.setColorAt(1, QColor(k ? "#d3d2ce" : "#b0afaa"));
            p.setBrush(g);
            p.setOpacity(0.6);
            p.drawEllipse(c, R, R);
            p.setOpacity(1);
        }
    } else if (tema == "cristal") {
        ceu({0, 0}, {0, A}, {{0, "#01020a"}, {0.55, "#060d2e"}, {1, "#0a1a52"}});
        luz(p, {L * 0.7, A * 1.05}, L * 0.6, A * 0.65, "#2f5fd0", 0.55);
        luz(p, {L * 0.88, A * 0.1}, A * 0.6, A * 0.5, "#4a3fb0", 0.35);
        luz(p, {L * 0.1, A * 0.75}, A * 0.8, A * 0.4, "#1b3f9a", 0.35);
    } else {
        ceu({0, 0}, {L, A}, {{0, "#0f0a18"}, {0.45, "#2a1a3a"}, {0.8, "#5a3350"}, {1, "#3a2136"}});
        luz(p, {L * 0.78, A * 0.6}, L * 0.45, A * 0.5, "#b8708f", 0.35);
        luz(p, {L * 0.2, A * 0.2}, L * 0.4, A * 0.5, "#4a3a78", 0.3);
    }
    p.end();
    granular(img, 1);
    return img;
}

QImage Fundos::peca(const QString &nome, const QSize &t)
{
    QImage img(t, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double L = t.width(), A = t.height();
    const int n = nome.isEmpty() ? 0 : nome.back().digitValue();
    if (nome.startsWith("anel")) {
        // Segmentos de anel, de comprimentos diferentes
        QRandomGenerator r(quint32(31 + n));
        for (int k = 0; k < 3; ++k) {
            const double R = L * (0.47 - k * 0.055), e = L * (k == 1 ? 0.006 : 0.013);
            for (double a = r.bounded(40); a < 360;) {
                const double v = 14 + r.bounded(n == 1 ? 70 : 34);
                p.setPen(QPen(alfa(QColor(k == 1 ? "#d9ff8a" : "#8fd62c"), 0.2 + 0.3 * r.generateDouble()), e, Qt::SolidLine, Qt::FlatCap));
                p.drawArc(QRectF(L / 2 - R, A / 2 - R, 2 * R, 2 * R), int(a * 16), int(std::min(v, 360 - a) * 16));
                a += v + 6 + r.bounded(26);
            }
        }
    } else if (nome == "brasa") {
        luz(p, {L / 2, A / 2}, L / 2, A / 2, "#7fd01f", 0.55);
        luz(p, {L / 2, A / 2}, L * 0.22, A * 0.22, "#e4ffb0", 0.6);
    } else if (nome.startsWith("faixa")) {
        const QColor c(n == 1 ? "#7cc142" : n == 2 ? "#f0a13c" : "#ffffff");
        QLinearGradient g(0, 0, L, 0);
        g.setColorAt(0, alfa(c, 0));
        g.setColorAt(0.75, alfa(c, n == 3 ? 0.55 : 0.32));
        g.setColorAt(0.93, alfa(c, n == 3 ? 0.8 : 0.7));
        g.setColorAt(1, alfa(c, 0.1));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawPath(faixa(L * 0.3, 0, L * 0.42, L * 0.3, A));
    } else if (nome.startsWith("bloco")) {
        // Um bloco de vidro visto de um canto
        const double s = L * 0.38;
        const QPointF c(L / 2, A / 2), x(s * 0.866, -s * 0.5), y(-s * 0.866, -s * 0.5), z(0, s);      // c é o canto mais perto de quem olha
        const QColor cor(n == 1 ? "#6fa8ff" : n == 2 ? "#8f7bff" : "#7fe0ff");
        luz(p, c, L / 2, A / 2, cor, 0.25);
        const QPolygonF faces[]{{c, c + x, c + x + y, c + y}, {c, c + y, c + y + z, c + z}, {c, c + x, c + x + z, c + z}};     // de cima, esquerda, direita
        const double f[]{0.62, 0.32, 0.14};
        for (int i = 0; i < 3; ++i) {
            QLinearGradient g(faces[i].boundingRect().topLeft(), faces[i].boundingRect().bottomLeft());
            g.setColorAt(0, alfa(cor.lighter(135), f[i]));
            g.setColorAt(1, alfa(cor, f[i] * 0.45));
            p.setBrush(g);
            p.setPen(QPen(alfa(cor.lighter(170), 0.6), L * 0.01, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolygon(faces[i]);
        }
    } else if (nome.startsWith("fita")) {
        // Dois períodos iguais: andando um deles, o desenho volta ao começo sem emenda.
        const double freq = 4 * M_PI / L;
        auto y = [&](double x, double d) { return A * (0.5 + 0.2 * std::sin(freq * x + n) + 0.1 * std::sin(2 * freq * x + n * 2.1 + d)); };
        QPainterPath c(QPointF(0, y(0, 0)));
        for (double x = 0; x <= L + 2; x += 2) c.lineTo(x, y(x, 0));
        for (double x = L + 2; x >= 0; x -= 2) c.lineTo(x, y(x, 0.9) + A * 0.2);
        c.closeSubpath();
        QLinearGradient g(0, A * 0.2, 0, A);
        g.setColorAt(0, alfa(Qt::white, 0.17));
        g.setColorAt(1, alfa(QColor("#e8b8d8"), 0.02));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawPath(c);
        p.setBrush(Qt::NoBrush);
        for (int k = 0; k < 7; ++k) {
            QPainterPath l(QPointF(0, y(0, k * 0.13) + k * A * 0.022));
            for (double x = 0; x <= L + 2; x += 2) l.lineTo(x, y(x, k * 0.13) + k * A * 0.022);
            p.setPen(QPen(alfa(Qt::white, k ? 0.13 - k * 0.014 : 0.4), k ? A * 0.003 : A * 0.006));
            p.drawPath(l);
        }
    }
    return img;
}
