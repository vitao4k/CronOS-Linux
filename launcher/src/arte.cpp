#include "arte.h"
#include "fundos.h"
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>

using Rnd = QRandomGenerator;

static double entre(Rnd &r, double a, double b) { return a + r.generateDouble() * (b - a); }

static QColor alfa(QColor c, double a)
{
    c.setAlphaF(float(a));
    return c;
}

static void brilho(QPainter &p, QPointF c, double raio, const QColor &cor, double forca)
{
    QRadialGradient g(c, raio);
    g.setColorAt(0, alfa(cor, forca));
    g.setColorAt(0.4, alfa(cor, forca * 0.38));
    g.setColorAt(1, alfa(cor, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(c, raio, raio);
}

static void ceu(QPainter &p, const QRectF &r, std::initializer_list<std::pair<double, QColor>> cores)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    for (const auto &[pos, cor] : cores) g.setColorAt(pos, cor);
    p.fillRect(r, g);
}

static void estrelas(QPainter &p, Rnd &r, double L, double A, int n)
{
    p.setPen(Qt::NoPen);
    for (int i = 0; i < n; ++i) {
        const double t = std::pow(r.generateDouble(), 4) * 0.0032 + 0.0007;
        p.setBrush(alfa(QColor("#dff1ff"), entre(r, 0.25, 0.95)));
        p.drawEllipse(QPointF(entre(r, 0, L), entre(r, 0, A)), t * A, t * A);
    }
}

// Linha de relevo irregular, usada em montanhas, dunas e florestas.
static QPainterPath relevo(Rnd &r, double L, double A, double base, double amp, double freq)
{
    const double f1 = entre(r, 0, 6.28), f2 = entre(r, 0, 6.28), f3 = entre(r, 0, 6.28);
    QPainterPath c(QPointF(0, A));
    for (int i = 0; i <= 160; ++i) {
        const double x = i / 160.0, k = x * freq * L / A;
        const double y = std::sin(k + f1) * 0.55 + std::sin(k * 2.3 + f2) * 0.3 + std::sin(k * 5.1 + f3) * 0.12;
        c.lineTo(x * L, base * A - y * amp * A);
    }
    c.lineTo(L, A);
    c.closeSubpath();
    return c;
}

static void nave(QPainter &p, QPointF c, double t, double angulo, const QColor &casco, const QColor &luz)
{
    p.save();
    p.translate(c);
    p.rotate(angulo);
    // Rastro do motor
    QLinearGradient g(QPointF(-t * 3.2, 0), QPointF(-t * 0.8, 0));
    g.setColorAt(0, alfa(luz, 0));
    g.setColorAt(1, alfa(luz, 0.75));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPolygon(QPolygonF{{-t * 3.2, 0}, {-t * 0.8, -t * 0.13}, {-t * 0.8, t * 0.13}});
    brilho(p, {-t * 0.85, 0}, t * 0.7, luz, 0.9);
    // Casco com asas
    QLinearGradient h(QPointF(0, -t * 0.5), QPointF(0, t * 0.5));
    h.setColorAt(0, casco.lighter(230));
    h.setColorAt(0.45, casco.lighter(125));
    h.setColorAt(1, casco.darker(180));
    p.setBrush(h);
    p.drawPolygon(QPolygonF{{t * 1.5, 0}, {t * 0.35, -t * 0.17}, {-t * 0.25, -t * 0.62}, {-t * 0.75, -t * 0.66},
                            {-t * 0.5, -t * 0.2}, {-t * 0.88, -t * 0.15}, {-t * 0.88, t * 0.15}, {-t * 0.5, t * 0.2},
                            {-t * 0.95, t * 0.74}, {-t * 0.4, t * 0.7}, {t * 0.35, t * 0.17}});
    p.setBrush(alfa(luz.lighter(150), 0.9));
    p.drawPolygon(QPolygonF{{t * 0.85, -t * 0.015}, {t * 0.4, -t * 0.08}, {t * 0.22, 0}, {t * 0.42, t * 0.03}});
    p.setPen(QPen(alfa(casco.darker(260), 0.8), t * 0.02));
    p.drawLine(QPointF(-t * 0.8, 0), QPointF(t * 0.2, 0));
    p.drawLine(QPointF(-t * 0.5, -t * 0.2), QPointF(t * 0.35, -t * 0.11));
    p.restore();
}

static void espaco(QPainter &p, Rnd &r, double L, double A, double fx)
{
    ceu(p, {0, 0, L, A}, {{0, "#050b18"}, {0.55, "#0e2036"}, {1, "#1c1433"}});
    p.setCompositionMode(QPainter::CompositionMode_Screen);
    const QColor nuvem[]{"#1f7f98", "#7a3aa8", "#c0407f", "#2a5fb8"};
    for (int i = 0; i < 26; ++i)
        brilho(p, {fx * L + entre(r, -0.75, 0.75) * A, A * (0.45 + entre(r, -0.42, 0.42))}, A * entre(r, 0.14, 0.5), nuvem[i % 4], 0.2);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    estrelas(p, r, L, A, int(260 * L / A));

    // Planeta com anel
    const QPointF c(fx * L + A * 0.16, A * 0.33);
    const double R = A * 0.235;
    brilho(p, c, R * 1.9, "#58d3f0", 0.35);
    auto anel = [&](bool frente) {
        p.save();
        p.translate(c);
        p.rotate(-18);
        p.setClipRect(QRectF(-A, frente ? 0 : -A, 2 * A, A));
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 9; ++i) {
            p.setPen(QPen(alfa(i % 3 ? QColor("#a9e6f5") : QColor("#d79be0"), 0.12 + 0.05 * (i % 4)), R * 0.045));
            p.drawEllipse(QPointF(0, 0), R * (1.4 + i * 0.062), R * (0.3 + i * 0.0155));
        }
        p.restore();
    };
    anel(false);
    QRadialGradient g(c + QPointF(-R * 0.45, -R * 0.5), R * 1.9);
    g.setColorAt(0, "#c9f3fb");
    g.setColorAt(0.25, "#4fa6c4");
    g.setColorAt(0.6, "#1c3f63");
    g.setColorAt(1, "#060d1c");
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(c, R, R);
    QPainterPath disco;
    disco.addEllipse(c, R, R);
    p.save();
    p.setClipPath(disco);
    for (int i = 0; i < 9; ++i) {
        p.setBrush(alfa(i % 2 ? QColor("#0a1a30") : QColor("#bfeaf5"), 0.1));
        p.drawEllipse(c + QPointF(0, R * (-0.85 + i * 0.22)), R * 1.2, R * entre(r, 0.03, 0.1));
    }
    p.restore();
    anel(true);

    // Estação em primeiro plano
    p.setPen(Qt::NoPen);
    for (int lado = 0; lado < 2; ++lado) {
        double x = lado ? L : 0;
        for (int i = 0; i < 9; ++i) {
            const double w = A * entre(r, 0.05, 0.15), alt = A * entre(r, 0.06, 0.32) * (1 - i * 0.085);
            QRectF b(lado ? x - w : x, A - alt, w, alt);
            QLinearGradient m(b.topLeft(), b.bottomLeft());
            m.setColorAt(0, "#1f3448");
            m.setColorAt(1, "#060b14");
            p.setBrush(m);
            p.drawRect(b);
            p.setBrush(alfa(QColor("#7fe3f7"), 0.55));
            p.drawRect(QRectF(b.left(), b.top(), b.width(), A * 0.0025));
            for (int j = 0; j < 7; ++j) {
                p.setBrush(alfa(j % 4 ? QColor("#8fe6ff") : QColor("#ff6a5a"), entre(r, 0.35, 0.9)));
                p.drawRect(QRectF(entre(r, b.left(), b.right() - A * 0.012), entre(r, b.top() + A * 0.01, A), A * 0.011, A * 0.0035));
            }
            x += lado ? -w * 0.86 : w * 0.86;
        }
    }
    nave(p, {fx * L + A * 0.02, A * 0.6}, A * 0.15, -20, "#4b6478", "#5fe0ff");
    nave(p, {fx * L - A * 0.27, A * 0.4}, A * 0.045, -20, "#3c5265", "#5fe0ff");
    nave(p, {fx * L - A * 0.17, A * 0.27}, A * 0.026, -20, "#3c5265", "#ff9b6a");
}

static void cidade(QPainter &p, Rnd &r, double L, double A, double fx)
{
    ceu(p, {0, 0, L, A}, {{0, "#0b0a24"}, {0.42, "#3a1560"}, {0.66, "#c02f86"}, {0.74, "#ff7a8a"}, {1, "#160a26"}});
    estrelas(p, r, L, A * 0.4, 70);
    brilho(p, {fx * L, A * 0.62}, A * 0.75, "#ff4fa3", 0.55);
    const QColor tom[]{"#6a2476", "#3a1a5a", "#1a1138"};
    const QColor janelas[]{"#ffb0d8", "#7ff0ff", "#ffd27a"};
    for (int c = 0; c < 3; ++c) {
        for (double x = -A * 0.05; x < L;) {
            const double w = A * entre(r, 0.06, 0.13) * (1 + c * 0.35);
            // Abre um vale no centro para a rua aparecer.
            const double d = std::min(1.0, std::abs(x + w / 2 - fx * L) / (A * 0.42));
            const double alt = A * (entre(r, 0.18, 0.34) + d * (0.13 + c * 0.12));
            const QRectF b(x, A * 0.8 - alt, w, alt + A * 0.2);
            if (!(c == 2 && d < 0.55)) {
                QLinearGradient g(b.topLeft(), b.bottomLeft());
                g.setColorAt(0, tom[c].lighter(115));
                g.setColorAt(1, tom[c].darker(150));
                p.setPen(Qt::NoPen);
                p.setBrush(g);
                p.drawRect(b);
                if (r.bounded(3) == 0) p.drawRect(QRectF(b.center().x(), b.top() - A * 0.06, A * 0.004, A * 0.06));
                const double q = A * (0.007 + c * 0.0025);
                const QColor cor = janelas[r.bounded(3)];
                for (double jy = b.top() + q * 2; jy < A * 0.82; jy += q * 2.4)
                    for (double jx = b.left() + q * 1.4; jx < b.right() - q * 1.6; jx += q * 2)
                        if (r.bounded(100) < 34) {
                            p.setBrush(alfa(cor, entre(r, 0.2, 0.85) * (0.45 + c * 0.25)));
                            p.drawRect(QRectF(jx, jy, q, q * 1.2));
                        }
                if (c > 0 && r.bounded(2)) {
                    const QColor n = r.bounded(2) ? QColor("#29e7ff") : QColor("#ff3fa0");
                    const QRectF s(b.left() + w * 0.72, b.top() + alt * 0.18, w * 0.16, alt * 0.36);
                    brilho(p, s.center(), alt * 0.3, n, 0.5);
                    p.setPen(QPen(n.lighter(135), A * 0.004));
                    p.setBrush(alfa(n, 0.25));
                    p.drawRoundedRect(s, A * 0.004, A * 0.004);
                }
            }
            x += w * entre(r, 0.95, 1.25);
        }
    }
    // Rua molhada
    const double h = A * 0.8;
    ceu(p, {0, h, L, A - h}, {{0, "#4a1a5e"}, {0.3, "#1d0f33"}, {1, "#08060f"}});
    p.setCompositionMode(QPainter::CompositionMode_Screen);
    for (int i = 0; i < 80; ++i) {
        const QColor n = i % 3 ? (i % 2 ? QColor("#ff3fa0") : QColor("#29e7ff")) : QColor("#ffb36a");
        const double x = entre(r, 0, L), y = entre(r, h, A), w = A * entre(r, 0.02, 0.1);
        QLinearGradient g(QPointF(x - w, 0), QPointF(x + w, 0));
        g.setColorAt(0, alfa(n, 0));
        g.setColorAt(0.5, alfa(n, 0.42));
        g.setColorAt(1, alfa(n, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRect(QRectF(x - w, y, 2 * w, A * 0.003));
    }
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    // Personagem de costas, com casaco longo
    const double cx = fx * L, pe = A * 0.93, t = A * 0.27;
    brilho(p, {cx, pe - t * 0.6}, t * 0.85, "#ff8ac4", 0.4);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0a0614"));
    p.drawEllipse(QPointF(cx, pe - t * 0.93), t * 0.062, t * 0.078);
    QPainterPath casaco(QPointF(cx - t * 0.045, pe - t * 0.86));
    casaco.cubicTo(cx - t * 0.2, pe - t * 0.82, cx - t * 0.15, pe - t * 0.55, cx - t * 0.12, pe - t * 0.5);
    casaco.lineTo(cx - t * 0.2, pe - t * 0.14);
    casaco.lineTo(cx + t * 0.2, pe - t * 0.12);
    casaco.lineTo(cx + t * 0.12, pe - t * 0.5);
    casaco.cubicTo(cx + t * 0.15, pe - t * 0.55, cx + t * 0.2, pe - t * 0.82, cx + t * 0.045, pe - t * 0.86);
    p.drawPath(casaco);
    p.drawRect(QRectF(cx - t * 0.1, pe - t * 0.16, t * 0.065, t * 0.16));
    p.drawRect(QRectF(cx + t * 0.035, pe - t * 0.16, t * 0.065, t * 0.16));
    p.setPen(QPen(QColor("#29e7ff"), t * 0.012, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(cx + t * 0.165, pe - t * 0.66), QPointF(cx + t * 0.2, pe - t * 0.15));
}

static void corrida(QPainter &p, Rnd &r, double L, double A, double fx)
{
    ceu(p, {0, 0, L, A}, {{0, "#0a0a22"}, {0.35, "#2b1250"}, {0.52, "#e0503a"}, {0.56, "#ffb45a"}, {0.57, "#1b0d2b"}, {1, "#0a0714"}});
    const double h = A * 0.56, cx = fx * L;
    estrelas(p, r, L, A * 0.4, int(120 * L / A));
    // Buraco negro com disco de luz
    const QPointF b(cx, h - A * 0.2);
    const double R = A * 0.135;
    brilho(p, b, R * 3.4, "#ff8a3a", 0.75);
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < 10; ++i) {
        p.setPen(QPen(alfa(i < 4 ? QColor("#fff0c8") : QColor("#ff9a4a"), 0.6 - i * 0.05), R * 0.05));
        p.drawEllipse(b, R * (1.04 + i * 0.04), R * (1.04 + i * 0.04));
        p.drawEllipse(b + QPointF(0, R * 0.12), R * (1.5 + i * 0.13), R * (0.09 + i * 0.018));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#05030a"));
    p.drawChord(QRectF(b.x() - R, b.y() - R, 2 * R, 2 * R), 0, 180 * 16);
    p.drawEllipse(b, R * 0.96, R * 0.96);
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < 6; ++i) {
        p.setPen(QPen(alfa(QColor("#ffe0a0"), 0.5 - i * 0.06), R * 0.045));
        p.drawArc(QRectF(b.x() - R * 1.9, b.y() - R * 0.06 + i * R * 0.012, R * 3.8, R * 0.42), 180 * 16, 180 * 16);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#170a26"));
    p.drawPath(relevo(r, L, A, 0.555, 0.035, 5));
    ceu(p, {0, h, L, A - h}, {{0, "#3b1548"}, {0.35, "#1a0d2c"}, {1, "#07050e"}});
    // Pista em perspectiva
    auto faixa = [&](double a, double c, const QColor &cor) {
        p.setPen(Qt::NoPen);
        p.setBrush(cor);
        p.drawPolygon(QPolygonF{{cx + a * A * 0.012, h}, {cx + c * A * 0.012, h}, {cx + c * A, A * 1.02}, {cx + a * A, A * 1.02}});
    };
    faixa(-0.95, 0.95, "#1a1428");
    faixa(-0.99, -0.93, "#29e7ff");
    faixa(0.93, 0.99, "#ff3f7f");
    for (int i = 0; i < 9; ++i) {
        const double a = std::pow(i / 9.0, 2.2), c = std::pow((i + 0.5) / 9.0, 2.2);
        for (double x : {-0.31, 0.31})
            p.setBrush(alfa(QColor("#ffffff"), 0.55)), p.drawPolygon(QPolygonF{
                {cx + x * a * A - a * A * 0.01, h + a * (A - h)}, {cx + x * a * A + a * A * 0.01, h + a * (A - h)},
                {cx + x * c * A + c * A * 0.01, h + c * (A - h)}, {cx + x * c * A - c * A * 0.01, h + c * (A - h)}});
    }
    // Riscos de velocidade
    for (int i = 0; i < 60; ++i) {
        const double ang = entre(r, 0.06, 3.08), d0 = entre(r, 0.25, 0.9), d1 = d0 + entre(r, 0.1, 0.45);
        const QColor n = i % 3 == 0 ? QColor("#29e7ff") : i % 3 == 1 ? QColor("#ff3f7f") : QColor("#ffc07a");
        const QPointF a(cx + std::cos(ang) * d0 * A, h + std::sin(ang) * d0 * A * 0.55), c(cx + std::cos(ang) * d1 * A, h + std::sin(ang) * d1 * A * 0.55);
        QLinearGradient g(a, c);
        g.setColorAt(0, alfa(n, 0));
        g.setColorAt(1, alfa(n, 0.65));
        p.setPen(QPen(g, A * 0.003 * (1 + d0)));
        p.drawLine(a, c);
    }
    // Carro visto de trás
    const double w = A * 0.17, y = A * 0.83;
    p.setPen(Qt::NoPen);
    p.setBrush(alfa(Qt::black, 0.6));
    p.drawEllipse(QPointF(cx, y + w * 0.34), w * 1.25, w * 0.12);
    p.setBrush(QColor("#08070c"));
    p.drawRoundedRect(QRectF(cx - w * 1.03, y - w * 0.06, w * 0.34, w * 0.42), w * 0.08, w * 0.08);
    p.drawRoundedRect(QRectF(cx + w * 0.69, y - w * 0.06, w * 0.34, w * 0.42), w * 0.08, w * 0.08);
    QLinearGradient cg(QPointF(0, y - w * 0.5), QPointF(0, y + w * 0.3));
    cg.setColorAt(0, "#7fa8d8");
    cg.setColorAt(0.4, "#2c4270");
    cg.setColorAt(1, "#0e1428");
    p.setBrush(cg);
    QPainterPath corpo(QPointF(cx - w, y + w * 0.24));
    corpo.cubicTo(cx - w * 1.02, y - w * 0.08, cx - w * 0.8, y - w * 0.14, cx - w * 0.6, y - w * 0.16);
    corpo.cubicTo(cx - w * 0.42, y - w * 0.52, cx + w * 0.42, y - w * 0.52, cx + w * 0.6, y - w * 0.16);
    corpo.cubicTo(cx + w * 0.8, y - w * 0.14, cx + w * 1.02, y - w * 0.08, cx + w, y + w * 0.24);
    corpo.closeSubpath();
    p.drawPath(corpo);
    p.setBrush(QColor("#0b1222"));
    p.drawPolygon(QPolygonF{{cx - w * 0.47, y - w * 0.17}, {cx - w * 0.33, y - w * 0.38}, {cx + w * 0.33, y - w * 0.38}, {cx + w * 0.47, y - w * 0.17}});
    p.setBrush(QColor("#1a2440"));
    p.drawRoundedRect(QRectF(cx - w * 1.02, y - w * 0.36, w * 2.04, w * 0.06), w * 0.02, w * 0.02);
    for (int s : {-1, 1}) {
        brilho(p, {cx + s * w * 0.66, y + w * 0.02}, w * 0.5, "#ff2f4f", 0.8);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ff8a96"));
        p.drawRoundedRect(QRectF(cx + s * w * 0.66 - w * 0.2, y, w * 0.4, w * 0.045), w * 0.02, w * 0.02);
        brilho(p, {cx + s * w * 0.18, y + w * 0.2}, w * 0.24, "#59d8ff", 0.95);
    }
}

static void pinheiro(QPainter &p, double x, double base, double h)
{
    QPolygonF f;
    const int n = 6;
    f << QPointF(x, base - h);
    for (int i = 1; i <= n; ++i) {
        const double y = base - h + h * 0.93 * i / n, w = h * 0.21 * i / n;
        f << QPointF(x + w, y) << QPointF(x + w * 0.5, y - h * 0.02);
    }
    for (int i = n; i >= 1; --i) {
        const double y = base - h + h * 0.93 * i / n, w = h * 0.21 * i / n;
        f << QPointF(x - w * 0.5, y - h * 0.02) << QPointF(x - w, y);
    }
    p.drawPolygon(f);
    p.drawRect(QRectF(x - h * 0.02, base - h * 0.1, h * 0.04, h * 0.14));
}

static void floresta(QPainter &p, Rnd &r, double L, double A, double fx)
{
    ceu(p, {0, 0, L, A}, {{0, "#0d2233"}, {0.35, "#24566a"}, {0.6, "#7fb0a8"}, {0.75, "#e0d9b0"}, {1, "#2b4a44"}});
    estrelas(p, r, L, A * 0.3, 60);
    const QPointF lua(fx * L + A * 0.13, A * 0.23);
    brilho(p, lua, A * 0.42, "#fff2cc", 0.55);
    p.setBrush(QColor("#fff6dc"));
    p.drawEllipse(lua, A * 0.07, A * 0.07);
    const QColor tons[]{"#6d9f9d", "#46797c", "#2a585c", "#173e42", "#0b2628", "#051516"};
    for (int c = 0; c < 6; ++c) {
        const double base = 0.5 + c * 0.085;
        const QPainterPath m = relevo(r, L, A, base, 0.13 - c * 0.017, 2.2 + c * 0.5);
        QLinearGradient g(0, (base - 0.12) * A, 0, (base + 0.14) * A);
        g.setColorAt(0, tons[c]);
        g.setColorAt(1, c < 4 ? tons[c].lighter(150) : tons[c].darker(140));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawPath(m);
        if (c < 2) continue;
        p.setBrush(tons[c].darker(108));
        const double h = A * (0.035 + (c - 2) * 0.05);
        for (double x = 0; x < L; x += h * entre(r, 0.2, 0.55)) {
            if (c == 5 && std::abs(x - fx * L) < A * 0.24) continue;  // clareira
            double y = 0;
            for (int i = 0; i < 160; ++i)
                if (m.elementAt(i + 1).x >= x) { y = m.elementAt(i + 1).y; break; }
            pinheiro(p, x, y + h * 0.12, h * entre(r, 0.75, 1.3));
        }
    }
    // Cabana com luz acesa na clareira
    const double cx = fx * L, y = A * 0.9, t = A * 0.1;
    brilho(p, {cx, y - t * 0.3}, t * 2.6, "#ffb85a", 0.55);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#1a120e"));
    p.drawRect(QRectF(cx - t * 0.7, y - t * 0.6, t * 1.4, t * 0.75));
    p.drawRect(QRectF(cx + t * 0.35, y - t * 1.25, t * 0.16, t * 0.5));
    p.setBrush(QColor("#0e0a09"));
    p.drawPolygon(QPolygonF{{cx - t * 0.92, y - t * 0.55}, {cx, y - t * 1.25}, {cx + t * 0.92, y - t * 0.55}});
    p.setBrush(QColor("#ffcf7a"));
    p.drawRect(QRectF(cx - t * 0.48, y - t * 0.4, t * 0.3, t * 0.28));
    p.drawRect(QRectF(cx + t * 0.2, y - t * 0.4, t * 0.3, t * 0.28));
    p.setBrush(QColor("#e89a4a"));
    p.drawRect(QRectF(cx - t * 0.1, y - t * 0.38, t * 0.2, t * 0.53));
}

static void mar(QPainter &p, Rnd &r, double L, double A, double fx)
{
    ceu(p, {0, 0, L, A}, {{0, "#142a4a"}, {0.35, "#476b8f"}, {0.56, "#f0a878"}, {0.6, "#ffd9a0"}, {0.605, "#2f5670"}, {1, "#06121f"}});
    const double h = A * 0.6;
    const QPointF sol(fx * L - A * 0.2, h - A * 0.04);
    brilho(p, sol, A * 0.65, "#ffd08a", 0.75);
    p.setBrush(QColor("#fff0cc"));
    p.setPen(Qt::NoPen);
    p.save();
    p.setClipRect(QRectF(0, 0, L, h));
    p.drawEllipse(sol, A * 0.075, A * 0.075);
    for (int i = 0; i < 26; ++i) {
        const double x = entre(r, 0, L), y = A * entre(r, 0.08, 0.5), w = A * entre(r, 0.12, 0.38);
        QRadialGradient g(QPointF(0, 0), 1);
        g.setColorAt(0, alfa(i % 2 ? QColor("#ffc8a0") : QColor("#8aa6c4"), 0.28));
        g.setColorAt(1, alfa(QColor("#ffc8a0"), 0));
        p.save();
        p.translate(x, y);
        p.scale(w, w * 0.09);
        p.setBrush(g);
        p.drawEllipse(QPointF(0, 0), 1, 1);
        p.restore();
    }
    p.restore();
    for (int i = 0; i < 520; ++i) {
        const double k = std::pow(r.generateDouble(), 1.6), y = h + k * (A - h), w = A * (0.008 + k * 0.075);
        const double x = entre(r, 0, L), perto = std::exp(-std::pow((x - sol.x()) / (A * (0.08 + k * 0.22)), 2));
        p.setBrush(alfa(perto > 0.25 ? QColor("#ffdca0") : QColor("#7fb2c8"), 0.1 + perto * 0.55));
        p.drawEllipse(QPointF(x, y), w, A * (0.0012 + k * 0.003));
    }
    // Ilha e farol
    const double cx = fx * L + A * 0.13;
    QPainterPath ilha(QPointF(cx - A * 0.34, h + A * 0.1));
    ilha.cubicTo(cx - A * 0.2, h + A * 0.04, cx - A * 0.16, h - A * 0.07, cx - A * 0.03, h - A * 0.075);
    ilha.cubicTo(cx + A * 0.1, h - A * 0.08, cx + A * 0.13, h + A * 0.02, cx + A * 0.34, h + A * 0.1);
    ilha.closeSubpath();
    QLinearGradient ig(0, h - A * 0.08, 0, h + A * 0.1);
    ig.setColorAt(0, "#3b3f4a");
    ig.setColorAt(1, "#0b1520");
    p.setBrush(ig);
    p.drawPath(ilha);
    const double topo = h - A * 0.42, b = h - A * 0.07;
    const QPointF luz(cx, topo + A * 0.02);
    for (int s : {-1, 1}) {
        QLinearGradient g(luz, luz + QPointF(s * A * 0.75, 0));
        g.setColorAt(0, alfa(QColor("#fff3c4"), 0.6));
        g.setColorAt(1, alfa(QColor("#fff3c4"), 0));
        p.setBrush(g);
        p.drawPolygon(QPolygonF{luz, luz + QPointF(s * A * 0.75, -A * 0.12), luz + QPointF(s * A * 0.75, A * 0.03)});
    }
    QLinearGradient fg(cx - A * 0.03, 0, cx + A * 0.03, 0);
    fg.setColorAt(0, "#fbe6d0");
    fg.setColorAt(0.5, "#c9b7ae");
    fg.setColorAt(1, "#4a4a58");
    p.setBrush(fg);
    p.drawPolygon(QPolygonF{{cx - A * 0.02, topo + A * 0.05}, {cx + A * 0.02, topo + A * 0.05}, {cx + A * 0.034, b}, {cx - A * 0.034, b}});
    p.setBrush(alfa(QColor("#a8323a"), 0.92));
    for (double k : {0.15, 0.5, 0.82}) {
        const double y0 = topo + A * 0.05 + (b - topo - A * 0.05) * k, y1 = y0 + A * 0.05, w = A * (0.02 + 0.014 * k);
        p.drawPolygon(QPolygonF{{cx - w, y0}, {cx + w, y0}, {cx + w + A * 0.002, y1}, {cx - w - A * 0.002, y1}});
    }
    p.setBrush(QColor("#22242e"));
    p.drawRect(QRectF(cx - A * 0.028, topo + A * 0.042, A * 0.056, A * 0.01));
    p.drawPolygon(QPolygonF{{cx - A * 0.022, topo}, {cx, topo - A * 0.028}, {cx + A * 0.022, topo}});
    p.setBrush(QColor("#fff3c4"));
    p.drawRect(QRectF(cx - A * 0.014, topo, A * 0.028, A * 0.042));
    brilho(p, luz, A * 0.13, "#fff3c4", 0.9);
    // Veleiro
    const double vx = fx * L - A * 0.17, vy = h + A * 0.17, t = A * 0.11;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0a141e"));
    p.drawPolygon(QPolygonF{{vx - t * 0.62, vy - t * 0.08}, {vx + t * 0.7, vy - t * 0.1}, {vx + t * 0.45, vy + t * 0.16}, {vx - t * 0.45, vy + t * 0.16}});
    p.setBrush(QColor("#e9d3b8"));
    p.drawPolygon(QPolygonF{{vx + t * 0.05, vy - t * 1.35}, {vx + t * 0.05, vy - t * 0.16}, {vx + t * 0.62, vy - t * 0.2}});
    p.setBrush(QColor("#b79a86"));
    p.drawPolygon(QPolygonF{{vx, vy - t * 1.2}, {vx, vy - t * 0.16}, {vx - t * 0.5, vy - t * 0.18}});
}

static void deserto(QPainter &p, Rnd &r, double L, double A, double fx)
{
    ceu(p, {0, 0, L, A}, {{0, "#2a1640"}, {0.3, "#8a3350"}, {0.55, "#f08a4a"}, {0.68, "#ffd890"}, {1, "#5a2a22"}});
    estrelas(p, r, L, A * 0.25, 60);
    const QPointF s1(fx * L - A * 0.1, A * 0.42), s2(fx * L + A * 0.2, A * 0.25);
    brilho(p, s1, A * 0.6, "#ffe0a0", 0.7);
    brilho(p, s2, A * 0.26, "#ff9a7a", 0.7);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#fff4d4"));
    p.drawEllipse(s1, A * 0.1, A * 0.1);
    p.setBrush(QColor("#ffc4a4"));
    p.drawEllipse(s2, A * 0.038, A * 0.038);
    p.setBrush(alfa(QColor("#a8504a"), 0.75));
    p.drawPath(relevo(r, L, A, 0.62, 0.035, 4));
    // Ruínas: colunas e arco
    auto monolito = [&](double x, double base, double w, double h, const QColor &c) {
        QLinearGradient g(x - w, 0, x + w, 0);
        g.setColorAt(0, c.lighter(165));
        g.setColorAt(0.35, c);
        g.setColorAt(1, c.darker(170));
        p.setBrush(g);
        p.drawPolygon(QPolygonF{{x - w * 0.8, base - h}, {x + w * 0.62, base - h * 0.96}, {x + w, base}, {x - w, base}});
    };
    for (int i = 0; i < 7; ++i)
        monolito(fx * L + A * (-0.55 + i * 0.2 + entre(r, -0.03, 0.03)), A * 0.7, A * entre(r, 0.012, 0.025), A * entre(r, 0.08, 0.2), "#6e3440");
    const double ax = fx * L + A * 0.1;
    monolito(ax - A * 0.1, A * 0.75, A * 0.026, A * 0.32, "#58283a");
    monolito(ax + A * 0.1, A * 0.75, A * 0.026, A * 0.32, "#58283a");
    p.setBrush(QColor("#6a3040"));
    p.drawPolygon(QPolygonF{{ax - A * 0.14, A * 0.43}, {ax + A * 0.14, A * 0.425}, {ax + A * 0.125, A * 0.475}, {ax - A * 0.13, A * 0.48}});
    const QColor areia[]{"#d9824e", "#b85f42", "#83403a", "#431f2a"};
    for (int c = 0; c < 4; ++c) {
        const double base = 0.71 + c * 0.075;
        QLinearGradient g(0, (base - 0.05) * A, 0, (base + 0.18) * A);
        g.setColorAt(0, areia[c].lighter(135));
        g.setColorAt(1, areia[c].darker(150));
        p.setBrush(g);
        p.drawPath(relevo(r, L, A, base, 0.032, 2.4));
    }
    // Viajante com capa e pegadas
    const double cx = fx * L - A * 0.06, pe = A * 0.86, t = A * 0.14;
    p.setBrush(alfa(QColor("#1c0a14"), 0.5));
    for (int i = 0; i < 9; ++i) p.drawEllipse(QPointF(cx - A * 0.012 * i + (i % 2) * A * 0.012, pe + i * A * 0.015), A * 0.006, A * 0.003);
    p.setBrush(QColor("#1c0a14"));
    p.drawEllipse(QPointF(cx, pe - t * 0.92), t * 0.075, t * 0.085);
    QPainterPath capa(QPointF(cx - t * 0.05, pe - t * 0.86));
    capa.cubicTo(cx - t * 0.2, pe - t * 0.6, cx - t * 0.3, pe - t * 0.4, cx - t * 0.55, pe - t * 0.28);
    capa.cubicTo(cx - t * 0.3, pe - t * 0.22, cx - t * 0.16, pe - t * 0.2, cx - t * 0.12, pe);
    capa.lineTo(cx + t * 0.12, pe);
    capa.cubicTo(cx + t * 0.18, pe - t * 0.5, cx + t * 0.14, pe - t * 0.8, cx + t * 0.05, pe - t * 0.86);
    p.drawPath(capa);
}

static void generico(QPainter &p, Rnd &r, double L, double A, double fx)
{
    const double tom = r.generateDouble();
    auto cor = [&](double d, double s, double v) { return QColor::fromHsvF(float(std::fmod(tom + d, 1.0)), float(s), float(v)); };
    QLinearGradient g(0, 0, L, A);
    g.setColorAt(0, cor(0, 0.62, 0.42));
    g.setColorAt(1, cor(0.12, 0.7, 0.13));
    p.fillRect(QRectF(0, 0, L, A), g);
    p.setCompositionMode(QPainter::CompositionMode_Screen);
    brilho(p, {fx * L + A * 0.25, A * 0.2}, A * 0.8, cor(0.06, 0.6, 0.8), 0.5);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setBrush(Qt::NoBrush);
    const QPointF c(fx * L + A * 0.2, A * 0.3);
    for (int i = 1; i < 9; ++i) {
        p.setPen(QPen(alfa(Qt::white, 0.11 - i * 0.01), A * 0.004));
        p.drawEllipse(c, A * 0.12 * i, A * 0.12 * i);
    }
}

QString Arte::codificar(const QString &tema, const QString &nome, const QString &capa, const QString &heroi)
{
    QJsonObject o{{"t", tema}, {"n", nome}, {"c", capa}};
    if (!heroi.isEmpty()) o.insert("h", heroi);
    return QString::fromLatin1(QJsonDocument(o).toJson(QJsonDocument::Compact)
                                   .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QImage Arte::pintar(const QString &tema, const QString &nome, const QSize &t, double foco)
{
    QImage img(t, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    quint32 semente = 2166136261u;  // FNV-1a: igual em todas as execuções
    for (QChar c : nome) semente = (semente ^ c.unicode()) * 16777619u;
    Rnd r(semente);
    const double L = t.width(), A = t.height();
    if (tema == "espaco") espaco(p, r, L, A, foco);
    else if (tema == "cidade") cidade(p, r, L, A, foco);
    else if (tema == "corrida") corrida(p, r, L, A, foco);
    else if (tema == "floresta") floresta(p, r, L, A, foco);
    else if (tema == "mar") mar(p, r, L, A, foco);
    else if (tema == "deserto") deserto(p, r, L, A, foco);
    else generico(p, r, L, A, foco);
    return img;
}

QImage Arte::foto(const QString &arquivo, const QSize &t)
{
    QImageReader l(arquivo);
    l.setAutoTransform(true);
    const QImage i = l.read();
    if (i.isNull()) return i;
    const int lado = std::min(i.width(), i.height());
    QImage r(t, QImage::Format_ARGB32_Premultiplied);
    r.fill(Qt::transparent);
    QPainter p(&r);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath c;
    c.addEllipse(QRectF(QPointF(0, 0), QSizeF(t)));
    p.setClipPath(c);
    p.drawImage(QRectF(QPointF(0, 0), QSizeF(t)), i, QRectF((i.width() - lado) / 2.0, (i.height() - lado) / 2.0, lado, lado));
    p.end();
    return r;
}

QImage Arte::fundo(const QSize &t, const QString &tema)
{
    if (Fundos::tem(tema)) return Fundos::base(tema, t);
    // Cor de base e as três manchas de luz (direita em cima, esquerda, direita embaixo).
    struct Cores { double base[3], a[3], b[3], c[3]; };
    static const QHash<QString, Cores> temas{
        {"noite", {{6, 12, 20}, {8, 30, 32}, {6, 27, 27}, {30, 6, 38}}},
        {"grafite", {{17, 18, 20}, {20, 21, 24}, {14, 15, 18}, {16, 17, 22}}},
        {"preto", {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}}},
        {"violeta", {{14, 9, 26}, {44, 14, 52}, {20, 16, 54}, {56, 10, 40}}},
        {"floresta", {{6, 16, 13}, {10, 40, 26}, {14, 34, 18}, {4, 30, 36}}},
        {"vinho", {{20, 8, 13}, {52, 12, 24}, {34, 14, 16}, {44, 20, 8}}}};
    const Cores k = temas.value(tema, temas["noite"]);
    if (tema == "preto") { QImage p(t, QImage::Format_RGB32); p.fill(Qt::black); return p; }
    // Calculado ponto a ponto com ruído leve, senão o degradê escuro fica em faixas na TV.
    QImage img(t, QImage::Format_RGB32);
    Rnd r(7);
    const double L = t.width(), A = t.height(), prop = L / A;
    auto mancha = [](double x, double y, double cx, double cy, double raio) {
        const double d = std::hypot(x - cx, y - cy) / raio;
        return d >= 1 ? 0.0 : (1 - d) * (1 - d) * (1 + 2 * d);
    };
    for (int j = 0; j < t.height(); ++j) {
        auto *linha = reinterpret_cast<QRgb *>(img.scanLine(j));
        const double y = j / A;
        for (int i = 0; i < t.width(); ++i) {
            const double x = i / L * prop;
            const double a = mancha(x, y, prop * 0.86, 0.12, 0.85), b = mancha(x, y, 0, 0.6, 0.75), c = mancha(x, y, prop * 0.95, 1.0, 0.6);
            const double n = r.generateDouble() - 0.5;
            auto v = [&](double x) { return qBound(0, int(std::lround(x + n)), 255); };
            auto cor = [&](int q) { return v(k.base[q] + a * k.a[q] + b * k.b[q] + c * k.c[q]); };
            linha[i] = qRgb(cor(0), cor(1), cor(2));
        }
    }
    return img;
}

static QImage lerCapa(const QString &arq, const QSize &t)
{
    QImageReader l(arq);
    l.setAutoTransform(true);
    QSize s = l.size();
    if (s.isValid()) {
        // Decodifica já reduzido: uma capa de 4K não ocupa memória à toa.
        if (l.transformation() & QImageIOHandler::TransformationRotate90) s.transpose();
        QSize alvo = s.scaled(t, Qt::KeepAspectRatioByExpanding);
        if (l.transformation() & QImageIOHandler::TransformationRotate90) alvo.transpose();
        if (alvo.width() < l.size().width()) l.setScaledSize(alvo);
    }
    QImage i = l.read();
    if (i.isNull()) return i;
    i = i.scaled(t, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return i.copy((i.width() - t.width()) / 2, (i.height() - t.height()) / 2, t.width(), t.height());
}

QImage ProvedorArte::requestImage(const QString &id, QSize *tamanho, const QSize &pedido)
{
    const QStringList partes = id.split('/');
    const QString tipo = partes.value(0);
    const QSize t = pedido.width() > 0 && pedido.height() > 0 ? pedido : QSize(300, 400);
    if (tamanho) *tamanho = t;
    if (tipo == "fundo") return Arte::fundo(t, partes.value(1));
    if (tipo == "vivo") return Fundos::peca(partes.value(1), t);
    if (tipo == "foto") return Arte::foto(QUrl::fromPercentEncoding(id.section('/', 2).toUtf8()), t);

    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromBase64(partes.value(1).toLatin1(), QByteArray::Base64UrlEncoding)).object();
    QImage img;
    const bool heroi = tipo == "heroi";
    if (const QString h = o["h"].toString(); heroi && !h.isEmpty()) img = lerCapa(h, t);
    if (const QString c = o["c"].toString(); img.isNull() && !c.isEmpty()) {
        // Capa vertical não serve de fundo largo: no herói ela vira só um clima desfocado.
        img = lerCapa(c, heroi ? QSize(20, 9) : t);
        if (heroi && !img.isNull())
            img = img.scaled(t / 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .scaled(t, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    if (img.isNull()) img = Arte::pintar(o["t"].toString(), o["n"].toString(), t, heroi ? 0.68 : 0.5);
    if (heroi) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        // Some à esquerda (texto) e embaixo (cartões), revelando o fundo do sistema.
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        QLinearGradient h(0, 0, t.width(), 0), v(0, 0, 0, t.height());
        h.setColorAt(0.12, Qt::transparent);
        h.setColorAt(0.34, QColor(0, 0, 0, 70));
        h.setColorAt(0.6, QColor(0, 0, 0, 225));
        h.setColorAt(1, QColor(0, 0, 0, 225));
        v.setColorAt(0, Qt::black);
        v.setColorAt(0.6, Qt::black);
        v.setColorAt(0.98, Qt::transparent);
        p.fillRect(img.rect(), h);
        p.fillRect(img.rect(), v);
        return img;
    }

    const double raio = partes.value(2).toDouble() / 1000.0 * t.width();
    if (raio <= 0) return img;
    QImage s(t, QImage::Format_ARGB32_Premultiplied);
    s.fill(Qt::transparent);
    QPainter p(&s);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(img));
    p.drawRoundedRect(QRectF(QPointF(0, 0), QSizeF(t)), raio, raio);
    return s;
}
