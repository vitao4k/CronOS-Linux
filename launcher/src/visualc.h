#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

// Componentes "Visual C++" que muitos jogos de Windows esperam achar no computador.
// Descobre pelos próprios arquivos do jogo quais ele usa, vê se o Windows dele já tem os da Microsoft, e instala os que faltam
// com o instalador oficial, dentro do Proton daquele jogo. Os outros jogos e o sistema não mudam.
class VisualC : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool instalando READ instalando NOTIFY mudou)
    Q_PROPERTY(QString nome READ nome NOTIFY mudou)          // do jogo
    Q_PROPERTY(QString texto READ texto NOTIFY mudou)
    Q_PROPERTY(int pct READ pct NOTIFY mudou)                // -1 = não dá para saber
public:
    struct Local { QString nome, pasta, programa, windows; };   // programa: o .exe, se for conhecido; windows: a pasta com o drive_c
    struct Comando { QStringList partes; QList<QPair<QString, QString>> ambiente; QString prefixo, erro; };
    struct Pacote { QString chave, nome, url; QStringList argumentos, outros = {}; };   // chave: "14-x64"; outros: endereços reservas

    explicit VisualC(const QString &cache, const QString &dados, const QProcessEnvironment &ambiente, QObject *pai = nullptr);
    ~VisualC() override;
    void definirLocal(std::function<Local(const QString &id)> f) { m_local = std::move(f); }
    void definirProton(std::function<Comando(const QString &id)> f) { m_proton = std::move(f); }

    bool instalando() const { return !m_id.isEmpty() && !m_calado; }
    QString nome() const { return m_nome; }
    QString texto() const { return m_texto; }
    int pct() const { return m_pct; }

    // Olha os arquivos do jogo sem travar a tela. Responde em visto(); vazio = não falta nada.
    Q_INVOKABLE void procurar(const QString &id);
    Q_INVOKABLE bool ignorado(const QString &id) const;      // a pessoa escolheu abrir mesmo assim
    Q_INVOKABLE void ignorar(const QString &id, bool sim);
    Q_INVOKABLE void instalar(const QString &id);
    Q_INVOKABLE void cancelar();

    // ---- Peças, separadas para os testes ----
    struct Programa { bool ok = false, x64 = false; QStringList bibliotecas; };   // bibliotecas: em minúsculas
    static Programa ler(const QString &arquivo);
    static QString chaveDe(const QString &biblioteca, bool x64);     // "msvcp140.dll" -> "14-x64"; "" = não é daqui
    static QStringList precisa(const Local &l);
    static bool original(const QString &dll);                        // da Microsoft, e não a imitação que vem com o Proton
    static bool tem(const QString &windows, const QString &chave);
    static QString preferencia(const QString &windows);              // para WINEDLLOVERRIDES; "" = nada instalado
    static Pacote pacote(const QString &chave);
    static bool enderecoOficial(const QUrl &u);
    static bool pareceInstalador(const QString &arquivo);            // inteiro, e com assinatura da Microsoft
    static bool inteiro(const QString &arquivo);                     // um programa de Windows, e não uma página de erro
    static QStringList trazidos(const Local &l, const QString &chave);       // instaladores que vieram com o jogo, o mais novo primeiro
    void definirDownloads(const QString &p) { m_downloads = p; }
    // Deixa os mais usados prontos, sem avisar ninguém: assim nenhum jogo espera por eles.
    void adiantar();
    void definirPacotes(std::function<Pacote(const QString &)> f) { m_pacote = std::move(f); }
    void definirOficial(std::function<bool(const QUrl &)> f) { m_oficial = std::move(f); }

signals:
    void mudou();
    void visto(const QString &id, const QStringList &faltam, const QString &nomes);
    void terminou(const QString &id, bool ok, const QString &texto);

private:
    void proximo();
    struct Fonte { enum Tipo { Arquivo, Qt, Curl } tipo; QString onde; };
    void tentar();                                          // a próxima fonte do pacote atual
    void baixar(const QString &url);
    void comCurl(const QString &url);
    void chegou(const QString &temp, const QString &motivo, const QString &detalhe);
    void anotar(const QString &t);
    void rodar(const Pacote &p, const QString &instalador);
    void acabar(bool ok, const QString &texto);
    void dizer(const QString &t, int pct);
    void guardar();
    QList<Fonte> m_fontes;
    Pacote m_atual;
    QString m_cache, m_arquivo, m_id, m_nome, m_texto, m_downloads, m_motivo;
    bool m_calado = false;                                  // adiantando: ninguém está esperando
    QProcessEnvironment m_ambiente;
    int m_pct = -1, m_total = 0;
    QStringList m_fila;
    QHash<QString, QStringList> m_faltam;
    QSet<QString> m_ignorados;
    std::function<Local(const QString &)> m_local;
    std::function<Comando(const QString &)> m_proton;
    std::function<Pacote(const QString &)> m_pacote;
    std::function<bool(const QUrl &)> m_oficial;
    QNetworkAccessManager *m_rede;
    QPointer<QNetworkReply> m_baixa;
    QPointer<QProcess> m_processo;
};
