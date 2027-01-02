#pragma once
#include <QHash>
#include <QObject>
#include <memory>
#include "nvidia.h"
#include <QTimer>
#include <QVariantMap>

// O que o computador é e como ele está agora.
// leituras: temperaturas, clocks, uso, memória; nucleos: [{ uso, mhz }], um por núcleo da CPU (os dois
// processadores lógicos de cada núcleo somados); clockErrado: o driver está informando um clock impossível.
// Lê só /sys e /proc: funciona em qualquer PC e sem administrador.
class Hardware : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap leituras READ leituras NOTIFY mudou)
    // Só mede enquanto alguém está olhando (tela de desempenho) ou o overclock pede.
    Q_PROPERTY(bool observando READ observando WRITE observar NOTIFY observandoMudou)
    Q_PROPERTY(bool noJogo READ noJogo WRITE definirNoJogo NOTIFY observandoMudou)
    Q_PROPERTY(bool bc250 READ bc250 CONSTANT)
    Q_PROPERTY(QVariantList ficha READ ficha CONSTANT)
    // { nome, driver, bits, tipo, unidades, total (só na BC-250) } ou, em placas NVIDIA, { nome, driver, nucleos }
    Q_PROPERTY(QVariantMap gpu READ gpu NOTIFY gpuMudou)
public:
    ~Hardware() override;
    explicit Hardware(const QString &raiz = {}, QObject *pai = nullptr);   // raiz: outra pasta no lugar de "/", nos testes
    QVariantMap leituras() const { return m_leituras; }
    bool observando() const { return m_observando; }
    void observar(bool sim);
    // O medidor de desempenho está por cima do jogo.
    bool noJogo() const { return m_noJogo; }
    void definirNoJogo(bool sim);
    bool bc250() const { return m_bc250; }
    QVariantList ficha() const;
    QVariantMap gpu() const;
    // Unidades realmente ligadas na BC-250, ou 0. O driver só conta as de fábrica: quem desbloqueia as outras muda
    // a placa direto, e o driver não fica sabendo. O Control Center publica o que leu nela.
    int unidadesLiberadas() const;
    int temperaturaGpu() const;    // agora, em graus; -1 = sem sensor
    void medir();

signals:
    void gpuMudou();
    void mudou();
    void observandoMudou();

private:
    QByteArray ler(const QString &caminho) const;
    QByteArray lerCru(const QString &caminho) const;   // binário, sem tirar espaços
    double numero(const QString &caminho, double padrao = -1) const;
    void procurarSensores();
    void medirNucleos(QVariantMap &l);
    void medirGpu(QVariantMap &l);
    class Amostra;
    std::unique_ptr<Amostra> m_amostra;              // só na BC-250, e só enquanto alguém olha
    QString m_raiz, m_gpuHw, m_cpuHw, m_gpuPasta;
    QStringList m_ventoinhas;
    QVariantMap m_leituras;
    QTimer m_relogio;
    quint64 m_cpuTotal = 0, m_cpuParado = 0;
    QHash<int, QPair<quint64, quint64>> m_logicos;   // processador lógico -> total, parado
    mutable QVariantMap m_gpu;
    std::unique_ptr<Nvidia> m_nvidia;
    int m_liberadas = 0;
    bool m_bc250 = false, m_observando = false, m_noJogo = false;
    void ligarRelogio();
};
