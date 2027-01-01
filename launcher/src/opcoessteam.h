#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class Steam;

// Leva os ajustes do launcher (GameMode e MangoHud) aos jogos que a Steam abre.
// Cada jogo ganha, uma vez, uma chamada curta nas "Opções de inicialização"; ela lê os ajustes na hora em que o jogo abre, então
// mudar um deles depois não pede mais nada à Steam. O que a pessoa escreveu ali continua, e se o CronOS for apagado o jogo abre igual.
class OpcoesSteam : public QObject {
    Q_OBJECT
public:
    using Texto = std::function<void(const QString &)>;
    using Pronto = std::function<void()>;
    using Linhas = QStringList;      // "NOME=valor", "+gamemode", "+mangohud"

    OpcoesSteam(Steam *steam, const QString &dados, QObject *pai = nullptr);

    // O que vale para todos os jogos. Gravado na hora.
    void ajustar(const Linhas &todos);
    static Linhas linhas(bool gamemode, const QString &mangohud);

    // Antes de abrir um jogo da Steam. Se faltar a chamada dele e a Steam estiver aberta, fecha, escreve e segue (só nesse caso).
    void preparar(quint32 appid, Texto texto, Pronto pronto);
    void cancelar();
    // Com a Steam fechada, deixa todos os jogos instalados prontos. Devolve quantos mudaram.
    int escrever();
    bool pronto(quint32 appid) const;                  // a chamada está no arquivo da Steam
    bool retirado(quint32 appid) const;                // a pessoa apagou a chamada: não volta sozinha
    Q_INVOKABLE void devolver(const QString &appid);   // a pessoa quer de novo
    Q_INVOKABLE bool foiRetirado(const QString &appid) const { return retirado(appid.toUInt()); }
    Q_INVOKABLE QString retirarDeTodos();              // tira a chamada de todos os jogos; devolve o que houve
    bool desligado() const { return m_desligado; }
    Q_INVOKABLE bool ativo() const { return !m_desligado; }
    Q_INVOKABLE void religar();

    // Junta a chamada ao que já estava escrito, e o contrário.
    QString juntar(const QString &atual, quint32 appid) const;
    static QString separar(const QString &atual);
    static bool tem(const QString &opcoes) { return opcoes.contains(SINAL); }

    void definirFechar(std::function<void()> f) { m_fechar = std::move(f); }
    void definirLivre(std::function<bool()> f) { m_livre = std::move(f); }    // nada em andamento na Steam: pode ser fechada
    void definirTempos(int passoMs, int prazoMs) { m_relogio.setInterval(passoMs); m_prazo = prazoMs; }

signals:
    void avisou(const QString &texto);

private:
    static constexpr const char *SINAL = "cronos-jogo";
    QString chave(quint32 appid) const;
    QString arquivo() const;                   // localconfig.vdf da conta em uso
    QHash<quint32, QString> lerOpcoes() const;
    bool gravar(const QHash<quint32, QString> &novas);
    bool gravarTexto(const QString &nome, const Linhas &l);
    void instalar();
    void passo();
    void guardar();
    Steam *m_steam;
    QString m_pasta, m_anotacoes;
    QTimer m_relogio;
    QElapsedTimer m_desde;
    int m_prazo = 45000, m_fora = 0;
    Texto m_texto;
    Pronto m_pronto;
    std::function<void()> m_fechar;
    std::function<bool()> m_livre;
    QVariantMap m_postos;                      // jogo -> quantas vezes a chamada foi vista de volta no arquivo depois de escrita
    bool m_desligado = false;
};
