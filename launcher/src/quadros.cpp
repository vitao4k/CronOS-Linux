#include "quadros.h"
#include <cerrno>
#include <cstring>
#include <sys/ipc.h>
#include <sys/msg.h>

int Quadros::padrao() { return int(::ftok("mangoapp", 65)); }   // a mesma conta que o Gamescope faz

Quadros::Quadros(int chave, QObject *pai) : QObject(pai), m_chave(chave)
{
    // A fila guarda pouco mais de meio segundo a 120 quadros por segundo, e o que não cabe se perde.
    m_relogio.setInterval(100);
    connect(&m_relogio, &QTimer::timeout, this, [this] {
        esvaziar(true);
        if (m_passou.elapsed() < 1000) return;
        const int f = conta(m_tempos, m_passou.restart());
        m_tempos.clear();
        if (f != m_fps) { m_fps = f; emit mudou(); }
    });
}

void Quadros::medir(bool sim)
{
    if (sim == medindo()) return;
    if (sim) {
        m_fila = ::msgget(m_chave, 0);
        esvaziar(false);          // o que sobrou de quando ninguém lia
        m_tempos.clear();
        m_passou.start();
        m_relogio.start();
    } else {
        m_relogio.stop();
    }
    m_fps = -1;
    emit mudou();
}

void Quadros::esvaziar(bool guardar)
{
    if (m_fila < 0 && (m_fila = ::msgget(m_chave, 0)) < 0) return;
    struct { long tipo; char dados[1024]; } m;
    for (int i = 0; i < 4000; ++i) {
        const ssize_t n = ::msgrcv(m_fila, &m, sizeof m.dados, 1, IPC_NOWAIT | MSG_NOERROR);
        if (n < 0) { if (errno != ENOMSG && errno != EINTR) m_fila = -1; return; }
        if (!guardar) continue;
        if (const quint64 t = tempoDoQuadro(QByteArray::fromRawData(m.dados, n))) m_tempos << t;
    }
}

quint64 Quadros::tempoDoQuadro(const QByteArray &m)
{
    // versão (4), processo (4), tempo do quadro do jogo (8), ... O Gamescope só acrescenta campos no fim.
    quint32 versao = 0;
    quint64 t = 0;
    if (m.size() < 16) return 0;
    std::memcpy(&versao, m.constData(), 4);
    std::memcpy(&t, m.constData() + 8, 8);
    return versao == 1 && t != ~0ull ? t : 0;     // ~0: mensagem sobre o monitor, não sobre o jogo
}

int Quadros::conta(const QList<quint64> &tempos, qint64 ms)
{
    if (tempos.isEmpty()) return ms > 0 ? 0 : -1;
    double soma = 0;
    int n = 0;
    for (const quint64 t : tempos) if (t < 5000000000ull) { soma += double(t); ++n; }   // uma pausa longa não é um quadro
    // Menos de meio segundo de quadros em um segundo inteiro: o jogo parou no meio. Aí vale o relógio.
    if (soma < double(ms) * 5e5) return ms > 0 ? qRound(n * 1000.0 / double(ms)) : -1;
    return qRound(n * 1e9 / soma);
}
