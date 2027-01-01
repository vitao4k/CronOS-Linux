#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

// FSR 4.1 em jogos que não o têm, pelo OptiScaler (GPL-3.0): ele recebe o que o jogo mandaria para o DLSS, o XeSS ou o FSR 3
// e usa o FSR 4 no lugar. Baixado do endereço oficial, com a soma conferida, só quando a pessoa pede. Nunca é ligado sozinho,
// e não em jogos com anti-cheat: trocar arquivos deles pode dar banimento.
class Ampliador : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
    Q_PROPERTY(bool procurando READ procurando NOTIFY mudou)
    Q_PROPERTY(int baixando READ baixando NOTIFY mudou)       // 0 a 100, ou -1
    Q_PROPERTY(QVariantList jogos READ jogos NOTIFY mudou)    // [{ id, nome, estado: pode | ligado | anticheat, entrada }]
    Q_PROPERTY(bool marca READ marca WRITE definirMarca NOTIFY mudou)
public:
    struct Local { QString id, nome, pasta, windows; };
    struct Analise { QString pasta, entrada, bloqueio; bool compativel() const { return !pasta.isEmpty() && !entrada.isEmpty(); } };
    static constexpr const char *VERSAO = "0.9.5";

    explicit Ampliador(const QString &dados, QObject *pai = nullptr);
    int revisao() const { return m_revisao; }
    bool procurando() const { return m_procurando; }
    int baixando() const { return m_pct; }
    QVariantList jogos() const { return m_jogos; }
    bool marca() const { return m_marca; }
    void definirMarca(bool m);                               // desenha "FSR 4" no jogo, para conferir se está ativo
    void definirJogos(std::function<QList<Local>()> f) { m_locais = std::move(f); }
    void definirPlaca(std::function<QString()> f) { m_placa = std::move(f); }

    Q_INVOKABLE void procurar(bool deNovo = false);          // olha as pastas dos jogos, sem travar a tela
    Q_INVOKABLE void ligar(const QString &id);               // responde em terminou()
    Q_INVOKABLE void desligar(const QString &id);
    QString dll(const QString &id) const { return m_ligados.value(id).toMap()["dll"].toString(); }   // "dxgi" etc., ou ""
    void antesDeAbrir(const QString &id);                    // o "Windows" do jogo pode ter acabado de nascer

    static Analise analisar(const QString &pasta);
    static QString instalar(const QString &pacote, const QString &pasta, const QString &placa, bool marca, QVariantMap &registro);   // "" = certo
    static bool remover(const QVariantMap &registro);
    static QByteArray editarIni(QByteArray ini, const QList<QPair<QByteArray, QByteArray>> &valores);
    static QByteArray editarRegistro(const QByteArray &reg, const QString &dll, bool ligar);
    static QString extrair(const QString &arquivo, const QString &destino);
    static bool rdna4(const QString &placa);

signals:
    void mudou();
    void terminou(const QString &texto, bool erro);

private:
    void baixar(std::function<void(const QString &erro)> pronto);
    void instalarEm(const QString &id);
    void guardar();
    void avisar() { ++m_revisao; emit mudou(); }
    Local local(const QString &id) const;
    static bool noRegistro(const QString &windows, const QString &dll, bool ligar);
    QString pacote() const { return m_dados + "/optiscaler/" + VERSAO; }
    QString m_dados;
    std::function<QList<Local>()> m_locais;
    std::function<QString()> m_placa;
    QVariantMap m_ligados;
    QVariantList m_jogos;
    QNetworkAccessManager *m_rede;
    bool m_procurando = false, m_marca = false;
    QStringList m_olhados;
    int m_pct = -1, m_revisao = 0;
};
