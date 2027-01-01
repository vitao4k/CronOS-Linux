#pragma once
#include <QByteArray>
#include <QVariantMap>

// Leitor do formato de texto da Valve (.vdf e .acf).
// As chaves viram minúsculas: a Steam escreve "Apps" ou "apps" conforme a versão.
namespace Vdf {
QVariantMap analisar(const QByteArray &texto);
QVariantMap ler(const QString &arquivo);
// Troca um valor, ou o acrescenta, sem mexer em mais nada do texto. caminho: blocos e, no fim, a chave. Blocos que faltam são criados.
// Devolve vazio se o arquivo não tiver o formato esperado; o resultado é conferido antes.
QByteArray definir(const QByteArray &texto, const QStringList &caminho, const QString &valor);
}
