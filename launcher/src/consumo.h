#pragma once
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// Quais programas estão usando o processador agora. Só mede enquanto a tela está aberta.
class Consumo : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList lista READ lista NOTIFY mudou)     // [{ nome, uso (% do processador inteiro), steam }]
    Q_PROPERTY(bool shaders READ shaders NOTIFY mudou)         // a Steam está preparando shaders
    Q_PROPERTY(bool observando READ observando WRITE observar NOTIFY observandoMudou)
public:
    explicit Consumo(const QString &proc = "/proc", QObject *pai = nullptr);
    QVariantList lista() const { return m_lista; }
    bool shaders() const { return m_shaders; }
    bool observando() const { return m_relogio.isActive(); }
    void observar(bool sim);
    void medir();
    // Junta os processos de um mesmo programa em um nome só.
    static QString programa(const QString &processo);

signals:
    void mudou();
    void observandoMudou();

private:
    QString m_proc;
    QTimer m_relogio;
    QHash<qint64, qint64> m_antes;    // processo -> tempo usado
    qint64 m_total = 0;
    QVariantList m_lista;
    bool m_shaders = false;
};
