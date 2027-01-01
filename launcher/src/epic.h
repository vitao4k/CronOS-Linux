#pragma once
#include "loja.h"

class Epic : public Loja {
    Q_OBJECT
public:
    Epic(Rede *rede, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai = nullptr);

    bool conectada() const override;
    QUrl enderecoLogin() const override;
    QString codigoDe(const QUrl &url) const override;
    void entrar(const QString &codigo) override;
    void atualizar() override;
    void detalhar(const QString &id, const QString &plataforma) override;
    QString pagina() const override { return "https://store.epicgames.com/pt-BR/"; }
    bool ehPagina(const QString &host) const override { return host == "epicgames.com" || host.endsWith(".epicgames.com"); }
    void bilhete(const QString &destino, std::function<void(const QString &)> pronto) override;
    bool temBilhete() const override { return true; }
    Comando comandoDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma) const override;
    void concluirDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma, std::function<void(const QString &)> pronto) override;
    void mudarPasta(const QString &id, const QString &nova, std::function<void(const QString &)> pronto) override;
    void desinstalar(const QString &id, std::function<void(const QString &)> pronto) override;
    Executor::Comando montarJogo(const QVariantMap &item, const Executor &executor) override;
    void cancelarPreparo() override { Loja::cancelarPreparo(); }

    // Lê a saída de "legendary list --json".
    static QList<JogoLoja> lerLista(const QByteArray &json);

protected:
    QProcessEnvironment ambienteFerramenta() const override;
    void apagarConta() override;
    void sincronizar(const JogoLoja &j, const QString &idItem, const Executor &ex, const QString &sentido, RetornoSaves pronto) override;

private:
    QString pasta() const { return m_dados + "/contas/epic"; }
    void receberLista(const Saida &s);
    void lerInstalados();
};
