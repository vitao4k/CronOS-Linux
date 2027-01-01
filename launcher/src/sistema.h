#pragma once
#include <QObject>
#include <QTimer>

// Informações reais do computador mostradas nas barras superior e inferior.
class Sistema : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString nome READ nome CONSTANT)
    Q_PROPERTY(QString versao READ versao CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(bool console READ console CONSTANT)      // é a tela principal do sistema: ao fechar, vem o desktop
    Q_PROPERTY(bool primeiraVez READ primeiraVez CONSTANT)   // o launcher ainda não abriu desde que o PC ligou
    Q_PROPERTY(QString usuario READ usuario CONSTANT)
    Q_PROPERTY(int revisaoFoto READ revisaoFoto NOTIFY fotoMudou)
    Q_PROPERTY(QString disco READ disco NOTIFY mudou)
    Q_PROPERTY(QString rede READ rede NOTIFY mudou)          // wifi | cabo | ""
    Q_PROPERTY(bool bluetooth READ bluetooth NOTIFY mudou)
    Q_PROPERTY(QString hora READ hora NOTIFY horaMudou)
public:
    explicit Sistema(QObject *pai = nullptr);

    QString nome() const { return QStringLiteral(NOME_SISTEMA); }
    QString versao() const { return QStringLiteral(VERSAO_SISTEMA); }
    QString kernel() const;
    bool console() const { return qEnvironmentVariable("CRONOS_CONSOLE") == "1"; }
    bool primeiraVez() const { return m_primeiraVez; }
    void marcarAbertura(const QString &pasta, const QString &boot);      // pasta: some quando o PC desliga
    QString usuario() const;
    int revisaoFoto() const { return m_revisaoFoto; }
    // A escolhida no launcher ou, sem ela, a da conta do sistema. "" = nenhuma.
    Q_INVOKABLE QString foto() const;
    Q_INVOKABLE bool guardarFoto(const QString &arquivo);    // "" = volta à do sistema
    void definirDados(const QString &pasta) { m_dados = pasta; }
    QString disco() const { return m_disco; }
    QString rede() const { return m_rede; }
    bool bluetooth() const { return m_bluetooth; }
    QString hora() const { return m_hora; }

    // "há 2 horas", "ontem"...
    Q_INVOKABLE QString tempoRelativo(qint64 ms) const;
    Q_INVOKABLE QString duracao(int segundos) const;
    Q_INVOKABLE QString juntarComando(const QStringList &c) const;

signals:
    void mudou();
    void horaMudou();
    void fotoMudou();

private:
    bool m_primeiraVez = false;
    void atualizar();
    void atualizarHora();
    QString m_dados;
    int m_revisaoFoto = 0;
    QString m_disco, m_rede, m_hora;
    bool m_bluetooth = false;
    QTimer m_timer, m_relogio;
};
