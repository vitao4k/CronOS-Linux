#pragma once
#include <QByteArray>
#include <QString>

// Arquivos com códigos de acesso: pasta 700, arquivos 600. Só o próprio usuário lê.
namespace Segredos {
bool criarPasta(const QString &pasta);
bool gravar(const QString &arquivo, const QByteArray &dados);
QByteArray ler(const QString &arquivo);
void apagar(const QString &arquivo);     // sobrescreve antes de remover
void proteger(const QString &pasta);     // corrige as permissões de tudo que há dentro
QString ocultar(QString texto);          // troca tokens por "***" antes de ir para um registro
}
