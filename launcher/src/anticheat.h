#pragma once
#include "ampliador.h"
#include <QHash>
#include <QObject>
#include <QVariantList>
#include <functional>

class Rede;

// EasyAntiCheat nos jogos de Windows. O Proton precisa de um componente da Valve para ele, o "Proton EasyAntiCheat Runtime".
// Se a Steam já o instalou, é o dela que vale. Senão, vem do catálogo do Lutris, como no Heroic, e fica na pasta do launcher.
// Ele só funciona nos jogos em que o estúdio liberou o Linux: a lista disso é a do AreWeAntiCheatYet.
// Nada aqui altera o jogo nem o anti-cheat.
class AntiCheat : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString estado READ estado NOTIFY mudou)          // "" (falta) | baixando | steam | nosso
    Q_PROPERTY(QVariantList jogos READ jogos NOTIFY mudou)       // [{ id, nome, linux: "sim" | "exige" | "nao" | "" }]
public:
    AntiCheat(Rede *rede, const QString &dados, std::function<QStringList()> bibliotecas, QObject *pai = nullptr);
    QString estado() const;
    QVariantList jogos() const { return m_jogos; }
    QString runtime() const;                                     // a pasta para PROTON_EAC_RUNTIME, ou ""
    void definirJogos(std::function<QList<Ampliador::Local>()> f) { m_locais = std::move(f); }

    Q_INVOKABLE void procurar(bool deNovo = false);              // quais jogos usam; se faltar o componente, baixa sozinho
    Q_INVOKABLE void baixar(bool avisarSempre = true);
    void receber(const QByteArray &pacote, bool avisarSempre);   // confere o pacote baixado e o põe no lugar
    void pausar(bool sim) { m_pausado = sim; }                   // durante um jogo, não baixa

    // O que vale a pena dizer antes de abrir: "nao", "exige", ou "" (pode abrir direto).
    Q_INVOKABLE QString problema(const QString &id) const;
    // O EasyAntiCheat novo (Linux v2, o do Fortnite) confere como o PC ligou. O que dessa lista falta aqui.
    Q_INVOKABLE QStringList falta() const { return faltaEm({}); }
    static QStringList faltaEm(const QString &raiz);
    static bool usa(const QString &pasta);
    static QString conferir(const QString &pasta);               // onde está o componente dentro dela, ou ""
    static QString enderecoDe(const QByteArray &catalogo);
    static QString aceita(const QJsonArray &lista, const QString &nome, quint32 appid);      // "sim" | "exige" | "nao" | ""
    void definirEnderecos(const QString &catalogo, const QString &lista) { m_catalogo = catalogo; m_lista = lista; }   // só nos testes

signals:
    void mudou();
    void avisou(const QString &texto, bool erro);

private:
    void classificar();
    void guardar() const;
    Rede *m_rede;
    QString m_dados, m_catalogo = "https://lutris.net/api/runtimes", m_lista = "https://raw.githubusercontent.com/AreWeAntiCheatYet/AreWeAntiCheatYet/HEAD/games.json";
    std::function<QStringList()> m_bibliotecas;
    std::function<QList<Ampliador::Local>()> m_locais;
    QVariantList m_jogos;
    QStringList m_olhados;
    bool m_baixando = false, m_procurando = false, m_pausado = false, m_tentou = false;
};
