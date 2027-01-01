#pragma once
#include "loja.h"
#include <QSet>
#include <QTimer>

class Steam;

// Biblioteca da Steam: tudo que a pessoa tem, instalado ou não. Quem baixa, instala e abre é sempre a própria Steam.
//
// De onde vem a lista:
//  1. Automático: os arquivos que o programa da Steam deixa no computador depois que a pessoa entra nele.
//  2. Opcional: entrando na página oficial da Steam. A janela de login lê só os números dos jogos e se apaga;
//     nem senha, nem cookie, nem código de acesso chega ao launcher ou fica guardado.
// Nomes, tipos e capas vêm da API pública da loja, que não precisa de conta.
class ContaSteam : public Loja {
    Q_OBJECT
    Q_PROPERTY(bool completa READ completa NOTIFY mudou)     // a lista veio do login
    Q_PROPERTY(int semDados READ semDados NOTIFY mudou)      // jogos que a loja não descreve mais
public:
    ContaSteam(Rede *rede, Steam *steam, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai = nullptr);

    bool conectada() const override;
    bool completa() const { return !m_daConta.isEmpty(); }
    int semDados() const { return m_semDados; }
    QUrl enderecoLogin() const override { return QUrl("https://store.steampowered.com/login/?redir=&redir_ssl=1"); }
    QString codigoDe(const QUrl &url) const override;
    void entrar(const QString &codigo) override;
    void atualizar() override;
    Q_INVOKABLE void esquecerLogin();
    void detalhar(const QString &id, const QString &plataforma) override;
    QString pastaNavegador() const override { return {}; }
    QString pagina() const override { return "https://store.steampowered.com/"; }
    // Baixando agora: 0 a 100, ou -1.
    Q_INVOKABLE int progresso(const QString &id) const;
    Q_INVOKABLE bool baixandoAlgo() const;

    Comando comandoDownload(const QString &, const QString &, const QString &, const QString &) const override { return {{}, {}, tr("Os jogos da Steam são instalados pela Steam.")}; }
    void concluirDownload(const QString &, const QString &, const QString &, const QString &, std::function<void(const QString &)> pronto) override { pronto(tr("Os jogos da Steam são instalados pela Steam.")); }
    void desinstalar(const QString &, std::function<void(const QString &)> pronto) override { pronto(tr("Desinstale pela Steam.")); }
    Executor::Comando montarJogo(const QVariantMap &, const Executor &) override { return {}; }   // quem abre é a Steam
    void mudarPasta(const QString &, const QString &, std::function<void(const QString &)> pronto) override { pronto(tr("Mova pela Steam.")); }

    // Números dos jogos que a Steam conhece neste computador.
    static QSet<quint32> locais(const QString &raiz, const QString &conta);
    // Os jogos de cada licença da conta (packageinfo.vdf, binário). É o que traz os que nunca foram instalados.
    static QSet<quint32> lerLicencas(const QByteArray &d);
    // Nome e tipo guardados pela própria Steam (appinfo.vdf, binário). Serve para jogos que já saíram da loja.
    static QHash<quint32, QPair<QString, QString>> lerAppinfo(const QByteArray &d, const QSet<quint32> &quais);

protected:
    QProcessEnvironment ambienteFerramenta() const override { return m_ambiente; }
    void apagarConta() override { esquecerLogin(); }
    void sincronizar(const JogoLoja &, const QString &, const Executor &, const QString &, RetornoSaves pronto) override { pronto(Saves::Igual); }

private:
    void marcarInstalados();
    void consultar();
    void terminar();
    void carregarConta();
    void gravarConta() const;
    Steam *m_steam;
    QTimer m_olhar;                                    // enquanto a Steam está aberta
    qint64 m_vistoEm = 0;
    QSet<quint32> m_daConta, m_ignorados, m_pedindo;   // ignorados: DLCs, trilhas, ferramentas
    QHash<quint32, qint64> m_ausentes;                 // a loja não respondeu por eles: quando tentar de novo
    QList<quint32> m_fila;
    int m_semDados = 0;
    QHash<quint32, int> m_visto;      // andamento dos downloads já mostrado
    qint64 m_refeito = 0;     // quando nomes e capas foram consultados pela última vez, do começo
    bool m_falhou = false;
};
