#pragma once
#include "loja.h"

class Gog : public Loja {
    Q_OBJECT
public:
    Gog(Rede *rede, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai = nullptr);

    bool conectada() const override;
    QUrl enderecoLogin() const override;
    QString codigoDe(const QUrl &url) const override;
    void entrar(const QString &codigo) override;
    void atualizar() override;
    void detalhar(const QString &id, const QString &plataforma) override;
    QString pagina() const override { return "https://www.gog.com/"; }
    bool ehPagina(const QString &host) const override { return host == "gog.com" || host.endsWith(".gog.com"); }
    Comando comandoDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma) const override;
    void concluirDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma, std::function<void(const QString &)> pronto) override;
    void mudarPasta(const QString &id, const QString &nova, std::function<void(const QString &)> pronto) override;
    void desinstalar(const QString &id, std::function<void(const QString &)> pronto) override;
    Executor::Comando montarJogo(const QVariantMap &item, const Executor &executor) override;

    // Troca as variáveis da GOG (<?DOCUMENTS?>, %LocalAppData%...) pela pasta de verdade.
    static QString pastaDeSaves(const QString &modelo, const QString &windows, const QString &jogo);
    // Dados do gamesdb -> jogo, ou id vazio se não for um jogo visível.
    static JogoLoja lerJogo(const QJsonObject &o, const QString &id);

protected:
    QProcessEnvironment ambienteFerramenta() const override;
    QStringList argumentosFixos() const override { return {"--auth-config-path", arquivoConta()}; }
    void apagarConta() override;
    void sincronizar(const JogoLoja &j, const QString &idItem, const Executor &ex, const QString &sentido, RetornoSaves pronto) override;
    void primeiraVez(const JogoLoja &j, const QString &idItem, const Executor &ex, Texto texto, std::function<void()> pronto) override;

private:
    struct Local { QString nome, pasta; };
    QString pasta() const { return m_dados + "/contas/gog"; }
    QString arquivoConta() const { return pasta() + "/auth.json"; }
    QString suporte(const QString &id) const { return m_dados + "/lojas/gog-suporte/" + id; }
    QString redistribuiveis() const { return m_dados + "/lojas/gog-componentes"; }
    // Código de acesso válido (o gogdl renova quando vence). "" = não deu.
    void acesso(std::function<void(const QString &token, const QString &usuario)> pronto);
    void pagina_(const QString &token, const QString &usuario, const QString &proxima, QJsonArray juntos);
    void completar(const QString &token, const QJsonArray &itens);
    void terminarLista(const QStringList &ids);
    void conferirVersoes();
    QJsonObject infoDoJogo(const JogoLoja &j) const;
    void locaisDeSaves(const JogoLoja &j, const QString &windows, std::function<void(bool, const QList<Local> &)> pronto);
    void sincronizarLocais(const QString &idJogo, const QString &idItem, const QList<Local> &locais, const QString &acao, bool mudou, RetornoSaves pronto);

    QMap<QString, JogoLoja> m_novos;
    int m_faltam = 0;
    bool m_falhou = false;
};
