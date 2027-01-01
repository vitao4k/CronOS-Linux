#pragma once
#include <QDBusConnection>
#include <QDBusVirtualObject>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>

// Conversa com o KWin, o gerenciador de janelas do KDE. No Wayland, programas nativos não aparecem para o X11:
// só o KWin sabe qual está na frente. Ele roda pequenos scripts, que respondem por D-Bus.
class Kwin : public QObject {
    Q_OBJECT
public:
    struct Janela { qint64 pid = 0; QString id, classe, arquivo, titulo; bool normal = false; bool operator==(const Janela &) const = default; };
    explicit Kwin(QObject *pai = nullptr);
    ~Kwin() override;

    // cheias: títulos das nossas janelas que cobrem a tela, a principal primeiro.
    bool iniciar(const QStringList &cheias = {});      // falso: não é KDE, ou ele não aceita scripts
    bool pronto() const { return m_pronto; }
    const Janela &frente() const { return m_frente; }

    void emJanela(const QString &id, double fracao);            // tira de tela cheia e centraliza
    void trazer(const QList<qint64> &pids, const QStringList &classes);
    void minimizar(const QList<qint64> &pids, const QStringList &classes = {});
    void soltar(const QList<qint64> &pids);                     // jogo: não fica preso por cima do launcher
    // As janelas deste programa estão todas minimizadas?
    bool minimizada(const QList<qint64> &pids, const QStringList &classes) const;
    void fechar(const QStringList &classes, qint64 menosPid);   // classes vazias: todas as janelas normais, menos as deste processo
    void fecharDe(const QList<qint64> &pids, const QStringList &classes);
    void fecharOutras(const QStringList &classes, const QList<qint64> &pids);    // todas as normais, menos estas
    bool tem(const QList<qint64> &pids, const QStringList &classes) const;
    QList<qint64> donosDe(const QStringList &classes) const;
    void mouseSemAceleracao(const QString &nome);

    // Trata as mensagens do script (e é usado nos testes).
    void receber(const QString &membro, const QVariantList &a);

signals:
    void mudou();
    void minimizadasMudaram();

private:
    struct Porta;
    void rodar(const QString &codigo, const QString &nome);
    static QString texto(const QString &t);
    QDBusConnection m_barramento;
    Porta *m_porta = nullptr;
    Janela m_frente;
    struct Estado { qint64 pid = 0; QString classe, arquivo; bool minimizada = false; };
    static bool combina(const Estado &e, const QStringList &classes);
    QHash<QString, Estado> m_janelas;
    QSet<QString> m_presos;                 // janelas que nós pusemos por cima
    QString m_ponte;
    QStringList m_cheias;
    int m_vez = 0;
    bool m_pronto = false;
};
