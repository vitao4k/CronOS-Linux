#pragma once
#include "atalhos.h"
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

class Biblioteca;
class Executor;
class Steam;

// Aplicativos do sistema e os adicionados pelo usuário. Diferente dos jogos, vários podem
// ficar abertos ao mesmo tempo, junto com o launcher e com um jogo.
class Aplicativos : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revisao READ revisao NOTIFY mudou)
    Q_PROPERTY(QVariantList abertos READ abertos NOTIFY abertosMudou)
public:
    Aplicativos(Biblioteca *biblioteca, Executor *executor, Steam *steam, const QString &estado, QObject *pai = nullptr);

    int revisao() const { return m_revisao; }
    QVariantList abertos() const;

    Q_INVOKABLE QVariantList lista(const QString &busca) const;
    Q_INVOKABLE int total() const { return int(lista({}).size()); }
    Q_INVOKABLE QString abrir(const QVariantMap &app);   // devolve o erro, ou ""
    Q_INVOKABLE void mandar(const QVariantMap &app);     // passa os argumentos ao programa que já está aberto
    Q_INVOKABLE QString abrirEndereco(const QVariantMap &navegador, const QString &url);
    Q_INVOKABLE void fechar(const QString &id);
    Q_INVOKABLE bool aberto(const QString &id) const;
    Q_INVOKABLE QVariantList pids(const QString &id) const;
    // Aplicativo dono deste processo, ou vazio.
    Q_INVOKABLE QVariantMap dono(qint64 pid) const;
    // O mesmo, aceitando também o nome da janela.
    Q_INVOKABLE QVariantMap donoDaJanela(qint64 pid, const QStringList &classes) const;
    Q_INVOKABLE QVariantMap maisNovo() const;            // o que foi aberto por último, dos que ainda rodam
    Q_INVOKABLE void fecharTudo();
    Q_INVOKABLE bool fixar(const QString &id);           // liga ou desliga "no começo da lista"
    // Controle como mouse: ligado por padrão, menos nos que já entendem controle (categoria Jogos).
    Q_INVOKABLE bool usaMouse(const QVariantMap &app) const;
    Q_INVOKABLE void trocarMouse(const QVariantMap &app);
    void atualizar();

signals:
    void mudou();
    void abertosMudou();
    void falhou(const QVariantMap &app);

private:
    struct Sessao { QVariantMap app; QByteArray marca; qint64 inicio = 0; int codigo = 0; int vazio = 0; bool soltou = false; qint64 fechandoEm = 0; };
    void verificar();
    void gravar() const;
    void carregar();
    QVariantMap paraMapa(const Atalhos::Atalho &a) const;

    Biblioteca *m_biblioteca;
    Executor *m_executor;
    Steam *m_steam;
    QString m_estado;
    QList<Atalhos::Atalho> m_atalhos;
    QHash<QString, Sessao> m_abertos;
    QHash<QString, QVariantMap> m_entregues;     // abertos por aqui, mas que continuaram em outro processo
    QStringList m_fixos, m_mouseTrocado;
    QFileSystemWatcher m_vigia;
    QTimer m_espera, m_checagem;
    int m_revisao = 0;
};
