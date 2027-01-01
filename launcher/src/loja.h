#pragma once
#include "biblioteca.h"
#include "executor.h"
#include <QObject>
#include <QJsonDocument>
#include <QPointer>
#include <QSet>
#include <QProcess>
#include <QUrl>

class Rede;

struct JogoLoja {
    QString id, titulo, capa, heroi;
    QString versao;             // a mais nova na loja
    QString impedimento;        // por que não dá para instalar aqui, ou ""
    bool nativo = false;        // tem versão para Linux
    bool nuvem = false;         // saves na nuvem
    // Quando instalado
    bool instalado = false;
    QString pasta, versaoInstalada, plataforma = "windows", idioma;
    qint64 tamanho = 0;
    bool pendente = false;      // Steam e RecompLauncher: quem sabe que há uma versão nova são eles
    bool desatualizado() const { return instalado && (pendente || (!versao.isEmpty() && !versaoInstalada.isEmpty() && versao != versaoInstalada)); }
};

// O que é comum entre Epic e GOG. O trabalho pesado (baixar, instalar, saves) é feito pelas mesmas
// ferramentas que o Heroic usa: legendary e gogdl. O launcher nunca vê a senha: ela só é digitada
// na página oficial da loja, e o que fica guardado é o código de acesso que a loja entrega.
class Loja : public QObject, public Executor::Loja {
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString nome READ nome CONSTANT)
    Q_PROPERTY(bool conectada READ conectada NOTIFY mudou)
    Q_PROPERTY(QString usuario READ usuario NOTIFY mudou)
    Q_PROPERTY(bool ocupada READ ocupada NOTIFY mudou)       // atualizando a lista ou entrando
    Q_PROPERTY(QString erro READ erro NOTIFY mudou)
    Q_PROPERTY(int total READ total NOTIFY mudou)
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
public:
    struct Comando { QStringList partes; QProcessEnvironment ambiente; QString erro; };

    Loja(const QString &id, const QString &nome, const QString &ferramenta, Rede *rede, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai);

    QString id() const { return m_id; }
    QString nome() const { return m_nome; }
    QString usuario() const { return m_usuario; }
    bool ocupada() const { return m_ocupada > 0; }
    QString erro() const { return m_erro; }
    int total() const { return int(m_jogos.size()); }
    int revisao() const { return m_revisao; }
    virtual bool conectada() const = 0;

    // ---- Conta ----
    virtual QUrl enderecoLogin() const = 0;
    // Código de acesso, se este endereço for o de "login concluído" da loja; senão vazio.
    virtual QString codigoDe(const QUrl &url) const = 0;
    virtual void entrar(const QString &codigo) = 0;          // termina em loginTerminou
    void definirSaves(bool sincroniza) { m_sincroniza = sincroniza; }
    Q_INVOKABLE void sair();
    // Sessão do site da loja, para as páginas dela abrirem já conectadas. Pasta privada; "Sair da conta" apaga. "" = não guarda.
    virtual QString pastaNavegador() const { return m_dados + "/contas/navegador-" + m_id; }
    virtual bool ehPagina(const QString &host) const { Q_UNUSED(host) return false; }
    bool sessaoVencida() const;
    void sessaoAberta();
    // Endereço de uso único que conecta o site com a conta do launcher e segue para "destino", ou "".
    virtual void bilhete(const QString &destino, std::function<void(const QString &)> pronto) { Q_UNUSED(destino) pronto({}); }
    virtual bool temBilhete() const { return false; }

    // ---- Jogos ----
    Q_INVOKABLE virtual void atualizar() = 0;
    Q_INVOKABLE QVariantList jogos(const QString &filtro, const QString &busca) const;  // filtro: todos | instalados | instalar
    Q_INVOKABLE QVariantMap jogo(const QString &id) const;
    Q_INVOKABLE virtual void detalhar(const QString &id, const QString &plataforma) = 0;  // termina em detalhesProntos
    Q_INVOKABLE virtual QString pagina() const = 0;
    virtual Comando comandoDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma) const = 0;
    // O download terminou: confere e registra. pronto("") = instalado.
    virtual void concluirDownload(const QString &tipo, const QString &id, const QString &base, const QString &plataforma, std::function<void(const QString &)> pronto) = 0;
    virtual void desinstalar(const QString &id, std::function<void(const QString &)> pronto) = 0;
    // Os arquivos já estão na pasta nova: só atualiza o registro.
    virtual void mudarPasta(const QString &id, const QString &nova, std::function<void(const QString &)> pronto) = 0;
    Q_INVOKABLE void remover(const QString &id);   // desinstala e avisa
    QList<Item> instalados() const;

    // ---- Abrir ----
    void preparar(const QVariantMap &item, const Executor &executor, Texto texto, Pronto pronto) override;
    void cancelarPreparo() override;
    void depoisDeJogar(const QVariantMap &item, const Executor &executor);

    static QString acharFerramenta(const QString &nome);
    // Copia os saves locais antes de qualquer download da nuvem. Falhou = não baixa.
    bool guardarCopia(const QString &idItem, const QStringList &pastas) const;

signals:
    void mudou();
    void loginTerminou(bool ok, const QString &texto);
    void detalhesProntos(const QString &id, const QVariantMap &d);  // { baixar, disco, versao, erro }
    void aviso(const QString &texto);

protected:
    struct Saida { int codigo = -1; QByteArray texto, erros; bool ok() const { return codigo == 0; } };
    using Retorno = std::function<void(const Saida &)>;
    enum class Saves { Igual, Feito, Conflito, Falhou };
    using RetornoSaves = std::function<void(Saves)>;

    virtual QProcessEnvironment ambienteFerramenta() const = 0;
    virtual QStringList argumentosFixos() const { return {}; }
    virtual void apagarConta() = 0;
    // sentido: "antes" (baixar) | "depois" (enviar) | "nuvem" | "local" (escolha do usuário em um conflito)
    virtual void sincronizar(const JogoLoja &j, const QString &idItem, const Executor &ex, const QString &sentido, RetornoSaves pronto) = 0;
    // Passos dentro do Windows do jogo que só acontecem na primeira vez.
    virtual void primeiraVez(const JogoLoja &j, const QString &idItem, const Executor &ex, Texto texto, std::function<void()> pronto) { Q_UNUSED(j) Q_UNUSED(idItem) Q_UNUSED(ex) Q_UNUSED(texto) pronto(); }

    void rodar(const QStringList &args, Retorno r, int limiteMs = 180000, const QHash<QString, QString> &extra = {});
    QProcess *rodarPrograma(const QStringList &partes, const QProcessEnvironment &e, Retorno r, int limiteMs, const QString &pasta = {});
    void rodarNoWindows(const QString &idItem, const Executor &ex, const QString &versaoProton, const QStringList &partes, Retorno r, const QString &pasta = {});
    void ocupar(int n) { m_ocupada = qMax(0, m_ocupada + n); emit mudou(); }
    void definirErro(const QString &e) { m_erro = e; emit mudou(); }
    void alterado();
    void gravarLista() const;
    void carregarLista();
    void umuId(const QString &loja, const QString &codigo);  // correções específicas do jogo, pelo banco do umu
    QString umuGuardado(const QString &codigo) const { return m_umu.value(codigo, "umu-default"); }
    QVariantMap paraMapa(const JogoLoja &j) const;

    QString m_id, m_nome, m_ferramenta, m_dados, m_usuario, m_erro;
    Rede *m_rede;
    QProcessEnvironment m_ambiente;
    QMap<QString, JogoLoja> m_jogos;
    QHash<QString, QString> m_umu;
    int m_ocupada = 0, m_revisao = 0;

private:
    QPointer<QProcess> m_passo;   // o que está rodando antes de o jogo abrir
    int m_preparo = 0;            // muda a cada abertura; respostas antigas são ignoradas
    QSet<QString> m_baixou;       // jogos cujos saves foram conferidos com a nuvem nesta sessão
    bool m_noPreparo = false;
private:
    bool m_sincroniza = true;
};
