#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// O que a proteção de temperatura (dados/servico/temperatura.py) está dizendo agora. Quem mede e decide é ela: aqui só se mostra.
class Temperatura : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString fase READ fase NOTIFY mudou)          // "" (desligada) | normal | alerta | desligando
    Q_PROPERTY(int graus READ graus NOTIFY mudou)
    Q_PROPERTY(QString quem READ quem NOTIFY mudou)          // CPU | GPU
    Q_PROPERTY(int faltam READ faltam NOTIFY mudou)          // segundos até desligar
    Q_PROPERTY(bool reduzido READ reduzido NOTIFY mudou)     // o clock está mais baixo por causa do calor
    Q_PROPERTY(bool ligada READ ligada NOTIFY mudou)
    Q_PROPERTY(int limite READ limite NOTIFY mudou)
public:
    Temperatura(const QString &estado, const QString &raiz = {}, QObject *pai = nullptr);
    QString fase() const { return m_e["fase"].toString(); }
    int graus() const { return m_e["graus"].toInt(); }
    QString quem() const { return m_e["quem"].toString(); }
    int faltam() const { return m_e["faltam"].toInt(); }
    bool reduzido() const { return m_e["reduzido"].toBool(); }
    bool ligada() const { return m_ligada; }
    int limite() const { return m_limite; }
    Q_INVOKABLE void atualizar();
    // Uma vez só: o texto, se o PC desligou por calor da última vez.
    Q_INVOKABLE QString desligou() const;
signals:
    void mudou();
private:
    void ler();
    QString m_marca, m_raiz;
    QVariantMap m_e;
    bool m_ligada = false;
    int m_limite = 85;
    QFileSystemWatcher m_vigia;
    QTimer m_logo;
};
