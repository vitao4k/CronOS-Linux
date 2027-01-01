#pragma once
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QVariantMap>
#include <QFile>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class Rede;

// O CronOS em si: se está aberto pela ISO, se está instalado, e a troca do launcher por um mais novo.
// O launcher novo é um AppImage que a pessoa deixou em Downloads. Ele fica na pasta dela, e o do sistema continua lá: se o novo
// não abrir, a sessão (cronos-sessoes) volta sozinha para o do sistema.
class Atualizador : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool aoVivo READ aoVivo CONSTANT)
    Q_PROPERTY(bool instalado READ instalado CONSTANT)
    Q_PROPERTY(QString versao READ versao CONSTANT)             // do CronOS, e não do launcher
    Q_PROPERTY(QString arquivo READ arquivo NOTIFY mudou)       // o AppImage mais novo em Downloads, ou ""
    Q_PROPERTY(bool anterior READ anterior NOTIFY mudou)        // há uma versão do sistema para onde voltar
    Q_PROPERTY(bool trocando READ trocando NOTIFY mudou)
    // A versão nova que está no GitHub do projeto: { versao, bytes, notas }. {} = nenhuma.
    Q_PROPERTY(QVariantMap nova READ nova NOTIFY mudou)
    Q_PROPERTY(bool procurando READ procurando NOTIFY mudou)
    Q_PROPERTY(int baixado READ baixado NOTIFY andou)           // 0 a 100, ou -1
    Q_PROPERTY(QString pagina READ pagina CONSTANT)
    Q_PROPERTY(bool semProtecoes READ semProtecoes CONSTANT)    // valendo agora
    Q_PROPERTY(bool usbComDefeito READ usbComDefeito CONSTANT)  // ligou com a opção de boot que desliga as portas USB 2.0
public:
    Atualizador(const QString &dados, const QString &downloads, const QString &raiz = {}, QObject *pai = nullptr);
    ~Atualizador() override;
    bool aoVivo() const { return m_aoVivo; }
    bool instalado() const { return m_instalado; }
    QString versao() const { return m_versao; }
    QString arquivo() const { return m_arquivo; }
    bool anterior() const;
    bool trocando() const { return m_teste; }
    bool semProtecoes() const { return m_semProtecoes; }
    bool usbComDefeito() const { return m_usbComDefeito; }
    static bool maisNova(const QString &a, const QString &b);
    static bool ehAppImage(const QString &arquivo);
    Q_INVOKABLE void procurar();
    // ---- Pela internet ----
    void definirRede(Rede *rede) { m_rede = rede; }
    void definirEndereco(std::function<QString(const QString &)> f) { m_trocar = std::move(f); }     // só nos testes
    QVariantMap nova() const { return m_nova; }
    bool procurando() const { return m_procurando; }
    int baixado() const { return m_baixado; }
    QString pagina() const { return QStringLiteral("https://github.com/" REPOSITORIO "/releases"); }
    static QVariantMap escolher(const QByteArray &json, const QString &atual);
    Q_INVOKABLE void procurarNaInternet();                      // responde por procurou()
    Q_INVOKABLE void baixarNova();                              // baixa, confere e troca; responde por trocou()
    Q_INVOKABLE void cancelarDownload();
    Q_INVOKABLE void trocar();                                  // responde por trocou()
signals:
    void mudou();
    void trocou(bool ok, const QString &texto);
    void procurou(bool ok);
    void andou();
private:
    void acabar(bool ok, const QString &texto);
    void trocarPor(const QString &arquivo);
    void parar(const QString &erro);
    Rede *m_rede = nullptr;
    QNetworkAccessManager *m_net = nullptr;
    QNetworkReply *m_resposta = nullptr;
    std::function<QString(const QString &)> m_trocar;
    QVariantMap m_nova;
    QFile m_parte;
    bool m_procurando = false;
    int m_baixado = -1;
    QString m_raiz, m_pasta, m_downloads, m_versao, m_arquivo;
    bool m_aoVivo, m_instalado, m_semProtecoes, m_usbComDefeito;
    QProcess *m_teste = nullptr;
};
