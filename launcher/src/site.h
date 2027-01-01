#pragma once
#include <QObject>
#include <QPointer>
#include <QProcess>

// Páginas da internet abertas pelo launcher, em uma janela só delas. Usa o mesmo programa da janela de login
// (abrir-login + QtWebEngine do sistema). Fechar encerra tudo: não sobra navegador em segundo plano.
class Loja;

class Site : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool aberto READ aberto NOTIFY mudou)
    Q_PROPERTY(bool teclado READ teclado NOTIFY tecladoMudou)
public:
    Site(const QProcessEnvironment &ambiente, const QString &dados, QObject *pai = nullptr);
    ~Site() override;

    bool aberto() const { return m_processo; }
    // lembrar: guarda os logins dos sites em uma pasta privada. Senão, tudo se apaga ao fechar.
    // Páginas da Epic e da GOG usam a sessão da conta conectada no launcher, seja qual for a escolha.
    Q_INVOKABLE void abrir(const QString &url, bool lembrar);
    void adicionarLoja(Loja *l) { m_lojas << l; }
    Q_INVOKABLE void fechar();
    bool teclado() const { return m_teclado; }
    void mandar(const QByteArray &botao) { if (m_processo) m_processo->write(botao + '\n'); }   // ver entrar.cpp
    Q_INVOKABLE bool temDados() const;
    Q_INVOKABLE bool apagarDados();

signals:
    void mudou();
    void fechou();
    void semNavegador(const QString &url);     // falta o QtWebEngine: resta o navegador comum
    void falhou(const QString &texto);
    void tecladoMudou();

private:
    void definirTeclado(bool t) { if (t == m_teclado) return; m_teclado = t; emit tecladoMudou(); }
    bool m_teclado = false;
    QProcessEnvironment m_ambiente;
    QString m_pasta;
    QList<Loja *> m_lojas;
    QByteArray m_fim;
    QPointer<QProcess> m_processo;
};
