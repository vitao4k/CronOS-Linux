#pragma once
#include "loja.h"

class Recomp;

// Catálogo do RecompLauncher na aba Loja: o que ele sabe instalar neste PC, instalado ou não. Quem baixa, confere o jogo
// original e instala é sempre o RecompLauncher, por um link que ele mesmo oferece. Aqui só se mostra a lista.
class LojaRecomp : public Loja {
    Q_OBJECT
public:
    LojaRecomp(Rede *rede, Recomp *recomp, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai = nullptr);

    bool conectada() const override;
    void atualizar() override;
    QString pagina() const override { return "https://recomplauncher.com/"; }
    Q_INVOKABLE QString paginaDe(const QString &id) const { return "https://recomplauncher.com/game/" + id; }
    Q_INVOKABLE QString sobre(const QString &id) const { return m_sobre.value(id); }

    // Jogos do catálogo que têm versão para Linux ou Windows, com o nome do jogo original.
    static QList<JogoLoja> lerCatalogo(const QByteArray &json, QHash<QString, QString> *sobre = nullptr);

    // Nada disso é com o launcher.
    QString pastaNavegador() const override { return {}; }
    QUrl enderecoLogin() const override { return {}; }
    QString codigoDe(const QUrl &) const override { return {}; }
    void entrar(const QString &) override {}
    void detalhar(const QString &id, const QString &) override { emit detalhesProntos(id, {}); }
    Comando comandoDownload(const QString &, const QString &, const QString &, const QString &) const override { return {{}, {}, tr("Quem instala é o RecompLauncher.")}; }
    void concluirDownload(const QString &, const QString &, const QString &, const QString &, std::function<void(const QString &)> pronto) override { pronto(tr("Quem instala é o RecompLauncher.")); }
    void desinstalar(const QString &, std::function<void(const QString &)> pronto) override { pronto(tr("Desinstale pelo RecompLauncher.")); }
    void mudarPasta(const QString &, const QString &, std::function<void(const QString &)> pronto) override { pronto(tr("Mova pelo RecompLauncher.")); }
    Executor::Comando montarJogo(const QVariantMap &, const Executor &) override { return {}; }

protected:
    QProcessEnvironment ambienteFerramenta() const override { return m_ambiente; }
    void apagarConta() override {}
    void sincronizar(const JogoLoja &, const QString &, const Executor &, const QString &, RetornoSaves pronto) override { pronto(Saves::Igual); }

private:
    void receber(const QByteArray &json);
    void marcar();
    void lerPaginas();
    QSet<QString> m_pedidas;
    Recomp *m_recomp;
    QHash<QString, QString> m_sobre;
    QSet<QString> m_tinha;
    bool m_primeira = true;
};
