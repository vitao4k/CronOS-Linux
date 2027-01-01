#pragma once
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>

class QThread;

// Espaço em disco: o que ocupa, quais discos existem, mudança de jogos entre eles e limpeza de cache.
// A medição e as cópias acontecem em outra linha de execução, com prioridade baixa.
class Armazenamento : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap resumo READ resumo NOTIFY mudou)     // { total, livre, jogos, proton, sistema, outros } em bytes
    Q_PROPERTY(QVariantList discos READ discos NOTIFY mudou)    // [{ nome, tipo, detalhe, formato, montado, total, livre, externo, bloco, aviso }]
    Q_PROPERTY(QVariantList jogos READ jogos NOTIFY mudou)      // [{ id, nome, pasta, origem, bytes, disco }], do maior para o menor
    Q_PROPERTY(QVariantList limpezas READ limpezas NOTIFY mudou)  // [{ id, bytes }]
    Q_PROPERTY(bool medindo READ medindo NOTIFY mudou)
    Q_PROPERTY(bool limpando READ limpando NOTIFY mudou)
    Q_PROPERTY(QVariantMap mudanca READ mudanca NOTIFY mudancaMudou)  // { nome, id, feito, total, fase } ou {}
public:
    struct Jogo { QString id, nome, pasta, origem; };
    struct Fontes {
        QList<Jogo> jogos;
        QStringList proton;      // pastas do Proton e dos "Windows" dos jogos
        QStringList steamapps;   // uma por biblioteca da Steam
        QString imagens;         // capas baixadas pelo launcher
    };
    // Registra a pasta nova na loja. pronto("") = deu certo.
    using Registro = std::function<void(const Jogo &, const QString &nova, std::function<void(const QString &)> pronto)>;

    Armazenamento(const QString &casa, const QString &estado, QObject *pai = nullptr);
    ~Armazenamento() override;
    void definirFontes(std::function<Fontes()> f) { m_fontes = std::move(f); }
    void definirRegistro(Registro r) { m_registro = std::move(r); }
    void definirImpedimento(std::function<QString(const QString &id)> f) { m_impedimento = std::move(f); }   // por que não mover agora

    QVariantMap resumo() const { return m_resumo; }
    QVariantList discos() const { return m_discos; }
    QVariantList jogos() const { return m_jogos; }
    QVariantList limpezas() const { return m_limpezas; }
    bool medindo() const { return m_medindo; }
    bool limpando() const { return m_limpando; }
    QVariantMap mudanca() const { return m_mudanca; }
    QString movendo() const { return m_mudanca["id"].toString(); }

    Q_INVOKABLE void atualizar(bool medir = true);
    Q_INVOKABLE void limpar(const QStringList &ids);
    Q_INVOKABLE QString mover(const QString &id, const QString &base);   // devolve o erro, ou ""
    Q_INVOKABLE void cancelarMudanca();
    Q_INVOKABLE void montar(const QString &bloco);
    Q_INVOKABLE void ejetar(const QString &bloco);
    // Pouco espaço livre: apaga só o que não faz falta (ids automáticos). Devolve se começou.
    bool conferir(double minimo);

    static double tamanho(const QString &pasta, const QSet<QString> &fora = {}, const std::atomic_bool *parar = nullptr);
    static QString copiar(const QString &de, const QString &para, const std::function<bool(double)> &andou);   // erro, ou ""
    static QVariantMap fisico(const QString &sys, const QString &dispositivo);   // tipo, modelo, ligação do disco
    static QHash<QString, QStringList> pastasDeCache(const QString &casa, const Fontes &f);

signals:
    void mudou();
    void mudancaMudou();
    void avisou(const QString &texto, bool erro);

private:
    struct Volume { QString dispositivo, raiz, formato, nome; double total = 0, livre = 0; bool sistema = false, casa = false; };
    QList<Volume> volumes() const;
    void lerDiscos();
    void lerExternos();
    void fazer(std::function<void()> trabalho, std::function<void()> depois);
    void chamarDisco(const QString &caminho, const QString &interface, const QString &metodo, std::function<void(const QString &erro, const QString &texto)> pronto);

    QString m_casa, m_arquivoMudanca;
    std::function<Fontes()> m_fontes;
    Registro m_registro;
    std::function<QString(const QString &)> m_impedimento;
    QVariantMap m_resumo, m_mudanca;
    QVariantList m_discos, m_jogos, m_limpezas, m_soltos;
    QHash<QString, QString> m_objetos, m_unidades;    // /dev/x -> objetos do UDisks
    QSet<QThread *> m_linhas;
    std::shared_ptr<std::atomic_bool> m_parar = std::make_shared<std::atomic_bool>(false), m_cancelar;
    qint64 m_ultimaLimpeza = 0;
    bool m_medindo = false, m_limpando = false;
};
