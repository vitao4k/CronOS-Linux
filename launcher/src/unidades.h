#pragma once
#include <QObject>
#include <QVariantMap>
#include <array>

// Unidades (CUs) da GPU da BC-250. Quem mexe na placa é o dados/cu/cu.py, pelo serviço de ajustes;
// aqui só se lê o que está ligado, o que está salvo e o que já foi testado.
class Unidades : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ferramenta READ ferramenta NOTIFY mudou)       // o programa que liga as CUs está instalado
    Q_PROPERTY(bool peloKernel READ peloKernel NOTIFY mudou)       // o kernel já liga todas: nada a fazer aqui
    Q_PROPERTY(int salvas READ salvas NOTIFY mudou)                // ligadas ao iniciar o PC; 0 = as de fábrica
    Q_PROPERTY(int aprovadas READ aprovadas NOTIFY mudou)          // passaram no último teste; 0 = nenhum
    Q_PROPERTY(bool interrompido READ interrompido NOTIFY mudou)   // o PC travou no meio do teste
    Q_PROPERTY(QStringList ruins READ ruins NOTIFY mudou)          // nomes dos pares com defeito
    Q_PROPERTY(int maximo READ maximo NOTIFY mudou)                // sem os pares ruins
    Q_PROPERTY(int lidas READ lidas NOTIFY mudou)                  // lidas na placa desde que o PC ligou; 0 = ninguém leu ainda
    Q_PROPERTY(double ganho READ ganho NOTIFY mudou)               // velocidade medida no último teste: 1,62 = 62% mais rápida que com as 24; 0 = não medida
    Q_PROPERTY(bool rendeu READ rendeu NOTIFY mudou)               // e é o que se espera dessa quantidade
    Q_PROPERTY(bool podeKernel READ podeKernel NOTIFY mudou)       // este kernel sabe ligar as unidades junto com o driver
    Q_PROPERTY(bool salvoNoKernel READ salvoNoKernel NOTIFY mudou) // e é assim que elas estão salvas
    Q_PROPERTY(int noKernel READ noKernel NOTIFY mudou)            // quantas o kernel ligou desta vez; 0 = nenhuma a mais
    Q_PROPERTY(QVariantList divergencias READ divergencias NOTIFY mudou)   // salvo x valendo: [{ chave, salvo, real, motivo }]
public:
    using Mascaras = std::array<int, 4>;
    Unidades(const QString &pasta, const QString &raiz = {}, QObject *pai = nullptr);
    bool ferramenta() const { return m_ferramenta; }
    bool peloKernel() const { return m_kernel; }
    int salvas() const { return m_salvas; }
    int aprovadas() const { return m_aprovadas; }
    bool interrompido() const { return m_interrompido; }
    QStringList ruins() const;
    int maximo() const { return contar(montar(40, m_pares)); }
    int lidas() const { return m_lidas; }
    double ganho() const { return m_ganho; }
    // A mesma conta do cu.py.
    bool rendeu() const { return m_ganho <= 0 || m_ganho >= 1 + 0.35 * (m_aprovadas / 24.0 - 1); }
    bool podeKernel() const { return m_podeKernel; }
    bool salvoNoKernel() const { return m_doKernel > 0; }
    int noKernel() const { return m_noKernel; }
    QVariantList divergencias() const { return m_divergencias; }

    Q_INVOKABLE void atualizar();
    void definirSalvas(int n, int doKernel = 0) { m_nossas = n; m_doKernel = doKernel; }          // o que o serviço guardou, para saber se outro programa mudou
    static bool ligaComOPc(const QString &raiz, const QString &servico = "bc250-cu-live-manager.service");

    static int contar(const Mascaras &m);
    // Escolhe os pares para chegar à quantidade: um por fileira de cada vez, pulando os ruins.
    static Mascaras montar(int quantas, const QVariantMap &pares);

signals:
    void mudou();

private:
    void avisarControlCenter();
    QString m_pasta, m_raiz;
    QVariantMap m_pares;      // "0.1.4" -> bom | ruim
    bool m_ferramenta = false, m_kernel = false, m_interrompido = false;
    bool m_podeKernel = false;
    int m_salvas = 0, m_aprovadas = 0, m_lidas = 0, m_nossas = 0, m_doKernel = 0, m_noKernel = 0;
    double m_ganho = 0;
    QVariantList m_divergencias;
};
