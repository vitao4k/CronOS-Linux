#pragma once
#include <QJsonObject>
#include <QObject>
#include <QVariant>

// Preferências do usuário, em um arquivo só. A interface lê por nome e é avisada quando algo muda.
class Ajustes : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
public:
    explicit Ajustes(const QString &pasta, QObject *pai = nullptr);
    int revisao() const { return m_revisao; }
    Q_INVOKABLE QVariant valor(const QString &chave, const QVariant &padrao = {}) const;
    Q_INVOKABLE void definir(const QString &chave, const QVariant &valor);

signals:
    void mudou();
    void trocou(const QString &chave);

private:
    QString m_arquivo;
    QJsonObject m_dados;
    int m_revisao = 0;
};
