#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariantList>

class Biblioteca;
class Loja;
class Rede;

// Busca da aba Loja: junta o que o usuário já tem com o catálogo público da Steam, da Epic e da GOG.
// Comprar é sempre no site ou no app da própria loja.
class Vitrine : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList resultados READ resultados NOTIFY mudou)
    Q_PROPERTY(bool ocupado READ ocupado NOTIFY mudou)
    Q_PROPERTY(QString aviso READ aviso NOTIFY mudou)
    Q_PROPERTY(QString texto READ texto NOTIFY mudou)
    Q_PROPERTY(QVariantList gratis READ gratis NOTIFY mudou)   // jogos grátis da semana na Epic
public:
    Vitrine(Rede *rede, Biblioteca *biblioteca, Loja *epic, Loja *gog, Loja *steam, Loja *recomp = nullptr, QObject *pai = nullptr);

    QVariantList resultados() const { return m_resultados; }
    bool ocupado() const { return m_pendentes > 0; }
    QString aviso() const { return m_aviso; }
    QString texto() const { return m_texto; }
    QVariantList gratis() const { return m_gratis; }

    Q_INVOKABLE void buscar(const QString &texto);
    Q_INVOKABLE void limpar();
    Q_INVOKABLE void carregarGratis();

    static QVariantList lerSteam(const QJsonObject &o);         // consulta rápida: no máximo 10 jogos
    static QVariantList lerSteamCompleta(const QJsonObject &o); // a mesma busca da página da loja
    static QVariantList lerEpic(const QJsonObject &o);
    static QVariantList lerGog(const QJsonObject &o);
    static QStringList enderecosDaSteam(const QJsonObject &arte, const QStringList &tipos);   // "assets" da API da loja -> endereços
    static QVariantList lerGratis(const QJsonObject &o, const QDateTime &agora);

signals:
    void mudou();

private:
    void juntar();
    void buscarSteam(int vez);
    void buscarEpic(int vez, bool reserva);
    void capasDaSteam(int vez);
    Rede *m_rede;
    Biblioteca *m_biblioteca;
    Loja *m_epic, *m_gog, *m_contaSteam, *m_recomp;
    QVariantList m_resultados, m_gratis, m_meus, m_steam, m_daGog, m_daEpic, m_doRecomp;
    QString m_aviso, m_texto;
    QDateTime m_gratisEm;
    int m_pendentes = 0, m_busca = 0;
    QStringList m_falhas;     // lojas que não responderam
};
