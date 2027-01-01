#pragma once
#include <QImage>
#include <QString>

// Fundos dos temas de época. Tudo é desenhado aqui: nenhuma imagem de console é usada.
//   base: a parte parada, do tamanho da tela
//   peca: o que se move por cima (anel, faixa, bloco, fita), com fundo transparente
class Fundos {
public:
    static bool tem(const QString &tema);
    static QImage base(const QString &tema, const QSize &t);
    static QImage peca(const QString &nome, const QSize &t);
};
