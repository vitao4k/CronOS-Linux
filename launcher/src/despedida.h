#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

class Executor;
class Steam;

// Fecha a Steam na hora certa: nunca no meio de um jogo, de um download ou do envio dos saves.
class Despedida : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool esperando READ esperando NOTIFY mudou)
public:
    Despedida(Steam *steam, Executor *executor, QObject *pai = nullptr);
    bool esperando() const { return m_motivo != Nenhum; }

    // A pessoa fechou a janela da Steam (B ou Esc). instalando: a janela era a de instalar um jogo. Se ela confirmou, o
    // download aparece nos arquivos em instantes; se só voltou, a Steam fecha. Devolve: fechou | baixando | fechando | jogo.
    Q_INVOKABLE QString largar(bool instalando);
    Q_INVOKABLE void cancelar();     // a Steam está em uso de novo
    void depoisDoJogo();             // opção "Fechar a Steam depois do jogo"
    void passo();
    void definirTempos(int jogo, int instalacao, int depois, int travado) { m_tJogo = jogo; m_tInstalacao = instalacao; m_tDepois = depois; m_tTravado = travado; }  // segundos

signals:
    void mudou();
    void ficouBaixando();            // a instalação foi confirmada: a Steam continua até terminar

private:
    enum Motivo { Nenhum, Jogo, Janela };
    void esperar(Motivo m, int segundos);
    bool jogoDela() const;
    Steam *m_steam;
    Executor *m_executor;
    QTimer m_relogio;
    QElapsedTimer m_desde, m_total, m_semAvancar;
    QHash<quint32, int> m_visto;
    Motivo m_motivo = Nenhum;
    bool m_conferindo = false;
    int m_minimo = 0, m_tJogo = 20, m_tInstalacao = 4, m_tDepois = 15, m_tTravado = 900;
};
