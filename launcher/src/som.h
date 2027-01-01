#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <functional>

// Volume e saída de som, pelo pactl (PipeWire e PulseAudio).
class Som : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool disponivel READ disponivel NOTIFY mudou)
    Q_PROPERTY(int volume READ volume NOTIFY mudou)          // 0 a 100
    Q_PROPERTY(bool mudo READ mudo NOTIFY mudou)
    Q_PROPERTY(QString saida READ saida NOTIFY mudou)
    Q_PROPERTY(QVariantList saidas READ saidas NOTIFY mudou) // [{ id, nome }]
public:
    explicit Som(QObject *pai = nullptr) : QObject(pai) {}
    bool disponivel() const { return m_disponivel; }
    int volume() const { return m_volume; }
    bool mudo() const { return m_mudo; }
    QString saida() const { return m_saida; }
    QVariantList saidas() const { return m_saidas; }

    Q_INVOKABLE void atualizar();
    Q_INVOKABLE void definirVolume(int v);
    Q_INVOKABLE void alternarMudo();
    Q_INVOKABLE void definirSaida(const QString &id);
    bool ler(const QByteArray &json, const QByteArray &padrao);

signals:
    void mudou();

private:
    void rodar(const QStringList &args, std::function<void(int, const QByteArray &)> pronto = {});
    bool m_disponivel = false, m_mudo = false;
    int m_volume = 0;
    QString m_saida;
    QVariantList m_saidas;
};
