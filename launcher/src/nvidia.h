#pragma once
#include <QString>
#include <QVariantMap>

// Placas NVIDIA: o driver delas não publica nada em /sys, só na biblioteca NVML, que vem com o driver.
// É carregada na hora, então o launcher não depende dela para abrir.
class Nvidia {
public:
    explicit Nvidia(const QString &biblioteca = "libnvidia-ml.so.1");
    ~Nvidia();
    bool pronta() const { return m_placa != nullptr; }
    QVariantMap leituras() const;    // gpuTemp, gpuMhz, gpuUso, gpuW, vramTotal, vramUsada
    QVariantMap ficha() const;       // nome, nucleos (CUDA), driver, clockMax
private:
    Nvidia(const Nvidia &) = delete;
    template <typename F> F funcao(const char *nome) const;
    void *m_lib = nullptr, *m_placa = nullptr;
};
