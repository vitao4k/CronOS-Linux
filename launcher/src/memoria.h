#pragma once
#include <QObject>
#include <QVariantList>

// Memória swap: o que o sistema tem e o que o launcher configurou. Quem muda é o dados/swap/swap.sh, pelo serviço de ajustes.
class Memoria : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList swaps READ swaps NOTIFY mudou)      // [{ tipo: zram|arquivo|particao, nome, total, usado, nosso }]
    Q_PROPERTY(int arquivoGb READ arquivoGb NOTIFY mudou)       // arquivo criado pelo launcher; 0 = nenhum
    Q_PROPERTY(int zram READ zram NOTIFY mudou)                 // % da RAM; 0 = desligada
    Q_PROPERTY(QString compressao READ compressao NOTIFY mudou)       // lz4, zstd... em uso; "" = memória compactada desligada
    Q_PROPERTY(QStringList compressoes READ compressoes NOTIFY mudou) // entre as que o launcher oferece, as que este kernel tem
    Q_PROPERTY(bool temGerador READ temGerador NOTIFY mudou)    // dá para configurar a zram
    Q_PROPERTY(int uso READ uso NOTIFY mudou)                   // vm.swappiness
    Q_PROPERTY(bool zswap READ zswap NOTIFY mudou)              // outra compactação, do kernel, à frente da swap em disco
    Q_PROPERTY(QVariantList divergencias READ divergencias NOTIFY mudou)   // salvo por nós, mas não é o que vale: [{ chave, salvo, real, motivo }]
    Q_PROPERTY(double ram READ ram NOTIFY mudou)
public:
    explicit Memoria(const QString &raiz = {}, QObject *pai = nullptr);
    QVariantList swaps() const { return m_swaps; }
    int arquivoGb() const { return m_arquivo; }
    int zram() const { return m_zram; }
    QString compressao() const { return m_compressao; }
    QStringList compressoes() const { return m_compressoes; }
    bool zswap() const { return m_zswap; }
    QVariantList divergencias() const { return m_divergencias; }
    bool temGerador() const { return m_gerador; }
    int uso() const { return m_uso; }
    double ram() const { return m_ram; }
    Q_INVOKABLE void atualizar();

signals:
    void mudou();

private:
    QString m_raiz;
    QVariantList m_swaps, m_divergencias;
    int m_arquivo = 0, m_zram = 0, m_uso = 60;
    QString m_compressao;
    QStringList m_compressoes;
    double m_ram = 0;
    bool m_gerador = false, m_zswap = false;
    void conferir();
};
