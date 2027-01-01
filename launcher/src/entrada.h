#pragma once
#include <QObject>
#include <QPointer>
#include <QProcess>

class Loja;

// Janela de login da loja. É um programa separado (abrir-login + QtWebEngine do sistema), aberto só para
// entrar e fechado em seguida: a senha fica entre o usuário e a página oficial, nada é gravado, e o
// launcher recebe apenas o código de uso único que a loja entrega no fim.
class Entrada : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString loja READ loja NOTIFY mudou)      // "" = nenhuma janela aberta
    Q_PROPERTY(bool teclado READ teclado NOTIFY tecladoMudou)   // o teclado na tela está aberto dentro dela
public:
    Entrada(const QProcessEnvironment &ambiente, QObject *pai = nullptr);
    ~Entrada() override;

    QString loja() const { return m_loja ? m_nome : QString(); }
    Q_INVOKABLE void abrir(QObject *loja);               // Epic ou Gog
    Q_INVOKABLE void cancelar();
    bool teclado() const { return m_teclado; }
    void mandar(const QByteArray &botao) { if (m_processo) m_processo->write(botao + '\n'); }   // ver entrar.cpp
    void voltar() { if (m_processo) m_processo->write("voltar\n"); }   // botão B
    Q_INVOKABLE qint64 pid() const { return m_processo ? m_processo->processId() : 0; }
    static QString programa();                           // caminho do abrir-login, ou ""

signals:
    void mudou();
    void falhou(const QString &texto);
    void cancelou();
    void tecladoMudou();

private:
    void definirTeclado(bool t) { if (t == m_teclado) return; m_teclado = t; emit tecladoMudou(); }
    bool m_teclado = false;
    void ler();
    QProcessEnvironment m_ambiente;
    QPointer<Loja> m_loja;
    QPointer<QProcess> m_processo;
    QString m_nome;
    QByteArray m_resto, m_erros;
};
