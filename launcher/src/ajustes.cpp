#include "ajustes.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

Ajustes::Ajustes(const QString &pasta, QObject *pai) : QObject(pai), m_arquivo(pasta + "/ajustes.json")
{
    QDir().mkpath(pasta);
    QFile f(m_arquivo);
    if (f.open(QIODevice::ReadOnly)) m_dados = QJsonDocument::fromJson(f.readAll()).object();
}

QVariant Ajustes::valor(const QString &chave, const QVariant &padrao) const
{
    return m_dados.contains(chave) ? m_dados[chave].toVariant() : padrao;
}

void Ajustes::definir(const QString &chave, const QVariant &valor)
{
    const QJsonValue v = QJsonValue::fromVariant(valor);
    if (m_dados.contains(chave) && m_dados[chave] == v) return;
    m_dados[chave] = v;
    QSaveFile f(m_arquivo);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(m_dados).toJson()); f.commit(); }
    ++m_revisao;
    emit trocou(chave);
    emit mudou();
}
