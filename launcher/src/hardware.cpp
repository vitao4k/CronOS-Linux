#include "hardware.h"
#include "unidades.h"
#include <QDir>
#include <QDateTime>
#include <QStandardPaths>
#include <QFile>
#include <QRegularExpression>
#include <QLocale>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSysInfo>
#include <drm/amdgpu_drm.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <unistd.h>

// Quanto a GPU trabalhou no último segundo. O gpu_busy_percent e o governador olham só um pedaço dele: se cai entre dois
// quadros, aparece 0%; em cima de um, 100%. Aqui a placa é consultada 200 vezes por segundo, o segundo inteiro: o registro
// GRBM_STATUS diz se ela está ocupada naquele instante. É o mesmo que o governador lê, e não precisa de administrador.
class Hardware::Amostra {
public:
    explicit Amostra(const QString &clock) : m_clock(QFile::encodeName(clock)), m_linha([this] { rodar(); }) {}
    ~Amostra() { m_parar = true; m_linha.join(); }
    // Desde a última vez que alguém perguntou. Negativo = não deu para medir.
    int uso() { const quint64 x = m_conta.exchange(0); const quint32 n = quint32(x), sim = quint32(x >> 32); return n < 20 ? -1 : int((quint64(sim) * 200 + n) / (2 * n)); }
    int mhz() { const quint64 x = m_mhz.exchange(0); return quint32(x) ? int((x >> 32) / quint32(x)) : -1; }
private:
    static int abrir()
    {
        for (const QString &n : QDir("/dev/dri").entryList({"renderD*"}, QDir::System)) {
            const int fd = ::open(QFile::encodeName("/dev/dri/" + n).constData(), O_RDWR | O_CLOEXEC);
            quint32 v;
            if (fd >= 0 && ocupada(fd, v)) return fd;
            if (fd >= 0) ::close(fd);
        }
        return -1;
    }
    static bool ocupada(int fd, quint32 &v)
    {
        drm_amdgpu_info p{};
        p.return_pointer = quint64(reinterpret_cast<quintptr>(&v));
        p.return_size = sizeof v;
        p.query = AMDGPU_INFO_READ_MMR_REG;
        p.read_mmr_reg.dword_offset = 0x2004;            // mmGRBM_STATUS
        p.read_mmr_reg.count = 1;
        p.read_mmr_reg.instance = 0xffffffff;
        return ::ioctl(fd, DRM_IOCTL_AMDGPU_INFO, &p) == 0;
    }
    void rodar()
    {
        const int fd = abrir();
        for (int n = 0; !m_parar; ++n) {
            if (quint32 v; fd >= 0 && ocupada(fd, v)) m_conta += (quint64(v >> 31) << 32) | 1;
            // Abre de novo a cada vez: o governador põe o arquivo corrigido por cima do original quando liga.
            if (const int f = n % 40 ? -1 : ::open(m_clock.constData(), O_RDONLY | O_CLOEXEC); f >= 0) {
                char t[24] = {};
                if (::read(f, t, sizeof t - 1) > 0) if (const qlonglong hz = std::strtoll(t, nullptr, 10) / 1000000; hz >= 100 && hz <= 2450) m_mhz += (quint64(hz) << 32) | 1;
                ::close(f);
            }
            std::this_thread::sleep_for(std::chrono::microseconds(5000));
        }
        if (fd >= 0) ::close(fd);
    }
    QByteArray m_clock;
    std::atomic_bool m_parar = false;
    std::atomic<quint64> m_conta = 0, m_mhz = 0;         // soma nos 32 bits de cima, quantidade nos de baixo
    std::thread m_linha;                                  // por último: começa com o resto já pronto
};

Hardware::~Hardware() = default;

Hardware::Hardware(const QString &raiz, QObject *pai) : QObject(pai), m_raiz(raiz)
{
    procurarSensores();
    m_relogio.setInterval(1000);
    connect(&m_relogio, &QTimer::timeout, this, &Hardware::medir);
}

QByteArray Hardware::ler(const QString &caminho) const
{
    QFile f(m_raiz + caminho);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

QByteArray Hardware::lerCru(const QString &caminho) const
{
    QFile f(m_raiz + caminho);
    return f.open(QIODevice::ReadOnly) ? f.read(4096) : QByteArray();
}

double Hardware::numero(const QString &caminho, double padrao) const
{
    bool ok;
    const double v = ler(caminho).toDouble(&ok);
    return ok ? v : padrao;
}

void Hardware::procurarSensores()
{
    for (const QString &d : QDir(m_raiz + "/sys/class/hwmon").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString p = "/sys/class/hwmon/" + d;
        const QByteArray nome = ler(p + "/name");
        if (nome == "amdgpu" && m_gpuHw.isEmpty()) m_gpuHw = p;
        else if ((nome == "k10temp" || nome == "zenpower" || nome == "coretemp") && m_cpuHw.isEmpty()) m_cpuHw = p;
        for (const QString &v : QDir(m_raiz + p).entryList({"fan*_input"}, QDir::Files | QDir::System, QDir::Name)) m_ventoinhas << p + '/' + v;
    }
    for (const QString &d : QDir(m_raiz + "/sys/class/drm").entryList({"card*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString p = "/sys/class/drm/" + d + "/device";
        if (d.contains('-') || ler(p + "/vendor").isEmpty()) continue;
        if (m_gpuPasta.isEmpty() || ler(p + "/vendor") == "0x1002") m_gpuPasta = p;
    }
    // 1002:13fe é a GPU da BC-250 (Cyan Skillfish).
    m_bc250 = ler(m_gpuPasta + "/vendor") == "0x1002" && ler(m_gpuPasta + "/device") == "0x13fe";
    if (const QByteArray v = ler(m_gpuPasta + "/vendor"); v == "0x10de" || v.isEmpty())
        m_nvidia = std::make_unique<Nvidia>(m_raiz.isEmpty() ? QString("libnvidia-ml.so.1") : m_raiz + "/libnvidia-ml.so.1");
    m_liberadas = unidadesLiberadas();
}

void Hardware::observar(bool sim)
{
    if (sim == m_observando) return;
    m_observando = sim;
    ligarRelogio();
    emit observandoMudou();
}

void Hardware::definirNoJogo(bool sim)
{
    if (sim == m_noJogo) return;
    m_noJogo = sim;
    ligarRelogio();
    emit observandoMudou();
}

void Hardware::ligarRelogio()
{
    const bool quer = m_observando || m_noJogo;
    if (quer == m_relogio.isActive()) return;
    if (quer) {
        m_cpuTotal = 0;
        m_logicos.clear();
        medir();
        m_relogio.start();
        if (m_bc250 && m_raiz.isEmpty()) m_amostra = std::make_unique<Amostra>(m_gpuHw + "/freq1_input");
    } else { m_relogio.stop(); m_amostra.reset(); }
}

int Hardware::temperaturaGpu() const
{
    const double t = m_gpuHw.isEmpty() ? -1 : numero(m_gpuHw + "/temp1_input");
    return t > 0 ? qRound(t / 1000) : -1;
}

// Com os 8 núcleos ligados, a tabela de medidas da BC-250 muda de lugar e o driver lê o campo errado: o clock da GPU
// aparece como 2 MHz ou 5600 MHz. O governador sabe medir direto na placa e corrigir o arquivo (opção fix-freq).
void Hardware::medirGpu(QVariantMap &l)
{
    const QByteArray montagens = m_bc250 ? ler("/proc/self/mountinfo") : QByteArray();
    const double f = numero(m_gpuHw + "/freq1_input") / 1e6;
    double w = numero(m_gpuHw + "/power1_average");
    if (w < 0) w = numero(m_gpuHw + "/power1_input");
    if (!m_bc250) {
        if (f > 0) l["gpuMhz"] = qRound(f);
        if (w > 0) l["gpuW"] = qRound(w / 1e6);
        return;
    }
    static const QRegularExpression ativo("(\\d+)\\s*Mhz\\s*\\*", QRegularExpression::CaseInsensitiveOption);
    const int sclk = ativo.match(QString::fromLatin1(ler(m_gpuPasta + "/pp_dpm_sclk"))).captured(1).toInt();
    const bool corrigido = montagens.contains("patched_freq_metrics"), deslocada = sclk > 2450;
    if (f >= 100 && f <= 2450 && (corrigido || !deslocada)) l["gpuMhz"] = qRound(f);
    else l["clockErrado"] = true;
    // A média do último segundo: o governador muda a frequência várias vezes nesse tempo.
    if (const int media = m_amostra ? m_amostra->mhz() : -1; media > 0 && l.contains("gpuMhz")) l["gpuMhz"] = media;
    l["clockCorrigido"] = corrigido;
    if (w >= 3e6 && w <= 400e6 && !deslocada) l["gpuW"] = qRound(w / 1e6);
    // O mesmo com o uso: o governador escreve o valor certo no gpu_metrics, em centésimos de %.
    if (const int uso = m_amostra ? m_amostra->uso() : -1; uso >= 0) l["gpuUso"] = uso;
    else if (montagens.contains("patched_gpu_metrics"))
        if (const QByteArray g = lerCru(m_gpuPasta + "/gpu_metrics"); g.size() > 29) {
            const int uso = quint8(g[28]) | quint8(g[29]) << 8;
            if (uso <= 10000) l["gpuUso"] = qRound(uso / 100.0);
        }
}

void Hardware::medirNucleos(QVariantMap &l)
{
    // O clock medido de verdade está no /proc/cpuinfo; o scaling_cur_freq às vezes só repete o pedido.
    QHash<int, double> mhz;
    int qual = -1;
    for (const QByteArray &x : ler("/proc/cpuinfo").split('\n')) {
        if (x.startsWith("processor")) qual = x.mid(x.indexOf(':') + 1).trimmed().toInt();
        else if (x.startsWith("cpu MHz") && qual >= 0) mhz[qual] = x.mid(x.indexOf(':') + 1).trimmed().toDouble();
    }
    struct Nucleo { double mhz = 0, uso = 0; int quantos = 0; };
    QMap<int, Nucleo> n;
    double soma = 0, pesos = 0, media = 0, ocupado = -1;
    int threads = 0;
    for (const QByteArray &x : ler("/proc/stat").split('\n')) {
        if (!x.startsWith("cpu") || x.size() < 4 || x[3] < '0' || x[3] > '9') continue;
        const QList<QByteArray> c = x.simplified().split(' ');
        if (c.size() < 6) continue;
        const int i = c[0].mid(3).toInt();
        const QString p = "/sys/devices/system/cpu/cpu" + QString::number(i);
        quint64 total = 0;
        for (int k = 1; k < std::min<int>(c.size(), 9); ++k) total += c[k].toULongLong();
        const quint64 parado = c[4].toULongLong() + c[5].toULongLong();
        if (!mhz.contains(i)) mhz[i] = numero(p + "/cpufreq/scaling_cur_freq", 0) / 1000;
        const int pacote = int(numero(p + "/topology/physical_package_id", 0)), nucleo = int(numero(p + "/topology/core_id", i));
        Nucleo &q = n[pacote * 1000 + nucleo];
        q.mhz = std::max(q.mhz, mhz[i]);
        const auto antes = m_logicos.value(i);
        if (antes.first && total > antes.first) {
            const double uso = std::clamp(100.0 * (1 - double(parado - antes.second) / double(total - antes.first)), 0.0, 100.0);
            q.uso += uso;
            ocupado = std::max(ocupado, uso);
            // Quem está trabalhando pesa mais: um núcleo parado, em clock baixo, não puxa a média para baixo.
            soma += mhz[i] * uso;
            pesos += uso;
        }
        media += mhz[i];
        ++q.quantos;
        ++threads;
        m_logicos[i] = {total, parado};
    }
    QVariantList v;
    for (const Nucleo &q : std::as_const(n)) v << QVariantMap{{"mhz", qRound(q.mhz)}, {"uso", std::clamp(qRound(q.uso / q.quantos), 0, 100)}};
    l["nucleos"] = v;
    l["threads"] = threads;
    if (const double m = pesos > 1 ? soma / pesos : threads ? media / threads : 0; m > 0) l["cpuMhz"] = qRound(m);
    if (ocupado >= 0) l["cpuPico"] = qRound(ocupado);     // a thread mais ocupada: perto de 100, é ela que segura o jogo
}

void Hardware::medir()
{
    QVariantMap l;
    auto por = [&](const char *chave, double v) { if (v >= 0) l[chave] = v; };
    if (m_nvidia && m_nvidia->pronta()) l = m_nvidia->leituras();
    if (const int t = temperaturaGpu(); t > 0) l["gpuTemp"] = t;
    // Desbloquear ou bloquear unidades com o launcher aberto também aparece.
    if (const int u = unidadesLiberadas(); u != m_liberadas) { m_liberadas = u; m_gpu.clear(); emit gpuMudou(); }
    if (!m_gpuHw.isEmpty()) {
        medirGpu(l);
    }
    if (!m_gpuPasta.isEmpty()) {
        // Alguns kernels informam 655% na BC-250: valor impossível não é mostrado.
        if (const double u = numero(m_gpuPasta + "/gpu_busy_percent"); u >= 0 && u <= 100 && !l.contains("gpuUso")) l["gpuUso"] = u;
        const double tot = numero(m_gpuPasta + "/mem_info_vram_total"), usa = numero(m_gpuPasta + "/mem_info_vram_used");
        if (tot > 0) { l["vramTotal"] = tot; l["vramUsada"] = usa; }
    }
    if (!m_cpuHw.isEmpty()) if (const double t = numero(m_cpuHw + "/temp1_input"); t > 0) l["cpuTemp"] = qRound(t / 1000);
    const QList<QByteArray> c = ler("/proc/stat").split('\n').value(0).simplified().split(' ');
    if (c.size() > 5) {
        quint64 total = 0;
        for (int i = 1; i < std::min<int>(c.size(), 9); ++i) total += c[i].toULongLong();
        const quint64 parado = c[4].toULongLong() + c[5].toULongLong();
        if (m_cpuTotal && total > m_cpuTotal) por("cpuUso", qRound(100.0 * (1 - double(parado - m_cpuParado) / double(total - m_cpuTotal))));
        m_cpuTotal = total;
        m_cpuParado = parado;
    }
    medirNucleos(l);
    double total = 0, livre = 0, troca = 0, trocaLivre = 0;
    for (const QByteArray &x : ler("/proc/meminfo").split('\n')) {
        if (x.startsWith("MemTotal:")) total = x.simplified().split(' ').value(1).toDouble() * 1024;
        if (x.startsWith("MemAvailable:")) livre = x.simplified().split(' ').value(1).toDouble() * 1024;
        if (x.startsWith("SwapTotal:")) troca = x.simplified().split(' ').value(1).toDouble() * 1024;
        if (x.startsWith("SwapFree:")) trocaLivre = x.simplified().split(' ').value(1).toDouble() * 1024;
    }
    if (total > 0) { l["memTotal"] = total; l["memUsada"] = total - livre; }
    if (troca > 0) { l["swapTotal"] = troca; l["swapUsada"] = troca - trocaLivre; }
    // Na BC-250 a memória é uma só: a parte entregue ao vídeo ao ligar fica fora do MemTotal, e o que o vídeo pega além
    // dela já está no que o sistema conta como usado.
    if (m_bc250 && total > 0 && l.contains("vramTotal")) {
        l["unificadaTotal"] = total + l["vramTotal"].toDouble();
        l["unificadaUsada"] = total - livre + std::max(0.0, l["vramUsada"].toDouble());
    }
    QVariantList v;
    for (const QString &f : std::as_const(m_ventoinhas)) if (const double r = numero(f); r > 0) v << r;
    l["ventoinhas"] = v;
    m_leituras = l;
    emit mudou();
}

QVariantList Hardware::ficha() const
{
    QVariantList l;
    auto por = [&](const QString &n, const QString &v) { if (!v.isEmpty()) l << QVariantMap{{"nome", n}, {"valor", v}}; };
    QString so;
    for (const QByteArray &x : ler("/etc/os-release").split('\n')) if (x.startsWith("PRETTY_NAME=")) so = QString::fromUtf8(x.mid(12)).remove('"');
    por(tr("Sistema"), so);
    por(tr("Kernel"), QSysInfo::kernelVersion());
    static const QRegularExpression modelo("model name\\s*:\\s*(.+)");
    QString cpu = modelo.match(QString::fromUtf8(ler("/proc/cpuinfo"))).captured(1).simplified();
    por(tr("Processador"), cpu);
    for (const QByteArray &x : ler("/proc/meminfo").split('\n'))
        if (x.startsWith("MemTotal:")) por(tr("Memória do sistema"), QString::number(x.simplified().split(' ').value(1).toDouble() / 1048576, 'f', 1).replace('.', ',') + " GB");
    // ---- Placa de vídeo ----
    const QVariantMap g = gpu();
    por(tr("Placa de vídeo"), g["nome"].toString());
    if (m_bc250) por(tr("Arquitetura"), tr("RDNA com ray tracing (gfx1013)"));
    if (const int u = g["unidades"].toInt(); u > 0)
        por(tr("Unidades de computação"), m_bc250 ? tr("%1 de %2 ativas, %3 shaders").arg(u).arg(g["total"].toInt()).arg(u * 64) : tr("%1, %2 shaders").arg(u).arg(u * 64));
    if (const int n = g["nucleos"].toInt(); n > 0) por(tr("Núcleos CUDA"), QLocale().toString(n));
    if (const int c = g["clockMax"].toInt(); c > 0) por(tr("Clock máximo da GPU"), QString::number(c) + " MHz");
    if (const double v = m_nvidia && m_nvidia->pronta() ? m_nvidia->leituras()["vramTotal"].toDouble() : numero(m_gpuPasta + "/mem_info_vram_total"); v > 0) {
        auto gb = [](double b) { return QString::number(b / 1073741824, 'f', 1).replace('.', ','); };
        const double c = numero(m_gpuPasta + "/mem_info_gtt_total");
        QString t = c > 0 ? tr("%1 GB reservados, até %2 GB divididos com o sistema").arg(gb(v), gb(c)) : gb(v) + " GB";
        if (const QString tipo = g["tipo"].toString(); !tipo.isEmpty()) t += ", " + tipo + (g["bits"].toInt() ? tr(" de %1 bits").arg(g["bits"].toInt()) : QString());
        por(tr("Memória de vídeo"), t);
    }
    por(tr("Driver de vídeo"), g["driver"].toString());
    return l;
}

// O que o driver amdgpu informa sobre a placa. Não precisa de administrador.
static QVariantMap doDriver()
{
    QVariantMap r;
    for (const QString &n : QDir("/dev/dri").entryList({"renderD*"}, QDir::System)) {
        const int fd = ::open(QFile::encodeName("/dev/dri/" + n).constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;
        char nome[16] = {};
        drm_version v{};
        v.name = nome;
        v.name_len = sizeof nome - 1;
        drm_amdgpu_info_device d{};
        drm_amdgpu_info p{};
        p.return_pointer = quint64(reinterpret_cast<quintptr>(&d));
        p.return_size = sizeof d;
        p.query = AMDGPU_INFO_DEV_INFO;
        if (::ioctl(fd, DRM_IOCTL_VERSION, &v) == 0 && !qstrcmp(nome, "amdgpu") && ::ioctl(fd, DRM_IOCTL_AMDGPU_INFO, &p) == 0) {
            static const QHash<int, QString> tipos{{AMDGPU_VRAM_TYPE_GDDR5, "GDDR5"}, {AMDGPU_VRAM_TYPE_HBM, "HBM"}, {AMDGPU_VRAM_TYPE_DDR4, "DDR4"}, {AMDGPU_VRAM_TYPE_GDDR6, "GDDR6"},
                                                   {AMDGPU_VRAM_TYPE_DDR5, "DDR5"}, {AMDGPU_VRAM_TYPE_LPDDR4, "LPDDR4"}, {AMDGPU_VRAM_TYPE_LPDDR5, "LPDDR5"}};
            r = {{"unidades", d.cu_active_number}, {"contadas", d.cu_active_number}, {"bits", d.vram_bit_width}, {"tipo", tipos.value(int(d.vram_type))}};
        }
        ::close(fd);
        if (!r.isEmpty()) break;
    }
    return r;
}

int Hardware::unidadesLiberadas() const
{
    if (!m_bc250) return 0;
    auto valida = [](int u) { return u >= 2 && u <= 40 && u % 2 == 0 ? u : 0; };
    // 1. O que foi lido na placa desde que o PC ligou, pelo Control Center ou pelo nosso teste: vale o mais recente.
    const QString deles = "/run/bc250-control-center/cu-live-state.json", nosso = "/run/cronos/cu.json";
    const QFileInfo a(m_raiz + deles), b(m_raiz + nosso);
    // A janela do Control Center guarda a leitura dela na pasta do usuário. Só vale se for depois de o PC ligar.
    const QFileInfo janela(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/bc250-control-center/Data/cu_dashboard_live.txt");
    const qint64 ligado = qint64(ler("/proc/uptime").split(' ').value(0).toDouble());
    if (QFile f(janela.filePath()); m_raiz.isEmpty() && janela.exists() && janela.lastModified().secsTo(QDateTime::currentDateTime()) < ligado && janela.lastModified() >= std::max(a.lastModified(), b.lastModified()) && f.open(QIODevice::ReadOnly)) {
        static const QRegularExpression total("CUs\\s+active\\s*&?\\s*routed\\s*:\\s*(\\d+)\\s*/\\s*40");
        if (const int u = valida(total.match(QString::fromUtf8(f.read(1 << 17))).captured(1).toInt())) return u;
    }
    const QJsonObject o = QJsonDocument::fromJson(ler(b.exists() && (!a.exists() || b.lastModified() >= a.lastModified()) ? nosso : deles)).object();
    if (o["schema"].toInt() == 1 && o["cu_total_cus"].toInt() == 40 && o["boot_id"].toString().toLatin1() == ler("/proc/sys/kernel/random/boot_id"))
        if (const int u = valida(o["cu_active_cus"].toInt())) return u;
    // 2. O Control Center ainda não foi aberto: vale o desbloqueio que o serviço dele aplica ao ligar.
    //    Cada máscara é uma fileira de 5 pares de unidades.
    if (!Unidades::ligaComOPc(m_raiz)) return 0;
    static const QRegularExpression linha("^BC250_WGP_MASKS=(.+)$", QRegularExpression::MultilineOption);
    const QStringList m = linha.match(QString::fromUtf8(ler("/etc/bc250-cu-live-manager.conf"))).captured(1).remove('"').remove('\'').split(',');
    if (m.size() != 4) return 0;
    int u = 0;
    for (const QString &x : m) {
        bool ok;
        const uint v = x.trimmed().toUInt(&ok, 0);
        if (!ok || v > 0x1f) return 0;
        u += 2 * int(qPopulationCount(v));
    }
    return valida(u);
}

QVariantMap Hardware::gpu() const
{
    if (!m_gpu.isEmpty()) return m_gpu;
    QVariantMap g = m_raiz.isEmpty() ? doDriver() : QJsonDocument::fromJson(ler("/driver.json")).object().toVariantMap();
    if (m_nvidia && m_nvidia->pronta()) { m_gpu = m_nvidia->ficha(); return m_gpu; }
    // Nome e versão do Mesa: quem sabe é o OpenGL.
    QString render, versao;
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        QOpenGLContext c;
        QOffscreenSurface s;
        s.create();
        if (c.create() && s.isValid() && c.makeCurrent(&s)) {
            auto texto = [&](GLenum x) { return QString::fromUtf8(reinterpret_cast<const char *>(c.functions()->glGetString(x))); };
            render = texto(GL_RENDERER);
            versao = texto(GL_VERSION);
            c.doneCurrent();
        }
    }
    static const QRegularExpression mesa("Mesa (\\S+)"), interno("\\((\\w+)");
    if (const auto m = mesa.match(versao); m.hasMatch()) {
        const auto i = interno.match(render);
        g["driver"] = "Mesa " + m.captured(1) + (i.hasMatch() ? " (" + i.captured(1) + ")" : QString());
    } else g["driver"] = versao;
    const QByteArray v = ler(m_gpuPasta + "/vendor");
    if (m_bc250) {
        g["nome"] = "AMD BC-250 (Cyan Skillfish)";
        g["total"] = 40;
        if (m_liberadas) g["unidades"] = m_liberadas;
        if (g["tipo"].toString().isEmpty()) g["tipo"] = "GDDR6";
    } else if (!render.isEmpty()) g["nome"] = render.section(" (", 0, 0);
    else if (!v.isEmpty()) g["nome"] = (v == "0x1002" ? "AMD " : v == "0x10de" ? "NVIDIA " : v == "0x8086" ? "Intel " : "") + QString("[%1:%2]").arg(QString::fromLatin1(v.mid(2)), QString::fromLatin1(ler(m_gpuPasta + "/device").mid(2)));
    m_gpu = g;
    return m_gpu;
}
