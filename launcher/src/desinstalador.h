#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>

class QThread;

// Apaga do disco um jogo que a pessoa adicionou pelo executável. A pasta raiz é achada sem perguntar, e só vale quando há certeza:
// na dúvida, o motivo é dito e nada é apagado. Apagar a pasta errada não tem volta; sobrar um jogo no disco, tem.
class Desinstalador : public QObject {
    Q_OBJECT
    // { id, nome, pode, motivo, pasta, soArquivo, bytes (-1 = medindo), apagando }
    Q_PROPERTY(QVariantMap atual READ atual NOTIFY mudou)
public:
    struct Lugar {
        QString casa;
        QStringList comuns;       // Downloads, Documentos, Imagens...: nunca são a pasta de um jogo
        QStringList montagens;    // onde cada disco está montado
        QStringList proibidas;    // dados do launcher, Steam, pastas dos jogos das lojas: cada um tem o seu jeito de remover
        QStringList outros;       // arquivos dos outros itens da biblioteca
    };
    struct Achado { QString pasta, motivo; bool soArquivo = false; bool certo() const { return motivo.isEmpty() && !pasta.isEmpty(); } };
    struct Pedido { QString id, nome, arquivo, argumentos; };

    explicit Desinstalador(QObject *pai = nullptr) : QObject(pai) {}
    ~Desinstalador() override;
    void definirLugar(std::function<Lugar()> f) { m_lugar = std::move(f); }
    void definirPedido(std::function<Pedido(const QString &)> f) { m_pedido = std::move(f); }
    void definirImpedimento(std::function<QString(const QString &)> f) { m_impedimento = std::move(f); }

    QVariantMap atual() const { return m_atual; }
    Q_INVOKABLE QVariantMap verificar(const QString &id);
    // pasta: a que a pessoa viu e confirmou. Tudo é conferido de novo antes de apagar.
    Q_INVOKABLE void apagar(const QString &id, const QString &pasta);
    Q_INVOKABLE void largar();     // a pessoa desistiu: para de medir

    static Achado procurar(const QString &arquivo, const QString &argumentos, const Lugar &l);
    static QStringList montagensDe(const QByteArray &mountinfo);
    static QString apagarTudo(const QString &pasta);      // o primeiro erro, ou ""

signals:
    void mudou();
    void terminou(const QString &id, const QString &nome, bool ok, const QString &texto, double bytes);

private:
    void esperar();
    std::function<Lugar()> m_lugar;
    std::function<Pedido(const QString &)> m_pedido;
    std::function<QString(const QString &)> m_impedimento;
    QVariantMap m_atual;
    QThread *m_medindo = nullptr, *m_apagando = nullptr;
    std::shared_ptr<std::atomic_bool> m_parar;
};
