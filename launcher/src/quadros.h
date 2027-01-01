#pragma once
#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>

// Quadros por segundo do jogo que está na tela. Quem conta é o Gamescope: a cada quadro do jogo ele manda uma mensagem
// para uma fila do sistema, feita para programas de medição. Não mexe no jogo, e vale também para os da Steam.
class Quadros : public QObject {
    Q_OBJECT
    Q_PROPERTY(int fps READ fps NOTIFY mudou)          // -1 = ainda sem medida
    Q_PROPERTY(bool disponivel READ disponivel CONSTANT)     // só no modo de jogo
    Q_PROPERTY(bool medindo READ medindo WRITE medir NOTIFY mudou)
public:
    explicit Quadros(int chave = padrao(), QObject *pai = nullptr);
    static int padrao();
    int fps() const { return m_fps; }
    bool disponivel() const { return m_disponivel; }
    void definirDisponivel(bool d) { m_disponivel = d; }
    bool medindo() const { return m_relogio.isActive(); }
    void medir(bool sim);
    // Uma mensagem, sem o número do tipo. Devolve quantos nanossegundos o quadro do jogo levou, ou 0.
    static quint64 tempoDoQuadro(const QByteArray &m);
    static int conta(const QList<quint64> &tempos, qint64 msDesdeAntes);

signals:
    void mudou();

private:
    void esvaziar(bool guardar);
    int m_chave, m_fila = -1, m_fps = -1;
    bool m_disponivel = false;
    QTimer m_relogio;
    QElapsedTimer m_passou;
    QList<quint64> m_tempos;
};
