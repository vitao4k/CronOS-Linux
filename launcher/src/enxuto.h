#pragma once
#include <QList>
#include <QObject>
#include <QPair>
#include <QTimer>
#include <QVariantMap>

// Com um jogo na tela, o launcher passa para a memória compactada (zRAM). O que ele continua usando, que é a leitura do
// controle e o medidor de desempenho, volta sozinho na hora e fica. Só com zRAM: da swap em disco, a volta engasgaria.
class Enxuto : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap medida READ medida NOTIFY mudou)    // { antes, agora, guardado }: bytes; {} = ainda não houve
    Q_PROPERTY(bool pode READ pode CONSTANT)
public:
    explicit Enxuto(const QString &raiz = {}, QObject *pai = nullptr);
    ~Enxuto() override;
    QVariantMap medida() const { return m_medida; }
    bool pode() const;                       // há zRAM ligada, com folga
    Q_INVOKABLE void situacao(bool jogoNaTela, bool ligado);
    void definirEspera(int ms) { m_espera = ms; }
    // Pedaços da memória do próprio programa que podem ir: só os dele e que não sejam de um aparelho (placa de vídeo).
    static QList<QPair<quintptr, quintptr>> pedacos(const QByteArray &maps);
    // O AppImage do launcher fica aberto em /tmp, que também é memória: estes são os pedaços dele em uso, e os arquivos.
    static QList<QPair<quintptr, quintptr>> pedacosDe(const QByteArray &maps, const QByteArray &pasta);
    static qint64 guardarArquivos(const QString &pasta);     // bytes que foram para a swap, ou iriam
    static bool naMemoria(const QString &pasta);              // a pasta é um tmpfs
    // Um launcher derrubado (uma troca de modo, uma falha) deixa o AppImage dele aberto em /tmp: 140 MB de memória cada um.
    static QStringList sobras(const QString &tmp, const QString &proc, int minutos = 10);
    static void limparSobras();
    static QPair<qint64, qint64> uso(const QByteArray &status);     // na memória (sem os arquivos), na swap

signals:
    void mudou();

private:
    void guardar();
    QString m_raiz;
    QVariantMap m_medida;
    QTimer m_relogio;
    bool m_trabalhando = false, m_quer = false;
    int m_vezes = 0, m_espera = 6000;
};
