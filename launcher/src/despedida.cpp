#include "despedida.h"
#include "executor.h"
#include "steam.h"
#include <QDateTime>
#include <QFileInfo>
#include <utility>

Despedida::Despedida(Steam *steam, Executor *executor, QObject *pai) : QObject(pai), m_steam(steam), m_executor(executor)
{
    connect(&m_relogio, &QTimer::timeout, this, &Despedida::passo);
}

bool Despedida::jogoDela() const { return m_executor->ativo() && m_executor->atual()["origem"] == "steam"; }

void Despedida::esperar(Motivo m, int segundos)
{
    m_motivo = m;
    m_minimo = segundos;
    m_desde.start();
    m_total.start();
    m_semAvancar.start();
    m_visto = m_steam->baixando();
    m_conferindo = false;
    m_relogio.start(5000);
    emit mudou();
}

void Despedida::cancelar()
{
    m_relogio.stop();
    if (m_motivo == Nenhum) return;
    m_motivo = Nenhum;
    emit mudou();
}

QString Despedida::largar(bool instalando)
{
    m_steam->verificarAberta();
    m_steam->atualizar();
    if (jogoDela()) { esperar(Janela, m_tDepois); return "jogo"; }
    if (m_steam->baixandoAgora()) { esperar(Janela, m_tDepois); return "baixando"; }
    if (instalando) { esperar(Janela, m_tInstalacao); m_conferindo = true; m_relogio.start(700); return "fechando"; }
    cancelar();
    m_executor->fecharSteam();
    return "fechou";
}

void Despedida::depoisDoJogo() { esperar(Jogo, m_tJogo); }

void Despedida::passo()
{
    if (m_motivo == Nenhum) return;
    m_steam->verificarAberta();
    if (!m_steam->aberta()) { cancelar(); return; }
    m_steam->atualizar();
    if (m_motivo == Jogo) {
        // Outro jogo, um download, a janela da Steam em uso ou muita demora: deixa aberta.
        if (m_executor->ativo() || !m_executor->steamNossa() || m_steam->baixandoAgora() || m_total.elapsed() > 300000) { cancelar(); return; }
    } else {
        if (jogoDela()) { m_minimo = std::max(m_minimo, m_tJogo); m_desde.start(); m_semAvancar.start(); return; }
        if (m_steam->baixandoAgora()) {
            if (std::exchange(m_conferindo, false)) { m_relogio.start(5000); emit ficouBaixando(); }
            if (m_visto != m_steam->baixando()) { m_visto = m_steam->baixando(); m_semAvancar.start(); }
            // Parou de avançar (sem internet, disco cheio): não insiste, a pessoa resolve na Steam.
            if (m_semAvancar.elapsed() > m_tTravado * 1000) { cancelar(); return; }
            m_minimo = m_tDepois;
            m_desde.start();
            return;
        }
    }
    if (m_desde.elapsed() < m_minimo * 1000) return;
    // Os saves sobem depois que o jogo fecha: espera o registro da nuvem ficar quieto.
    const QFileInfo nuvem(m_steam->raiz() + "/logs/cloud_log.txt");
    if (nuvem.exists() && nuvem.lastModified().secsTo(QDateTime::currentDateTime()) < 10) return;
    cancelar();
    m_executor->fecharSteam();
}
