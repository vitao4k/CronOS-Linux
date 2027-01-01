#include "efeitos.h"
#include <QCoreApplication>
#include <QFile>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWindow>
#include <algorithm>
#define SDL_MAIN_HANDLED
#include <SDL.h>

Efeitos::Efeitos(QObject *pai) : QObject(pai)
{
    m_sons[Mover] = lerWav(":/sons/mover.wav");
    m_sons[Selecionar] = lerWav(":/sons/selecionar.wav");
    // Sem uso por um tempo, libera o dispositivo: o som do sistema pode descansar.
    m_ocioso.setSingleShot(true);
    m_ocioso.setInterval(20000);
    connect(&m_ocioso, &QTimer::timeout, this, &Efeitos::fechar);
}

Efeitos::~Efeitos() { fechar(); }

std::vector<qint16> Efeitos::lerWav(const QString &arquivo)
{
    QFile f(arquivo);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray d = f.readAll();
    SDL_AudioSpec s;
    Uint8 *dados = nullptr;
    Uint32 n = 0;
    if (!SDL_LoadWAV_RW(SDL_RWFromConstMem(d.constData(), int(d.size())), 1, &s, &dados, &n)) return {};
    std::vector<qint16> r;
    if (s.format == AUDIO_S16LSB && s.channels == 2 && s.freq == 48000) {
        const auto *p = reinterpret_cast<const qint16 *>(dados);
        r.assign(p, p + n / 2);
    }
    SDL_FreeWAV(dados);
    return r;
}

bool Efeitos::abrir()
{
    if (m_dispositivo) return true;
    if (m_falhou.isValid() && m_falhou.elapsed() < 10000) return false;   // sem saída de som: não insiste a cada tecla
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_APP_NAME, NOME_SISTEMA);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { m_falhou.start(); return false; }
    SDL_AudioSpec quero{}, veio{};
    quero.freq = 48000;
    quero.format = AUDIO_S16SYS;
    quero.channels = 2;
    quero.samples = 512;    // ~11 ms de atraso
    quero.callback = &Efeitos::retorno;
    quero.userdata = this;
    m_dispositivo = SDL_OpenAudioDevice(nullptr, 0, &quero, &veio, 0);
    if (!m_dispositivo) { SDL_QuitSubSystem(SDL_INIT_AUDIO); m_falhou.start(); return false; }
    m_falhou.invalidate();
    SDL_PauseAudioDevice(m_dispositivo, 0);
    return true;
}

void Efeitos::fechar()
{
    if (!m_dispositivo) return;
    SDL_CloseAudioDevice(m_dispositivo);   // espera o retorno terminar
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    m_dispositivo = 0;
    m_vozes.clear();
}

void Efeitos::misturar(qint16 *saida, size_t n, std::vector<Voz> &vozes, const std::vector<qint16> *sons, int volume)
{
    std::fill_n(saida, n, qint16(0));
    // O ouvido percebe volume em escala curva: 50% na tela soa como metade.
    const int ganho = volume * volume * 256 / 10000;
    for (Voz &v : vozes) {
        const std::vector<qint16> &s = sons[v.som];
        const size_t k = std::min(n, s.size() - std::min(v.onde, s.size()));
        for (size_t i = 0; i < k; ++i) saida[i] = qint16(std::clamp(int(saida[i]) + s[v.onde + i] * ganho / 256, -32768, 32767));
        v.onde += k;
    }
    std::erase_if(vozes, [&](const Voz &v) { return v.onde >= sons[v.som].size(); });
}

void Efeitos::retorno(void *p, unsigned char *saida, int bytes)
{
    auto *e = static_cast<Efeitos *>(p);
    misturar(reinterpret_cast<qint16 *>(saida), size_t(bytes) / 2, e->m_vozes, e->m_sons, e->m_volume);
}

void Efeitos::definir(bool ligado, int volume)
{
    m_ligado = ligado && volume > 0;
    m_volume = std::clamp(volume, 0, 100);
    if (!m_ligado) fechar();
}

void Efeitos::definirTema(const QString &tema)
{
    if (tema == m_tema) return;
    m_tema = tema;
    const char *nomes[]{"mover", "selecionar"};
    for (int i = 0; i < 2; ++i) {
        std::vector<qint16> s = tema.isEmpty() ? std::vector<qint16>() : lerWav(QString(":/sons/%1-%2.wav").arg(tema, nomes[i]));
        if (s.empty()) s = lerWav(QString(":/sons/%1.wav").arg(nomes[i]));
        if (m_dispositivo) SDL_LockAudioDevice(m_dispositivo);
        std::erase_if(m_vozes, [i](const Voz &v) { return v.som == i; });
        m_sons[i].swap(s);
        if (m_dispositivo) SDL_UnlockAudioDevice(m_dispositivo);
    }
}

void Efeitos::definirJogo(bool aberto)
{
    m_jogo = aberto;
    if (aberto) QTimer::singleShot(1200, this, [this] { if (m_jogo) fechar(); });   // deixa o som de "jogar" acabar
}

void Efeitos::tocar(int som)
{
    if (!m_ligado || m_jogo || m_silencio || som < 0 || som > 1 || m_sons[som].empty()) return;
    if (som == Mover) {   // direcional segurado: não vira metralhadora
        if (m_ultimoMover.isValid() && m_ultimoMover.elapsed() < 55) return;
        m_ultimoMover.start();
    }
    ++m_contagem[som];
    if (!abrir()) return;
    SDL_LockAudioDevice(m_dispositivo);
    // O mesmo som recomeça em vez de empilhar.
    std::erase_if(m_vozes, [som](const Voz &v) { return v.som == som; });
    m_vozes.push_back({som, 0});
    SDL_UnlockAudioDevice(m_dispositivo);
    m_ocioso.start();
}

void Efeitos::focou()
{
    if (m_ultimaTecla.isValid() && m_ultimaTecla.elapsed() < 180) { m_ultimaTecla.invalidate(); tocar(Mover); }
    else if (m_ultimoClique.isValid() && m_ultimoClique.elapsed() < 180) { m_ultimoClique.invalidate(); tocar(Selecionar); }
}

bool Efeitos::eventFilter(QObject *o, QEvent *e)
{
    // A mesma tecla passa pela janela e depois por cada item: conta só na janela.
    if ((e->type() == QEvent::KeyPress || e->type() == QEvent::MouseButtonPress) && o->isWindowType() && !m_silencio) {
        if (e->type() == QEvent::MouseButtonPress) { if (static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) m_ultimoClique.start(); }
        else {
            const auto *t = static_cast<QKeyEvent *>(e);
            switch (t->key()) {
            case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Select: case Qt::Key_Space:
                m_ultimaTecla.invalidate();
                if (!t->isAutoRepeat()) tocar(Selecionar);
                break;
            case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_PageUp: case Qt::Key_PageDown:
            case Qt::Key_Tab: case Qt::Key_Escape: case Qt::Key_Back: case Qt::Key_Backspace: case Qt::Key_F10: case Qt::Key_F2: case Qt::Key_F3:
                m_ultimaTecla.start();
                break;
            default: break;
            }
        }
    }
    return QObject::eventFilter(o, e);
}
