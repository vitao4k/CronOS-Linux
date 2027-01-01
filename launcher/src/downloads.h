#pragma once
#include "loja.h"
#include <QElapsedTimer>
#include <QTimer>

// Fila de instalações e atualizações. Baixa um jogo por vez, continua de onde parou depois de
// fechar o launcher e faz uma pausa enquanto um jogo está aberto.
class Downloads : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList fila READ fila NOTIFY mudou)     // [{ chave, nome, tipo, estado, pct, falta, velocidade, baixado, erro }]
    Q_PROPERTY(bool ativo READ ativo NOTIFY mudou)
    Q_PROPERTY(int quantos READ quantos NOTIFY mudou)
    Q_PROPERTY(double pct READ pct NOTIFY mudou)
public:
    Downloads(const QString &estado, QObject *pai = nullptr);
    ~Downloads() override;

    void adicionarLoja(Loja *l) { m_lojas.insert(l->id(), l); }
    void iniciar();   // depois que as lojas foram registradas

    QVariantList fila() const;
    bool ativo() const;
    int quantos() const;
    double pct() const;
    // Downloads que outro programa faz (a Steam): só aparecem na lista, com "externo". Quem os controla é ele.
    void definirExternos(std::function<QVariantList()> f) { m_externos = std::move(f); }
    void externosMudaram() { if (!m_aviso.isActive()) m_aviso.start(); }

    // tipo: instalar | atualizar | reparar. Devolve o erro, ou "".
    Q_INVOKABLE QString adicionar(const QString &loja, const QString &id, const QString &tipo, const QString &base, const QString &plataforma, double tamanho);
    Q_INVOKABLE void pausar(const QString &chave);
    Q_INVOKABLE void retomar(const QString &chave);
    Q_INVOKABLE void cancelar(const QString &chave);         // apaga o que já baixou, se era uma instalação nova
    Q_INVOKABLE void subir(const QString &chave);            // passa para o começo da fila
    void definirBloqueio(std::function<QString(const QString &id)> f) { m_bloqueio = std::move(f); }
    void definirPausaNoJogo(bool sim) { m_pausaNoJogo = sim; }
    Q_INVOKABLE void definirPasta(const QString &pasta);     // onde instalar por padrão
    Q_INVOKABLE QVariantMap item(const QString &loja, const QString &id) const;
    Q_INVOKABLE QString pastaPadrao() const;                 // a última usada, ou ~/Jogos
    Q_INVOKABLE double livre(const QString &pasta) const;    // bytes livres no disco dessa pasta
    Q_INVOKABLE QVariantList lugares() const;                // [{ nome, pasta, livre }]: um por disco
    void jogoAberto(bool sim);

    struct Progresso { double pct = -1, velocidade = -1, baixado = -1; int falta = -1; };
    static Progresso lerProgresso(const QString &linhas);
    static QString traduzirErro(const QString &saida);

signals:
    void mudou();
    void terminou(const QString &nome, const QString &tipo, const QString &erro);

private:
    struct Tarefa {
        QString loja, id, nome, tipo, base, plataforma, estado = "fila", erro;  // fila | baixando | pausado | erro
        double pct = 0, velocidade = 0, baixado = 0, tamanho = 0;
        int falta = -1, tentativas = 0;
        QString pasta;          // onde o jogo está sendo gravado, quando a ferramenta informa
        QStringList antes;      // pastas que já existiam em "base": nunca são apagadas ao cancelar
        QString chave() const { return loja + '-' + id; }
    };
    void proximo();
    void parar();
    void acabou(int codigo);
    void ler();
    void gravar();
    void registrar(const QString &texto);
    int indice(const QString &chave) const;

    QHash<QString, Loja *> m_lojas;
    QList<Tarefa> m_fila;
    QString m_estado, m_base, m_fim;
    QProcess *m_processo = nullptr;
    QTimer m_aviso;
    bool m_jogo = false, m_parando = false, m_pausaNoJogo = true;
    QString m_apagar;           // chave de uma tarefa cancelada, à espera de o processo terminar
    std::function<void()> m_depois;
    std::function<QVariantList()> m_externos;
    std::function<QString(const QString &)> m_bloqueio;
};
