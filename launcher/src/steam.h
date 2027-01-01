#pragma once
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

struct JogoSteam {
    quint32 appid = 0;
    QString nome, capa, heroi, pasta;
    bool proton = false;
    qint64 ultimoUso = 0;  // ms
    int minutos = 0;
    bool atualizar = false;     // a Steam marcou que falta uma atualização
    bool operator==(const JogoSteam &) const = default;
};

// Lê a biblioteca da Steam direto dos arquivos dela. Só leitura: nada é alterado.
class Steam : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool instalada READ instalada NOTIFY mudou)
    Q_PROPERTY(bool aberta READ aberta NOTIFY abertaMudou)
public:
    explicit Steam(const QString &casa, QObject *pai = nullptr);

    bool instalada() const { return !m_comando.isEmpty(); }
    bool aberta() const { return m_aberta; }
    qint64 pid() const { return m_pid; }
    const QList<JogoSteam> &jogos() const { return m_jogos; }
    QStringList comando() const { return m_comando; }   // "steam" ou "flatpak run ..."
    QString raiz() const { return m_raiz; }
    QString conta() const { return m_conta; }           // pasta em userdata, da conta usada por último
    QString usuario() const { return m_usuario; }
    const QHash<quint32, int> &baixando() const { return m_baixando; }   // jogo -> %
    bool baixandoAgora() const { return m_andando; }    // de verdade: parado, na fila ou só com atualização pendente não conta
    QStringList bibliotecas() const { return m_bibliotecas; }  // pastas steamapps/common

    Q_INVOKABLE void atualizar();
    void verificarAberta();
    // Andamento dos downloads da Steam. Ela só anota os bytes de vez em quando; entre uma anotação e outra, o andamento é
    // estimado pelo que ela grava no disco.
    struct Baixa { quint32 appid = 0; QString nome, estado; bool novo = true; double pct = 0, total = 0, velocidade = 0; int falta = -1; };   // estado: baixando | pausado | fila
    QList<Baixa> downloads() const;
    void definirRaizProc(const QString &p) { m_proc = p; }        // para os testes
    void definirPid(qint64 p) { m_pid = p; m_aberta = p > 0; }    // idem
    void medirDownloads();
    void definirComando(const QStringList &c) { m_comando = c; }  // para os testes

signals:
    void mudou();
    void abertaMudou();
    void baixandoMudou();
    void medidasMudaram();      // velocidade e tempo: a cada poucos segundos
    void baixou(const QString &nome, bool novo);      // um download terminou

private:
    void achar();
    // Um arquivo que não mudou (data e tamanho) não é lido de novo: a Steam mexe nesta pasta o tempo todo.
    struct Lido { qint64 quando = 0, tamanho = -1; QVariantMap dados; };
    const QVariantMap &lerApp(const QString &arquivo);
    static bool andando(const QVariantMap &app);
    QHash<QString, Lido> m_lidos;
    QHash<QString, QPair<qint64, qint64>> m_vistos;
    bool mudouArquivo(const QString &arquivo);
    QHash<quint32, QPair<qint64, int>> m_uso;
    QHash<quint32, QPair<QString, QString>> m_artes;
    QString m_grade, m_assinatura;
    bool m_andando = false;
    void lerUso();
    double medir(quint32 id, const QVariantMap &app);

    QString m_casa, m_raiz;
    QString m_conta, m_usuario;
    QHash<quint32, int> m_baixando;
    QHash<quint32, QString> m_manifestos;   // dos que estão baixando
    struct Medida {
        Baixa b;
        double anotado = -1, base = 0, total = 0;        // % que a Steam anotou, e de onde a estimativa parte
        qint64 gravado = -1, disco = -1, ultimo = -1;    // bytes gravados por ela na última anotação, e o tamanho da pasta
        bool reservado = false;                          // ela reservou o espaço todo antes: o tamanho da pasta não diz nada
        QList<QPair<qint64, double>> historia;           // (ms, %), para a velocidade
    };
    QHash<quint32, Medida> m_medidas;
    QHash<QString, qint64> m_folga;                      // pastas demoradas de medir: quando medir de novo
    QString m_proc = "/proc";
    QStringList m_comando, m_bibliotecas;
    QList<JogoSteam> m_jogos;
    QFileSystemWatcher m_vigia;
    QTimer m_espera, m_checagem, m_progresso;
    bool m_aberta = false;
    qint64 m_pid = 0;
};
