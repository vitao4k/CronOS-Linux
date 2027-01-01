#pragma once
#include <QObject>
#include <QVariantMap>

// Clock e tensão da CPU da BC-250. Quem mexe na placa é o dados/cpu/cpu.py, pelo serviço de ajustes;
// aqui só se lê o que está salvo e o que está valendo.
class Processador : public QObject {
    Q_OBJECT
    // Ajuste aplicado ao ligar o PC: { mhz, mv (estimada), graus }, ou {} = padrão de fábrica.
    // Vale também para o que foi feito no Control Center ou no bc250-apply: o arquivo é o mesmo.
    Q_PROPERTY(QVariantMap ajuste READ ajuste NOTIFY mudou)
    Q_PROPERTY(QString aviso READ aviso NOTIFY mudou)
    Q_PROPERTY(QVariantList divergencias READ divergencias NOTIFY mudou)   // salvo x valendo: [{ chave, salvo, real, motivo }]
public:
    static constexpr int FABRICA = 3500, MHZ_MAX = 4200, MV_MIN = 950, MV_MAX = 1300, GRAUS_MIN = 70, GRAUS_MAX = 90;

    Processador(const QString &pasta, const QString &raiz = {}, QObject *pai = nullptr);
    QVariantMap ajuste() const { return m_ajuste; }
    QString aviso() const { return m_aviso; }
    QVariantList divergencias() const { return m_divergencias; }
    void definirSalvo(const QVariantMap &m) { m_salvo = m; }     // o que o serviço guardou: { mhz, mv (limite), graus }

    Q_INVOKABLE void atualizar();
    Q_INVOKABLE void limparAviso();
    static int estimarTensao(int mhz, int escala);
    static QVariantMap lerAjuste(const QString &conf);
    // O que o diário do último teste conta: { inicio, travou, mhz, mv, passou, passouMv }
    static QVariantMap lerDiario(const QString &texto, const QString &bootAtual);

signals:
    void mudou();

private:
    QString diario() const;
    static QString quando(const QString &arquivo);
    bool falhou(const QString &servico) const;
    QString m_pasta, m_raiz, m_aviso;
    QVariantMap m_ajuste, m_salvo;
    QVariantList m_divergencias;
    int m_valendo = 0;
};
