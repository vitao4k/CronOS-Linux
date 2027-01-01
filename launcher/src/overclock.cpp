#include "overclock.h"
#include "hardware.h"
#include "instalar.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

static const QString SERVICO = "com.cyanskillfish.Governor", CAMINHO = "/com/cyanskillfish/Governor", FAIXA = "com.cyanskillfish.Governor.Range",
                     MODO = "com.cyanskillfish.Governor.PerformanceMode", CONFIG = "/etc/cyan-skillfish-governor-smu/config.toml";

static QString boot()
{
    QFile f("/proc/sys/kernel/random/boot_id");
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
}

static void chamar(QObject *dono, const QDBusMessage &m, std::function<void(const QDBusMessage &)> pronto)
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 4000), dono);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, dono, [w, pronto] { const QDBusMessage r = w->reply(); w->deleteLater(); pronto(r); });
}

Overclock::Overclock(Hardware *hw, const QString &pasta, const QString &raiz, bool servico, QObject *pai)
    : QObject(pai), m_hw(hw), m_raiz(raiz), m_servico(servico), m_arquivo(pasta + "/bc250.json")
{
    if (!hw->bc250()) m_estado = "outra";
    m_prazo.setInterval(1000);
    connect(&m_prazo, &QTimer::timeout, this, [this] {
        if (--m_faltam <= 0) { desfazer(); emit avisou(tr("Sem confirmação: a GPU voltou ao que era."), false); return; }
        emit contagem();
    });
    m_vigia.setInterval(3000);
    connect(&m_vigia, &QTimer::timeout, this, &Overclock::vigiar);
    if (m_estado == "outra") return;
    // O governador foi reiniciado (atualização, teste da CPU, tabela nova): ele volta ao padrão, então o perfil é posto de novo.
    auto *w = new QDBusServiceWatcher(SERVICO, QDBusConnection::systemBus(), QDBusServiceWatcher::WatchForRegistration, this);
    connect(w, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        m_religar = !m_confirmado.perfil.isEmpty() && m_confirmado.perfil != "padrao" && !m_faltam;
        QTimer::singleShot(1000, this, &Overclock::atualizar);
    });
}

void Overclock::definirAviso(const QString &t) { m_aviso = t; emit mudou(); }
void Overclock::limparAviso() { definirAviso({}); }

void Overclock::iniciar()
{
    if (m_estado == "outra") return;
    QFile f(m_arquivo);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        m_confirmado = {o["perfil"].toString(), o["min"].toInt(), o["max"].toInt(), o["temp"].toInt()};
        const QString usado = o["emUso"].toString();
        const int risco = m_servico ? 0 : o["risco"].toInt();      // com o serviço, quem cuida disso é ele
        m_religar = !m_servico && !m_confirmado.perfil.isEmpty() && m_confirmado.perfil != "padrao";
        // Estava ligado e o computador foi reiniciado sem o launcher fechar: travou, ou faltou luz.
        if (risco && !usado.isEmpty() && usado != boot()) {
            m_religar = false;
            m_confirmado = {};
            gravar(0);
            definirAviso(tr("O PC desligou de repente com a GPU em até %1 MHz, então voltei ao perfil padrão. Se foi só falta de luz, pode escolher o perfil de novo.").arg(risco));
            emit avisou(m_aviso, true);
        }
    }
    atualizar();
}

void Overclock::atualizar()
{
    if (m_estado == "outra") return;
    ler([this] {
        comparar();
        emit mudou();
        if (!std::exchange(m_religar, false)) return;
        const Alvo a = alvo(m_confirmado.perfil, m_confirmado.max, m_confirmado.temp);
        aplicar(a, [this, a](bool ok, const QString &erro) {
            if (!ok) { definirAviso(tr("O perfil da GPU que você salvou não voltou: %1. Escolha de novo abaixo.").arg(erro)); return; }
            m_confirmado = a; m_perfil = a.perfil; gravar(a.max > m_iMax ? a.max : 0); m_vigia.start(); emit mudou(); });
    });
}

void Overclock::ler(std::function<void()> depois)
{
    auto pedir = [this](const QString &caminho, const QString &interface, std::function<void(const QVariantMap &, bool)> r) {
        QDBusMessage m = QDBusMessage::createMethodCall(SERVICO, caminho, "org.freedesktop.DBus.Properties", "GetAll");
        m << interface;
        chamar(this, m, [r](const QDBusMessage &x) {
            r(x.type() == QDBusMessage::ReplyMessage && !x.arguments().isEmpty() ? qdbus_cast<QVariantMap>(x.arguments().first()) : QVariantMap(), x.type() == QDBusMessage::ReplyMessage);
        });
    };
    pedir(CAMINHO + "/Range/Allowed", FAIXA, [=, this](const QVariantMap &p, bool ok) {
        if (!ok || !p["Max"].toInt()) {
            const bool instalado = QFile::exists(CONFIG) || !QStandardPaths::findExecutable("cyan-skillfish-governor-smu", {"/usr/bin", "/usr/local/bin"}).isEmpty();
            m_estado = instalado ? "parado" : "ausente";
            m_vigia.stop();
            emit mudou();
            return;
        }
        m_pMin = p["Min"].toInt();
        m_pMax = std::min(p["Max"].toInt(), TETO_MHZ);
        pedir(CAMINHO + "/Range/Initial", FAIXA, [=, this](const QVariantMap &i, bool) {
            m_iMin = i["Min"].toInt() ? i["Min"].toInt() : m_pMin;
            m_iMax = i["Max"].toInt() ? std::min(i["Max"].toInt(), m_pMax) : m_pMax;
            pedir(CAMINHO + "/Range/Current", FAIXA, [=, this](const QVariantMap &a, bool) {
                m_min = a["Min"].toInt() ? a["Min"].toInt() : m_pMin;
                m_max = a["Max"].toInt() ? a["Max"].toInt() : m_pMax;
                pedir(CAMINHO, MODO, [=, this](const QVariantMap &t, bool) {
                    m_temp = t["TemperatureThrottling"].toInt();
                    if (!m_tempInicial) m_tempInicial = m_temp;
                    m_estado = "pronto";
                    emit mudou();
                    if (depois) depois();
                });
            });
        });
    });
}

Overclock::Alvo Overclock::alvo(const QString &perfil, int max, int temp) const
{
    Alvo a{perfil, m_iMin, m_iMax, m_tempInicial > 0 ? std::min(m_tempInicial, TETO_TEMP) : TETO_TEMP};
    if (perfil == "silencioso") { a.max = 1500; a.temp = 75; }
    else if (perfil == "desempenho") { a.max = std::min(2000, m_pMax); a.temp = TETO_TEMP; }
    else if (perfil == "manual") { a.max = max; a.temp = temp; }
    a.max = std::clamp(a.max, m_pMin, m_pMax);
    a.min = std::clamp(a.min, m_pMin, a.max);
    a.temp = std::clamp(a.temp, 65, TETO_TEMP);
    return a;
}

void Overclock::aplicar(const Alvo &a, std::function<void(bool, const QString &)> pronto)
{
    // Primeiro o limite de temperatura, depois a frequência: nunca há um instante sem o freio.
    QDBusMessage t = QDBusMessage::createMethodCall(SERVICO, CAMINHO, MODO, "SetTemperatureThresholds");
    t << uint(a.temp) << uint(a.temp - 8);
    chamar(this, t, [=, this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) { pronto(false, r.errorMessage()); return; }
        QDBusMessage f = QDBusMessage::createMethodCall(SERVICO, CAMINHO, MODO, "SetRange");
        f << uint(a.min) << uint(a.max);
        chamar(this, f, [=, this](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage) { pronto(false, r.errorMessage()); return; }
            m_min = a.min;
            m_max = a.max;
            m_temp = a.temp;
            pronto(true, {});
        });
    });
}

void Overclock::testar(const QString &perfil, int max, int temp)
{
    if (m_estado != "pronto") return;
    const Alvo a = alvo(perfil, max, temp);
    if (!m_faltam) m_antes = {m_perfil, m_min, m_max, m_temp};
    // Marca antes de aplicar: se travar agora, a próxima vez começa no padrão.
    const bool arriscado = a.max > m_iMax;
    m_teste = a;
    if (arriscado) gravar(a.max);
    aplicar(a, [=, this](bool ok, const QString &erro) {
        if (!ok) { emit avisou(tr("O governador recusou: %1").arg(erro), true); atualizar(); return; }
        m_perfil = a.perfil;
        m_vigia.start();
        if (arriscado && a.max > m_antes.max) { m_faltam = PRAZO; m_prazo.start(); }
        else confirmar();   // não subiu: não há o que testar
        emit mudou();
        emit contagem();
    });
}

void Overclock::confirmar()
{
    m_prazo.stop();
    m_faltam = 0;
    m_confirmado = m_teste;
    m_aviso.clear();
    gravar(m_max > m_iMax ? m_max : 0);
    m_divergencias.clear();
    emit contagem();
    emit mudou();
    emit confirmou({{"perfil", m_perfil}, {"min", m_min}, {"max", m_max}, {"temp", m_temp}});
}

// O perfil que o serviço guardou, e se ele está à espera por causa de um desligamento repentino.
void Overclock::definirSalvo(bool servico, const QVariantMap &gpu, const QVariantMap &tabela)
{
    m_servico = servico;
    m_salvo = gpu;
    m_tabela = tabela;
    if (servico) m_religar = false;
    comparar();
    emit mudou();
}

void Overclock::comparar()
{
    m_divergencias.clear();
    auto por = [this](const char *chave, int salvo, int real, const QString &motivo) { m_divergencias << QVariantMap{{"chave", chave}, {"salvo", salvo}, {"real", real}, {"motivo", motivo}}; };
    if (m_servico && m_estado == "pronto" && !m_faltam) {
        const int max = m_salvo.value("max").toInt();
        const bool igual = max && max == m_max && m_salvo.value("temp").toInt() == m_temp;
        if (igual) { m_perfil = m_salvo.value("perfil").toString(); m_confirmado = {m_perfil, m_min, m_max, m_temp}; }
        else if (max) {
            m_perfil = m_max == m_iMax ? "padrao" : "manual";
            por("gpu", max, m_max, QFile::exists(m_raiz + "/var/lib/cronos/gpu-suspenso") ? tr("O PC desligou de repente com este clock, então não o apliquei sozinho. Se foi só falta de luz, aplique de novo.")
                                                                                          : tr("Outro programa mudou o clock, ou o governador ainda não aceitou."));
        } else if (m_perfil != "padrao" && m_max == m_iMax) m_perfil = "padrao";
    }
    if (const int teto = m_tabela.value("teto").toInt()) {
        const QVariantMap t = avancadoSalvo();
        if (!t.isEmpty() && (t["teto"].toInt() != teto || t["ajuste"].toInt() != m_tabela.value("ajuste").toInt())) por("tabela", teto, t["teto"].toInt(), tr("Outro programa, como o Control Center, trocou a tabela de tensão."));
    }
}

void Overclock::desfazer()
{
    if (!m_faltam) return;
    m_prazo.stop();
    m_faltam = 0;
    const Alvo a = m_antes;
    aplicar(a, [this, a](bool ok, const QString &erro) {
        if (ok) m_perfil = a.perfil;
        else emit avisou(tr("Não consegui voltar a frequência: %1. Reinicie o PC para garantir.").arg(erro), true);
        gravar(a.max > m_iMax ? a.max : 0);
        emit mudou();
    });
    emit contagem();
    emit mudou();
}

void Overclock::vigiar()
{
    if (m_max <= m_iMax) { m_vigia.stop(); return; }
    const int t = m_hw->temperaturaGpu();
    m_quente = t >= PERIGO ? m_quente + 1 : 0;
    if (m_quente < 2) return;
    m_quente = 0;
    m_prazo.stop();
    m_faltam = 0;
    const Alvo a = alvo("padrao", 0, 0);
    aplicar(a, [this, a, t](bool ok, const QString &) {
        if (!ok) return;
        m_perfil = "padrao";
        m_confirmado = a;
        gravar(0);
        definirAviso(tr("A GPU chegou a %1 graus, então voltei ao perfil padrão. Melhore a refrigeração antes de subir a frequência de novo.").arg(t));
        emit avisou(m_aviso, true);
        emit contagem();
        emit confirmou({{"perfil", "padrao"}});      // nem ao ligar o PC
    });
}

void Overclock::gravar(int risco)
{
    const QJsonObject o{{"perfil", m_confirmado.perfil}, {"min", m_confirmado.min}, {"max", m_confirmado.max}, {"temp", m_confirmado.temp}, {"risco", risco}, {"emUso", risco ? boot() : QString()}};
    QDir().mkpath(QFileInfo(m_arquivo).path());
    QSaveFile f(m_arquivo);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson()); f.commit(); }
}

void Overclock::encerrarLimpo()
{
    if (m_estado != "pronto") return;
    if (m_faltam) {   // fechou no meio do teste: volta antes de sair
        QDBusMessage f = QDBusMessage::createMethodCall(SERVICO, CAMINHO, MODO, "SetRange");
        f << uint(m_antes.min) << uint(m_antes.max);
        QDBusConnection::systemBus().call(f, QDBus::Block, 800);
    }
    gravar(0);
}

// ---- Ajuste avançado ----
QList<Overclock::Ponto> Overclock::tabela(int teto, int ajusteMv)
{
    // Tabela de fábrica do governador, incluindo os pontos extras que ele traz desligados.
    static const QList<Ponto> fabrica{{500, 700}, {1000, 800}, {1175, 850}, {1500, 900}, {1600, 910}, {1700, 920}, {1850, 930}, {2000, 960},
                                      {2050, 980}, {2100, 1000}, {2125, 1020}, {2150, 1035}, {2200, 1050}, {2230, 1085}};
    const int ajuste = std::clamp(ajusteMv, -50, 0);
    QList<Ponto> l;
    int piso = 700;
    for (Ponto p : fabrica) {
        if (p.mhz > std::clamp(teto, 2000, TETO_MHZ)) break;
        if (p.mhz >= 1000) p.mv += ajuste;
        p.mv = std::clamp(p.mv, piso, TETO_MV);   // a tensão nunca pode cair quando a frequência sobe
        piso = p.mv;
        l << p;
    }
    return l;
}

QVariantList Overclock::pontos(int teto, int ajusteMv) const
{
    QVariantList l;
    for (const Ponto &p : tabela(teto, ajusteMv)) l << QVariantMap{{"mhz", p.mhz}, {"mv", p.mv}};
    return l;
}

QVariantMap Overclock::lerTabela(const QString &config)
{
    static const QRegularExpression ponto("^\\s*\\[\\[safe-points\\]\\]([^\\[]*)", QRegularExpression::MultilineOption),
        mhz("^\\s*frequency\\s*=\\s*(\\d+)", QRegularExpression::MultilineOption), mv("^\\s*voltage\\s*=\\s*(\\d+)", QRegularExpression::MultilineOption);
    QHash<int, int> pontos;
    int teto = 0;
    for (auto it = ponto.globalMatch(config); it.hasNext();) {
        const QString t = it.next().captured(1);
        const int f = mhz.match(t).captured(1).toInt(), v = mv.match(t).captured(1).toInt();
        if (!f || !v) continue;
        pontos[f] = v;
        teto = std::max(teto, f);
    }
    if (!teto) return {};
    // A diferença para a tabela de fábrica, no ponto de 2000 MHz ou no maior que as duas têm.
    int ajuste = 0;
    for (const Ponto &p : tabela(TETO_MHZ, 0)) if (p.mhz >= 1500 && p.mhz <= 2000 && pontos.contains(p.mhz)) ajuste = pontos[p.mhz] - p.mv;
    return {{"teto", teto}, {"ajuste", ajuste}};
}

QVariantMap Overclock::avancadoSalvo() const
{
    QFile a(m_raiz + CONFIG);
    return a.open(QIODevice::ReadOnly) ? lerTabela(QString::fromUtf8(a.readAll())) : QVariantMap();
}

QString Overclock::comandoInstalar() const
{
    // O pacote vem do repositório do autor do governador (COPR no Fedora/Bazzite, AUR no Arch).
    switch (Instalar::daqui()) {
    case Instalar::FedoraAtomico: case Instalar::Fedora: return "servico";       // quem instala é o serviço de ajustes
    case Instalar::Arch: return "(paru -S cyan-skillfish-governor-smu || yay -S cyan-skillfish-governor-smu) && sudo systemctl enable --now cyan-skillfish-governor-smu";
    case Instalar::Outro: break;
    }
    return {};
}
