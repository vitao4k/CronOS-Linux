#pragma once
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>
#include <QVariantMap>

// Fala com o serviço de ajustes (dados/servico), que aplica como administrador o que as páginas de Desempenho pedem.
// O serviço é instalado uma vez, com a senha de administrador; depois atende sem senha, só com uma lista fechada de ajustes.
// A senha vai direto para o sudo e não é guardada nem anotada em lugar nenhum.
class Ajudante : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString estado READ estado NOTIFY mudou)              // ausente | antigo | pronto
    Q_PROPERTY(bool instalando READ instalando NOTIFY mudou)
    Q_PROPERTY(bool ocupado READ ocupado NOTIFY mudou)               // há um pedido em andamento
    Q_PROPERTY(QString op READ op NOTIFY mudou)
    Q_PROPERTY(bool mudandoSistema READ mudandoSistema NOTIFY mudou)   // instalando ou atualizando: não dá para interromper
    Q_PROPERTY(QString titulo READ titulo NOTIFY mudou)
    Q_PROPERTY(QVariantMap pergunta READ pergunta NOTIFY mudou)      // o teste passou e espera uma decisão; {} = nada
    Q_PROPERTY(QVariantMap erro READ erro NOTIFY mudou)              // { op, texto } do último que falhou, até a pessoa ver
    Q_PROPERTY(QVariantMap salvos READ salvos NOTIFY mudou)          // o que o serviço guardou: { swap, cpu, gpu, tabela, cus }
    Q_PROPERTY(QString texto READ texto NOTIFY andou)
    Q_PROPERTY(int pct READ pct NOTIFY andou)                        // -1 = não dá para saber
public:
    static constexpr int VERSAO = 11;
    Ajudante(const QString &pasta, const QProcessEnvironment &ambiente, const QString &raiz = {}, QObject *pai = nullptr);

    QString estado() const { return m_estado; }
    bool instalando() const { return m_instalador; }
    bool ocupado() const { return !m_op.isEmpty(); }
    QString op() const { return m_op; }
    QString titulo() const { return m_titulo; }
    QVariantMap pergunta() const { return m_pergunta; }
    QVariantMap erro() const { return m_erro; }
    QVariantMap salvos() const { return m_salvos; }
    QString texto() const { return m_texto; }
    int pct() const { return m_pct; }
    bool pronto() const { return m_estado != "ausente"; }
    bool mudandoSistema() const { return m_op == "instalar" || m_op == "atualizar" || m_op == "voltar"; }
    bool testando() const { return ocupado() && m_pergunta.isEmpty() && m_op.endsWith("-testar"); }

    Q_INVOKABLE void atualizar();
    // Devolve o motivo, se nem dá para começar. "calado" = sem aviso de que deu certo.
    Q_INVOKABLE QString pedir(const QVariantMap &pedido, const QString &titulo, bool calado = false);
    Q_INVOKABLE void responder(bool sim);
    Q_INVOKABLE void manterMinha();
    Q_INVOKABLE void cancelar();
    Q_INVOKABLE void limparErro();
    Q_INVOKABLE void instalar(const QString &senha);
    Q_INVOKABLE QString suspensoAgora();             // aviso, uma vez só, de que um clock salvo não foi aplicado ao ligar o PC
    Q_INVOKABLE bool dispensaSenha() const;          // o sudo deste PC já não pede senha
    Q_INVOKABLE QString comandoInstalar();           // para o Terminal, em sistemas em que o sudo pede outra coisa

signals:
    void mudou();
    void andou();
    void perguntou();
    void dados(const QString &op, const QVariantMap &d);   // a resposta de um pedido que só lê
    void terminou(const QString &op, bool ok, const QString &texto, bool calado);
    void instalou(bool ok, const QString &texto, bool senhaErrada);

private:
    bool copiar();
    void ler();
    void acabar(bool ok, const QString &texto);
    QStringList argumentosInstalar() const;
    QString sudo() const;
    QString m_pasta, m_raiz, m_estado = "ausente", m_op, m_titulo, m_texto;
    QProcessEnvironment m_ambiente;
    QVariantMap m_pergunta, m_erro, m_salvos, m_proximo;
    QLocalSocket m_conexao;
    QByteArray m_pedido;
    QProcess *m_instalador = nullptr;
    int m_pct = -1;
    bool m_calado = false;
};
