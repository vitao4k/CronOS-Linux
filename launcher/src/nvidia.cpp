#include "nvidia.h"
#include <dlfcn.h>

template <typename F> F Nvidia::funcao(const char *nome) const { return m_lib ? reinterpret_cast<F>(::dlsym(m_lib, nome)) : nullptr; }

Nvidia::Nvidia(const QString &biblioteca)
{
    m_lib = ::dlopen(biblioteca.toLocal8Bit().constData(), RTLD_LAZY | RTLD_LOCAL);
    const auto iniciar = funcao<int (*)()>("nvmlInit_v2");
    const auto pegar = funcao<int (*)(unsigned, void **)>("nvmlDeviceGetHandleByIndex_v2");
    if (iniciar && pegar && iniciar() == 0 && pegar(0, &m_placa) != 0) m_placa = nullptr;
}

Nvidia::~Nvidia()
{
    if (const auto fim = m_placa ? funcao<int (*)()>("nvmlShutdown") : nullptr) fim();
    if (m_lib) ::dlclose(m_lib);
}

QVariantMap Nvidia::leituras() const
{
    QVariantMap l;
    if (!m_placa) return l;
    unsigned v = 0;
    if (const auto f = funcao<int (*)(void *, int, unsigned *)>("nvmlDeviceGetTemperature"); f && f(m_placa, 0, &v) == 0 && v < 150) l["gpuTemp"] = int(v);
    if (const auto f = funcao<int (*)(void *, int, unsigned *)>("nvmlDeviceGetClockInfo"); f && f(m_placa, 0, &v) == 0 && v < 10000) l["gpuMhz"] = int(v);
    struct { unsigned gpu, memoria; } uso{};
    if (const auto f = funcao<int (*)(void *, void *)>("nvmlDeviceGetUtilizationRates"); f && f(m_placa, &uso) == 0 && uso.gpu <= 100) l["gpuUso"] = int(uso.gpu);
    if (const auto f = funcao<int (*)(void *, unsigned *)>("nvmlDeviceGetPowerUsage"); f && f(m_placa, &v) == 0 && v > 0) l["gpuW"] = qRound(v / 1000.0);
    struct { unsigned long long total, livre, usada; } m{};
    if (const auto f = funcao<int (*)(void *, void *)>("nvmlDeviceGetMemoryInfo"); f && f(m_placa, &m) == 0 && m.total) { l["vramTotal"] = double(m.total); l["vramUsada"] = double(m.usada); }
    return l;
}

QVariantMap Nvidia::ficha() const
{
    QVariantMap r;
    if (!m_placa) return r;
    char t[96] = {};
    unsigned v = 0;
    if (const auto f = funcao<int (*)(void *, char *, unsigned)>("nvmlDeviceGetName"); f && f(m_placa, t, sizeof t) == 0) r["nome"] = QString::fromUtf8(t);
    if (const auto f = funcao<int (*)(void *, unsigned *)>("nvmlDeviceGetNumGpuCores"); f && f(m_placa, &v) == 0 && v) r["nucleos"] = int(v);
    if (const auto f = funcao<int (*)(void *, int, unsigned *)>("nvmlDeviceGetMaxClockInfo"); f && f(m_placa, 0, &v) == 0 && v < 10000) r["clockMax"] = int(v);
    if (const auto f = funcao<int (*)(char *, unsigned)>("nvmlSystemGetDriverVersion"); f && f(t, sizeof t) == 0) r["driver"] = "NVIDIA " + QString::fromUtf8(t);
    return r;
}
