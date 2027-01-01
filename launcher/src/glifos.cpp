#include "glifos.h"
#include <QFile>
#include <QHash>
#include <QIcon>
#include <QPainter>
#include <QSvgRenderer>

// Desenhados em uma grade de 24x24. "COR" é trocado na hora de pintar.
static const QHash<QString, QByteArray> &mapa()
{
    static const QHash<QString, QByteArray> m{
        {"inicio", "<path d='M3.5 11 12 4l8.5 7'/><path d='M6 9.5V20h4.5v-5.5h3V20H18V9.5'/>"},
        {"biblioteca", "<rect x='4' y='4' width='6.5' height='6.5' rx='1.4'/><rect x='13.5' y='4' width='6.5' height='6.5' rx='1.4'/><rect x='4' y='13.5' width='6.5' height='6.5' rx='1.4'/><rect x='13.5' y='13.5' width='6.5' height='6.5' rx='1.4'/>"},
        {"nuvem", "<path d='M7 18.5h10.2a4 4 0 0 0 .6-7.95A6 6 0 0 0 6.3 9.6 4.5 4.5 0 0 0 7 18.5Z'/>"},
        {"pausa", "<rect x='6.5' y='5' width='3.6' height='14' rx='1.2'/><rect x='13.9' y='5' width='3.6' height='14' rx='1.2'/>"},
        {"atualizar", "<path d='M19.5 12a7.5 7.5 0 1 1-2.2-5.3'/><path d='M19.8 3.6v4.1h-4.1'/>"},
        {"conta", "<circle cx='12' cy='8.2' r='4'/><path d='M4.5 20c.7-4 3.7-6 7.5-6s6.8 2 7.5 6'/>"},
        {"chave", "<circle cx='8' cy='15.5' r='4'/><path d='m11 12.6 8.5-8.5M16 7.6l2.8 2.8'/>"},
        {"fixar", "<path d='M9 4h6l-1 6.5 3 3v1.5H7v-1.5l3-3L9 4Z'/><path d='M12 15v5.5'/>"},
        {"presente", "<rect x='4' y='10' width='16' height='10' rx='1.6'/><path d='M3 7h18v3H3zM12 7v13'/><path d='M12 7c-1.5-3.6-5.5-4-5.5-1.8C6.5 7 9.500 7 12 7Zm0 0c1.500-3.600 5.500-4 5.500-1.800C17.500 7 14.500 7 12 7Z'/>"},
        {"cadeado", "<rect x='5' y='10.500' width='14' height='9.500' rx='2'/><path d='M8 10.500V8a4 4 0 0 1 8 0v2.500'/>"},
        {"loja", "<path d='M3 4h2.4l2.4 11h10l2.2-7.8H6.2'/><circle cx='9' cy='19' r='1.5'/><circle cx='16.8' cy='19' r='1.5'/>"},
        {"terminal", "<rect x='3' y='4.5' width='18' height='15' rx='2.2'/><path d='m7 9 3 3-3 3M12.5 15H17'/>"},
        {"apps", "<rect x='4' y='4' width='6.5' height='6.5' rx='1.4'/><circle cx='16.75' cy='7.25' r='3.25'/><rect x='4' y='13.5' width='6.5' height='6.5' rx='1.4'/><path d='M16.75 13.5v6.5M13.5 16.75H20'/>"},
        {"engrenagem", "<circle cx='12' cy='12' r='3.1'/><path d='M12 2.8v2.7M12 18.5v2.7M2.8 12h2.7M18.5 12h2.7M5.5 5.5l1.9 1.9M16.6 16.6l1.9 1.9M18.5 5.5l-1.9 1.9M7.4 16.6l-1.9 1.9'/><circle cx='12' cy='12' r='6.6'/>"},
        {"controle", "<path d='M8 6.5h8c3 0 4.4 2 4.9 5l.6 4.2c.3 2.3-2.4 3.2-3.8 1.5L15.6 15H8.4l-2.1 2.2c-1.4 1.7-4.1.8-3.8-1.5l.6-4.2c.5-3 1.9-5 4.9-5Z'/><path d='M8.5 9v3.4M6.8 10.7h3.4'/><path d='M15 12h.01M17 9.8h.01' stroke-width='2.4'/>"},
        {"wifi", "<path d='M2.8 9.2a13.4 13.4 0 0 1 18.4 0M5.9 12.7a8.8 8.8 0 0 1 12.2 0M9 16.1a4.3 4.3 0 0 1 6 0'/><path d='M12 19.4h.01' stroke-width='2.6'/>"},
        {"cabo", "<rect x='8.5' y='3.5' width='7' height='5' rx='1'/><rect x='3' y='15.5' width='7' height='5' rx='1'/><rect x='14' y='15.5' width='7' height='5' rx='1'/><path d='M12 8.5V12M6.5 15.5V12h11v3.5'/>"},
        {"semrede", "<path d='M5.9 12.7a8.8 8.8 0 0 1 4-2.3M2.8 9.2A13.4 13.4 0 0 1 7 6.5M12 5.6c3.4 0 6.7 1.200 9.200 3.6M15.300 11.100c1 .4 2 .9 2.800 1.600M4 4l16 16'/><path d='M12 19.400h.01' stroke-width='2.6'/>"},
        {"bluetooth", "<path d='m7 7.500 10 9L12 21V3l5 4.500-10 9'/>"},
        {"disco", "<path d='M5.800 5h12.400l2.800 8v4.500a1.500 1.500 0 0 1-1.500 1.500h-15A1.500 1.500 0 0 1 3 17.500V13Z'/><path d='M3 13h18M16.500 16h.01M13.500 16h.01' />"},
        {"mais", "<path d='M12 4.500v15M4.500 12h15'/>"},
        {"jogar", "<path d='M7.500 4.800v14.400L19 12Z' fill='COR'/>"},
        {"info", "<circle cx='12' cy='12' r='8.500'/><path d='M12 11v5'/><path d='M12 8h.01' stroke-width='2.400'/>"},
        {"busca", "<circle cx='10.800' cy='10.800' r='6.300'/><path d='m15.500 15.500 5 5'/>"},
        {"pasta", "<path d='M3 7a2 2 0 0 1 2-2h4l2.200 2.500H19a2 2 0 0 1 2 2V17a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2Z'/>"},
        {"arquivo", "<path d='M6 3.500h7.500L18.500 8.500v12H6Z'/><path d='M13.500 3.500v5h5'/>"},
        {"imagem", "<rect x='3.500' y='4.500' width='17' height='15' rx='2'/><circle cx='8.800' cy='9.500' r='1.600'/><path d='m4 17 5-4.500 3.500 3 3-2.500 5 4.500'/>"},
        {"estrela", "<path d='m12 3.500 2.600 5.400 5.900.8-4.300 4.100 1 5.900L12 16.900l-5.200 2.800 1-5.900-4.300-4.100 5.900-.8Z'/>"},
        {"estrelacheia", "<path d='m12 3.500 2.600 5.400 5.900.8-4.300 4.100 1 5.900L12 16.900l-5.200 2.800 1-5.900-4.300-4.100 5.900-.8Z' fill='COR'/>"},
        {"globo", "<circle cx='12' cy='12' r='8.700'/><path d='M3.300 12h17.400M12 3.300c5 5 5 12.400 0 17.400M12 3.300c-5 5-5 12.400 0 17.400'/>"},
        {"usb", "<rect x='7' y='9' width='10' height='12' rx='2'/><path d='M9 9V3.500h6V9M11 6h.01M13 6h.01'/>"},
        {"chip", "<rect x='6' y='6' width='12' height='12' rx='1.800'/><rect x='9.500' y='9.500' width='5' height='5' rx='.8'/><path d='M9 6V3M12 6V3M15 6V3M9 21v-3M12 21v-3M15 21v-3M6 9H3M6 12H3M6 15H3M21 9h-3M21 12h-3M21 15h-3'/>"},
        {"foguete", "<path d='M12 3c3.500 2.500 4.500 6 4 10.500H8C7.500 9 8.500 5.500 12 3Z'/><circle cx='12' cy='9' r='1.500'/><path d='M8 10.500 5 14v3.500l3.500-2M16 10.500l3 3.500v3.500l-3.500-2M10.500 17v3M13.500 17v3'/>"},
        {"camadas", "<path d='m12 3.500 9 4.800-9 4.800-9-4.800Z'/><path d='m3.500 12.200 8.500 4.500 8.500-4.500M3.500 16l8.500 4.500L20.500 16'/>"},
        {"ferramenta", "<path d='M14.500 6.500a4.300 4.300 0 0 1 5.300-2.800l-2.600 2.800.6 2 2 .5 2.600-2.400a4.300 4.300 0 0 1-5.700 5.500L8.200 20.500a2.200 2.200 0 0 1-3.200-3.100l8.600-8.300a4.300 4.300 0 0 1 .9-2.600Z' transform='translate(-1 0)'/>"},
        {"janela", "<rect x='3' y='4.500' width='18' height='15' rx='2.200'/><path d='M3 9h18'/><path d='M6 6.800h.01M8.500 6.800h.01' stroke-width='2'/>"},
        {"lixeira", "<path d='M4.500 7h15M9.500 7V4.500h5V7M6.500 7l.8 13h9.400l.8-13M10.200 11v5M13.800 11v5'/>"},
        {"editar", "<path d='M4.500 19.500 5.500 15 16 4.500l3.500 3.500L9 18.500ZM13.500 7l3.500 3.500'/>"},
        {"sair", "<path d='M12 3.500V12M7 6.200a8 8 0 1 0 10 0'/>"},
        {"apagar", "<path d='M8.500 5.500H20v13H8.500L3 12ZM11.500 9.500l5 5M16.500 9.500l-5 5'/>"},
        {"maiuscula", "<path d='M12 4 4.500 12H9v7h6v-7h4.500Z'/>"},
        {"certo", "<path d='m5 12.500 4.500 4.500L19 7.500'/>"},
        {"alerta", "<path d='M12 4 21 19.500H3Z'/><path d='M12 10v4.500'/><path d='M12 17h.01' stroke-width='2.200'/>"},
        {"baixar", "<path d='M12 4v11M7 10.500l5 5 5-5M4.500 19.500h15'/>"},
        {"relogio", "<circle cx='12' cy='12' r='8.500'/><path d='M12 7v5.300l3.500 2'/>"},
        {"script", "<path d='M6 3.500h7.500L18.500 8.500v12H6Z'/><path d='m9 11.500 2 2-2 2M13 15.500h2.500'/>"},
        {"girando", "<path d='M12 3a9 9 0 1 1-8.500 6' stroke-width='2.400'/>"},
        // Marca do CronOS: um mostrador aberto em "C" com o ponteiro virando um "play".
        {"menos", "<path d='M4.5 12h15'/>"},
        {"esquerda", "<path d='m14.5 5.5-6.500 6.500 6.500 6.500'/>"},
        {"direita", "<path d='m9.500 5.500 6.500 6.500-6.500 6.500'/>"},
        {"som", "<path d='M4 9.500v5h3.500L12 18.500v-13L7.500 9.500Z'/><path d='M15.500 9a4.200 4.200 0 0 1 0 6M18 6.500a7.800 7.800 0 0 1 0 11'/>"},
        {"mudo", "<path d='M4 9.500v5h3.500L12 18.500v-13L7.500 9.500Z'/><path d='m16 9.500 5 5m0-5-5 5'/>"},
        {"tela", "<rect x='3' y='4.500' width='18' height='12' rx='1.800'/><path d='M8.500 20h7M12 16.500V20'/>"},
        {"lua", "<path d='M19.500 14.200A8 8 0 0 1 9.800 4.500a8 8 0 1 0 9.700 9.700Z'/>"},
        {"velocimetro", "<path d='M5.600 18.400a9 9 0 1 1 12.800 0'/><path d='m12 13 4-4.500'/><circle cx='12' cy='13' r='1.300' fill='COR'/>"},
        {"marca", "<path d='M18.700 6.100A9 9 0 1 0 18.700 17.900' stroke-width='2.700'/><path d='M10 8.200v7.600l6.300-3.800Z' fill='COR' stroke-width='1.200'/><path d='M20.900 12h.01' stroke-width='2.900'/>"},
    };
    return m;
}

bool ProvedorGlifos::tem(const QString &n) { return mapa().contains(n); }

QImage ProvedorGlifos::requestImage(const QString &id, QSize *tamanho, const QSize &pedido)
{
    const QString nome = id.section('/', 0, 0);
    const QByteArray cor = "#" + id.section('/', 1, 1).left(6).toLatin1();
    const QSize t = pedido.width() > 0 && pedido.height() > 0 ? pedido : QSize(48, 48);
    QImage img(t, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QByteArray corpo = mapa().value(nome, mapa().value("arquivo"));
    corpo.replace("COR", cor);
    // Logos das lojas: arquivos prontos, preenchidos com a cor pedida (ver dados/marcas).
    if (nome.startsWith("marca-")) {
        QFile f(":/marcas/" + nome.mid(6) + ".svg");
        if (f.open(QIODevice::ReadOnly)) {
            QSvgRenderer m(f.readAll().replace("<svg ", "<svg fill='" + cor + "' "));
            QPainter p(&img);
            m.render(&p);
            if (tamanho) *tamanho = t;
            return img;
        }
    }
    QSvgRenderer r("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + cor
                   + "' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>" + corpo + "</svg>");
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    r.render(&p);
    if (tamanho) *tamanho = t;
    return img;
}

QPixmap ProvedorIcones::requestPixmap(const QString &id, QSize *tamanho, const QSize &pedido)
{
    const QSize t = pedido.isValid() && !pedido.isEmpty() ? pedido : QSize(128, 128);
    // Alguns programas (AppImage instalado, por exemplo) apontam para um arquivo, não para o tema.
    const QString nome = QString::fromUtf8(QByteArray::fromPercentEncoding(id.toUtf8()));
    QPixmap p = (nome.startsWith('/') ? QIcon(nome) : QIcon::fromTheme(nome)).pixmap(t);
    if (tamanho) *tamanho = p.size();
    return p;
}
