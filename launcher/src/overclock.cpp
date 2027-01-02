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
#include <QMap>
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
void Overclock::definirSalvo(bool servico, const QVariantMap &gpu, const QVariantMap &tensao)
{
    m_servico = servico;
    m_salvo = gpu;
    m_tensao = tensao;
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
    if (const QVariantList salvos = m_tensao.value("pontos").toList(); !salvos.isEmpty() && QFile::exists(m_raiz + CONFIG)) {
        const QVariantList reais = pontosSalvos();
        bool igual = salvos.size() == reais.size();
        for (qsizetype i = 0; igual && i < salvos.size(); ++i) { const QVariantList p = salvos[i].toList(); const QVariantMap r = reais[i].toMap(); igual = p.value(0).toInt() == r["mhz"].toInt() && p.value(1).toInt() == r["mv"].toInt(); }
        if (!igual) por("tensao", salvos.last().toList().value(1).toInt(), reais.last().toMap()["mv"].toInt(), tr("Outro programa, como o Control Center, trocou a tabela de tensão."));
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

// ---- Tensão ----
QList<Overclock::Ponto> Overclock::fabrica()
{
    // Inclui os pontos extras que o governador traz desligados.
    return {{500, 700}, {1000, 800}, {1175, 850}, {1500, 900}, {1600, 910}, {1700, 920}, {1850, 930}, {2000, 960},
            {2050, 980}, {2100, 1000}, {2125, 1020}, {2150, 1035}, {2200, 1050}, {2230, 1085}};
}

// A mesma conta que o governador faz entre dois pontos.
static int entre(const QList<Overclock::Ponto> &l, int mhz)
{
    if (l.isEmpty()) return 700;
    if (mhz <= l.first().mhz) return l.first().mv;
    for (qsizetype i = 1; i < l.size(); ++i)
        if (mhz <= l[i].mhz) return l[i - 1].mv + (l[i].mv - l[i - 1].mv) * (mhz - l[i - 1].mhz) / (l[i].mhz - l[i - 1].mhz);
    return l.last().mv;
}

int Overclock::padrao(int mhz) { return entre(fabrica(), mhz); }

static QList<Overclock::Ponto> daTela(const QVariantList &v)
{
    QList<Overclock::Ponto> l;
    for (const QVariant &x : v) { const QVariantMap m = x.toMap(); l << Overclock::Ponto{m["mhz"].toInt(), m["mv"].toInt()}; }
    return l;
}

// Dentro dos limites, e sem a tensão cair quando a frequência sobe: o governador recusa a tabela inteira se isso acontecer.
static QVariantList paraTela(const QList<Overclock::Ponto> &l)
{
    QVariantList v;
    int piso = 700;
    for (const Overclock::Ponto &p : l) {
        piso = std::max(piso, std::min(p.mv, Overclock::TETO_MV));
        v << QVariantMap{{"mhz", p.mhz}, {"mv", piso}};
    }
    return v;
}

QList<Overclock::Ponto> Overclock::lerPontos(const QString &config)
{
    static const QRegularExpression ponto("^\\s*\\[\\[safe-points\\]\\]([^\\[]*)", QRegularExpression::MultilineOption),
        mhz("^\\s*frequency\\s*=\\s*(\\d+)", QRegularExpression::MultilineOption), mv("^\\s*voltage\\s*=\\s*(\\d+)", QRegularExpression::MultilineOption);
    QMap<int, int> m;
    for (auto it = ponto.globalMatch(config); it.hasNext();) {
        const QString t = it.next().captured(1);
        const int f = mhz.match(t).captured(1).toInt(), v = mv.match(t).captured(1).toInt();
        if (f >= 350 && f <= TETO_MHZ && v) m[f] = v;
    }
    QList<Ponto> l;
    for (auto it = m.cbegin(); it != m.cend(); ++it) l << Ponto{it.key(), it.value()};
    return l;
}

QVariantList Overclock::pontosSalvos() const
{
    QFile a(m_raiz + CONFIG);
    QList<Ponto> l = a.open(QIODevice::ReadOnly) ? lerPontos(QString::fromUtf8(a.readAll())) : QList<Ponto>();
    // Sem pontos no arquivo, o governador usa os dele.
    if (l.size() < 2) { l.clear(); for (const Ponto &p : fabrica()) if (p.mhz <= 2000) l << p; }
    return paraTela(l);
}

QVariantList Overclock::comTopo(const QVariantList &pontos, int topo)
{
    const QList<Ponto> antes = daTela(pontos);
    if (antes.isEmpty()) return {};
    QList<Ponto> l;
    for (const Ponto &p : antes) if (p.mhz < topo) l << p;
    const int fim = antes.last().mhz;
    // Acima do que havia, entram os pontos padrão, e nunca com menos do que eles pedem.
    for (const Ponto &p : fabrica()) if (p.mhz > fim && p.mhz < topo) l << Ponto{p.mhz, std::max(p.mv, antes.last().mv)};
    l << Ponto{topo, topo <= fim ? entre(antes, topo) : std::max(padrao(topo), antes.last().mv)};
    return paraTela(l);
}

QVariantList Overclock::soMaximo(const QVariantList &pontos, int mv)
{
    QList<Ponto> l = daTela(pontos);
    if (l.isEmpty()) return {};
    const int base = padrao(l.last().mhz);
    for (Ponto &p : l) p.mv = base > 700 ? 700 + qRound((padrao(p.mhz) - 700) * double(mv - 700) / (base - 700)) : mv;
    l.last().mv = mv;
    return paraTela(l);
}

QVariantList Overclock::trocar(const QVariantList &pontos, int qual, int mv)
{
    QList<Ponto> l = daTela(pontos);
    if (qual < 0 || qual >= l.size()) return pontos;
    mv = std::clamp(mv, 700, TETO_MV);
    l[qual].mv = mv;
    for (int i = 0; i < qual; ++i) l[i].mv = std::min(l[i].mv, mv);
    for (qsizetype i = qual + 1; i < l.size(); ++i) l[i].mv = std::max(l[i].mv, mv);
    return paraTela(l);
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
