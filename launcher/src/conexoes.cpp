#include "conexoes.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QProcess>
#include <algorithm>

using Secoes = QMap<QString, QVariantMap>;
using Objetos = QMap<QDBusObjectPath, Secoes>;
Q_DECLARE_METATYPE(Secoes)
Q_DECLARE_METATYPE(Objetos)

static void registrar()
{
    static const bool feito = [] { qDBusRegisterMetaType<Secoes>(); qDBusRegisterMetaType<Objetos>(); return true; }();
    Q_UNUSED(feito)
}

static void pedir(QObject *dono, const QDBusMessage &m, std::function<void(const QDBusMessage &)> pronto, int limite = 30000)
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, limite), dono);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, dono, [w, pronto] { const QDBusMessage r = w->reply(); w->deleteLater(); if (pronto) pronto(r); });
}

// ---- Rede ----
static const QString NM = "org.freedesktop.NetworkManager";

RedeLocal::RedeLocal(QObject *pai) : QObject(pai) { registrar(); }

void RedeLocal::rodar(const QStringList &args, std::function<void(int, const QByteArray &, const QByteArray &)> pronto)
{
    auto *p = new QProcess(this);
    auto e = QProcessEnvironment::systemEnvironment();
    e.insert("LC_ALL", "C.UTF-8");
    e.remove("LD_LIBRARY_PATH");
    p->setProcessEnvironment(e);
    connect(p, &QProcess::finished, this, [p, pronto](int c) { if (pronto) pronto(c, p->readAllStandardOutput(), p->readAllStandardError()); p->deleteLater(); });
    connect(p, &QProcess::errorOccurred, this, [p, pronto](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { if (pronto) pronto(127, {}, {}); p->deleteLater(); } });
    p->start("nmcli", args);
}

QStringList RedeLocal::campos(const QString &linha)
{
    QStringList l{QString()};
    for (qsizetype i = 0; i < linha.size(); ++i) {
        if (linha[i] == '\\' && i + 1 < linha.size()) l.last() += linha[++i];
        else if (linha[i] == ':') l << QString();
        else l.last() += linha[i];
    }
    return l;
}

QVariantList RedeLocal::lerRedes(const QByteArray &lista, const QStringList &salvas)
{
    QVariantList l;
    QHash<QString, int> onde;
    for (const QByteArray &x : lista.split('\n')) {
        const QStringList c = campos(QString::fromUtf8(x));   // IN-USE, SSID, SIGNAL, SECURITY, DBUS-PATH
        if (c.size() < 5 || c[1].isEmpty()) continue;
        const QVariantMap m{{"nome", c[1]}, {"sinal", c[2].toInt()}, {"protegida", !c[3].isEmpty() && c[3] != "--"}, {"empresa", c[3].contains("802.1X")},
                            {"conectada", c[0] == "*"}, {"salva", salvas.contains(c[1])}, {"caminho", c[4]}};
        // O mesmo Wi-Fi aparece uma vez por roteador e faixa: fica o conectado, ou o de sinal mais forte.
        if (onde.contains(c[1])) {
            QVariant &v = l[onde[c[1]]];
            if (!v.toMap()["conectada"].toBool() && (m["conectada"].toBool() || m["sinal"].toInt() > v.toMap()["sinal"].toInt())) v = m;
            continue;
        }
        onde[c[1]] = l.size();
        l << m;
    }
    std::stable_sort(l.begin(), l.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        return std::tuple(x["conectada"].toBool(), x["salva"].toBool(), x["sinal"].toInt()) > std::tuple(y["conectada"].toBool(), y["salva"].toBool(), y["sinal"].toInt());
    });
    return l;
}

void RedeLocal::atualizar(bool procurar)
{
    rodar({"-t", "-f", "DEVICE,TYPE,STATE,CONNECTION", "device"}, [=, this](int c, const QByteArray &s, const QByteArray &) {
        m_disponivel = c == 0;
        m_wifi.clear();
        m_cabo.clear();
        for (const QByteArray &x : s.split('\n')) {
            const QStringList d = campos(QString::fromUtf8(x));
            if (d.size() < 4) continue;
            if (d[1] == "wifi" && m_wifi.isEmpty()) m_wifi = d[0];
            if (d[1] == "ethernet" && d[2].startsWith("connected")) m_cabo = d[3];
        }
        if (m_wifi.isEmpty()) { m_redes.clear(); emit mudou(); return; }
        m_procurando = procurar;
        emit mudou();
        rodar({"-t", "radio", "wifi"}, [this](int, const QByteArray &s, const QByteArray &) { m_ligado = s.trimmed() == "enabled"; emit mudou(); });
        rodar({"-t", "-f", "TYPE,NAME", "connection"}, [=, this](int, const QByteArray &s, const QByteArray &) {
            m_salvas.clear();
            for (const QByteArray &x : s.split('\n')) if (const QStringList d = campos(QString::fromUtf8(x)); d.size() > 1 && d[0].contains("wireless")) m_salvas << d[1];
            // Primeiro o que o sistema já conhece, na hora; a procura de verdade leva alguns segundos.
            auto listar = [this](const QString &como, std::function<void()> depois) {
                rodar({"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY,DBUS-PATH", "device", "wifi", "list", "--rescan", como}, [this, depois](int, const QByteArray &s, const QByteArray &) {
                    m_redes = lerRedes(s, m_salvas);
                    depois();
                    emit mudou();
                });
            };
            listar("no", [=, this] {
                if (!procurar && !m_redes.isEmpty()) return;
                m_procurando = true;
                listar("yes", [this] { m_procurando = false; });
            });
        });
    });
}

void RedeLocal::acabar(const QString &nome, bool ok, const QString &texto)
{
    if (m_conectando != nome) return;
    m_conectando.clear();
    emit mudou();
    emit terminou(nome, ok, texto);
    atualizar();
}

void RedeLocal::conectar(const QVariantMap &rede, const QString &senha)
{
    const QString nome = rede["nome"].toString();
    if (nome.isEmpty() || !m_conectando.isEmpty()) return;
    m_conectando = nome;
    emit mudou();
    if (rede["salva"].toBool() && senha.isEmpty()) {
        rodar({"-w", "35", "connection", "up", "id", nome}, [this, nome](int c, const QByteArray &, const QByteArray &) {
            acabar(nome, c == 0, c ? tr("Não consegui conectar a %1. Se a senha mudou, use Esquecer e conecte de novo.").arg(nome) : tr("Conectado a %1.").arg(nome));
        });
        return;
    }
    // O NetworkManager completa o resto (tipo de segurança, canal) a partir do próprio ponto de acesso.
    Secoes s;
    s["connection"] = {{"id", nome}, {"type", "802-11-wireless"}};
    s["802-11-wireless"] = {{"ssid", nome.toUtf8()}};
    if (rede["protegida"].toBool()) s["802-11-wireless-security"] = {{"psk", senha}};
    QDBusMessage d = QDBusMessage::createMethodCall(NM, "/org/freedesktop/NetworkManager", NM, "GetDeviceByIpIface");
    d << m_wifi;
    pedir(this, d, [=, this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) { acabar(nome, false, tr("O adaptador de Wi-Fi não respondeu.")); return; }
        QDBusMessage m = QDBusMessage::createMethodCall(NM, "/org/freedesktop/NetworkManager", NM, "AddAndActivateConnection");
        m << QVariant::fromValue(s) << QVariant::fromValue(r.arguments().value(0).value<QDBusObjectPath>()) << QVariant::fromValue(QDBusObjectPath(rede["caminho"].toString()));
        pedir(this, m, [=, this](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage) {
                acabar(nome, false, r.errorName().contains("InvalidProperty") ? tr("Senha inválida: o Wi-Fi exige de 8 a 63 caracteres.") : tr("Não consegui conectar a %1.").arg(nome));
                return;
            }
            acompanhar(nome, r.arguments().value(1).value<QDBusObjectPath>(), r.arguments().value(0).value<QDBusObjectPath>(), 50);
        });
    });
}

void RedeLocal::acompanhar(const QString &nome, const QDBusObjectPath &ativa, const QDBusObjectPath &conexao, int vezes)
{
    QDBusMessage m = QDBusMessage::createMethodCall(NM, ativa.path(), "org.freedesktop.DBus.Properties", "Get");
    m << NM + ".Connection.Active" << "State";
    pedir(this, m, [=, this](const QDBusMessage &r) {
        const int estado = r.type() == QDBusMessage::ErrorMessage ? 4 : r.arguments().value(0).value<QDBusVariant>().variant().toInt();
        if (estado == 2) { acabar(nome, true, tr("Conectado a %1.").arg(nome)); return; }
        if (estado < 3 && vezes > 0) { QTimer::singleShot(700, this, [=, this] { acompanhar(nome, ativa, conexao, vezes - 1); }); return; }
        // Falhou: não deixa salva uma senha errada.
        pedir(this, QDBusMessage::createMethodCall(NM, conexao.path(), NM + ".Settings.Connection", "Delete"), {});
        acabar(nome, false, tr("Não consegui conectar a %1. Confira a senha.").arg(nome));
    });
}

void RedeLocal::desconectar() { rodar({"device", "disconnect", m_wifi}, [this](int, const QByteArray &, const QByteArray &) { atualizar(); }); }
void RedeLocal::esquecer(const QString &nome) { rodar({"connection", "delete", "id", nome}, [this](int, const QByteArray &, const QByteArray &) { atualizar(); }); }
void RedeLocal::ligarWifi(bool sim) { rodar({"radio", "wifi", sim ? "on" : "off"}, [this](int, const QByteArray &, const QByteArray &) { QTimer::singleShot(1500, this, [this] { atualizar(true); }); }); }

// ---- Bluetooth ----
static const QString BZ = "org.bluez", AGENTE = "/org/cronos/agente";

void AgenteBluetooth::conferir(const QDBusObjectPath &d, const QDBusMessage &m)
{
    if (d.path() == esperado) return;   // resposta vazia = aceito
    m.setDelayedReply(true);
    QDBusConnection::systemBus().send(m.createErrorReply("org.bluez.Error.Rejected", "nao solicitado"));
}

Bluetooth::Bluetooth(QObject *pai) : QObject(pai), m_agente(new AgenteBluetooth(this))
{
    registrar();
    m_logo.setSingleShot(true);
    m_logo.setInterval(300);
    connect(&m_logo, &QTimer::timeout, this, &Bluetooth::atualizar);
    m_relogio.setInterval(1500);
    connect(&m_relogio, &QTimer::timeout, this, [this] { if (m_procurando && --m_restam <= 0) procurar(false); else atualizar(); });
}

void Bluetooth::observar(bool sim)
{
    if (sim == m_observando) return;
    m_observando = sim;
    auto b = QDBusConnection::systemBus();
    auto ligar = [&](const QString &i, const QString &s) {
        if (sim) b.connect("org.bluez", QString(), i, s, this, SLOT(aoMudarAlgo()));
        else b.disconnect("org.bluez", QString(), i, s, this, SLOT(aoMudarAlgo()));
    };
    ligar("org.freedesktop.DBus.Properties", "PropertiesChanged");
    ligar("org.freedesktop.DBus.ObjectManager", "InterfacesAdded");
    ligar("org.freedesktop.DBus.ObjectManager", "InterfacesRemoved");
    if (sim) atualizar();
    else procurar(false);
    emit mudou();
}

void Bluetooth::chamar(const QString &caminho, const QString &interface, const QString &metodo, const QVariantList &args, std::function<void(const QDBusMessage &)> pronto, int limite)
{
    QDBusMessage m = QDBusMessage::createMethodCall(BZ, caminho, interface, metodo);
    m.setArguments(args);
    pedir(this, m, pronto, limite);
}

void Bluetooth::propriedade(const QString &caminho, const QString &interface, const QString &nome, const QVariant &valor, std::function<void(const QDBusMessage &)> pronto)
{
    chamar(caminho, "org.freedesktop.DBus.Properties", "Set", {interface, nome, QVariant::fromValue(QDBusVariant(valor))}, pronto);
}

void Bluetooth::atualizar()
{
    chamar("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", {}, [this](const QDBusMessage &r) {
        m_adaptador.clear();
        m_aparelhos.clear();
        if (r.type() == QDBusMessage::ReplyMessage) {
            const Objetos o = qdbus_cast<Objetos>(r.arguments().value(0));
            for (auto it = o.cbegin(); it != o.cend(); ++it)
                if (it->contains("org.bluez.Adapter1") && m_adaptador.isEmpty()) {
                    m_adaptador = it.key().path();
                    m_ligado = (*it)["org.bluez.Adapter1"]["Powered"].toBool();
                }
            for (auto it = o.cbegin(); it != o.cend(); ++it) {
                if (!it->contains("org.bluez.Device1")) continue;
                const QVariantMap d = (*it)["org.bluez.Device1"];
                // Sem nome é só um endereço solto na vizinhança: não ajuda ninguém.
                if (d["Name"].toString().isEmpty() && !d["Paired"].toBool()) continue;
                const QString i = d["Icon"].toString();
                m_aparelhos << QVariantMap{{"id", it.key().path()}, {"nome", d["Alias"].toString()}, {"pareado", d["Paired"].toBool()}, {"conectado", d["Connected"].toBool()},
                    {"tipo", i.contains("gaming") ? "controle" : i.contains("audio") ? "som" : i.contains("keyboard") ? "teclado" : "bluetooth"},
                    {"bateria", it->contains("org.bluez.Battery1") ? (*it)["org.bluez.Battery1"]["Percentage"].toInt() : -1}, {"rssi", d.value("RSSI", -200).toInt()}};
            }
            std::stable_sort(m_aparelhos.begin(), m_aparelhos.end(), [](const QVariant &a, const QVariant &b) {
                const QVariantMap x = a.toMap(), y = b.toMap();
                return std::tuple(x["conectado"].toBool(), x["pareado"].toBool(), x["tipo"] == "controle", x["nome"].toString()) > std::tuple(y["conectado"].toBool(), y["pareado"].toBool(), y["tipo"] == "controle", y["nome"].toString());
            });
        }
        emit mudou();
    }, 5000);
}

void Bluetooth::ligar(bool sim)
{
    if (!sim) procurar(false);
    propriedade(m_adaptador, "org.bluez.Adapter1", "Powered", sim, [this, sim](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) emit terminou({}, false, sim ? tr("Não consegui ligar o Bluetooth. Ele pode estar bloqueado no sistema (rfkill).") : tr("Não consegui desligar o Bluetooth."));
        atualizar();
    });
}

void Bluetooth::procurar(bool sim)
{
    if (sim == m_procurando || m_adaptador.isEmpty()) return;
    m_procurando = sim;
    m_restam = 40;   // um minuto
    if (sim) m_relogio.start();
    else m_relogio.stop();
    chamar(m_adaptador, "org.bluez.Adapter1", sim ? "StartDiscovery" : "StopDiscovery", {}, [this](const QDBusMessage &) { atualizar(); });
    emit mudou();
}

QString Bluetooth::nomeDe(const QString &id) const
{
    for (const QVariant &v : m_aparelhos) if (v.toMap()["id"] == id) return v.toMap()["nome"].toString();
    return tr("Aparelho");
}

void Bluetooth::acabar(const QString &id, const QDBusMessage &r)
{
    const bool ok = r.type() != QDBusMessage::ErrorMessage;
    const QString nome = nomeDe(id);
    m_ocupado.clear();
    m_agente->esperado.clear();
    emit terminou(nome, ok, ok ? tr("%1 conectado.").arg(nome) : tr("Não consegui conectar %1. Deixe o aparelho em modo de pareamento e tente de novo.").arg(nome));
    atualizar();
}

void Bluetooth::conectar(const QString &id)
{
    if (!m_ocupado.isEmpty()) return;
    m_ocupado = id;
    m_agente->esperado = id;
    emit mudou();
    bool pareado = false;
    for (const QVariant &v : std::as_const(m_aparelhos)) if (v.toMap()["id"] == id) pareado = v.toMap()["pareado"].toBool();
    auto ligar = [this, id] { chamar(id, "org.bluez.Device1", "Connect", {}, [this, id](const QDBusMessage &r) { acabar(id, r); }); };
    if (pareado) { ligar(); return; }
    auto parear = [this, id, ligar] {
        chamar(id, "org.bluez.Device1", "Pair", {}, [this, id, ligar](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith("AlreadyExists")) { acabar(id, r); return; }
            // "Confiar" é o que deixa o controle reconectar sozinho ao ser ligado.
            propriedade(id, "org.bluez.Device1", "Trusted", true, [ligar](const QDBusMessage &) { ligar(); });
        }, 60000);
    };
    if (m_temAgente) { parear(); return; }
    QDBusConnection::systemBus().registerObject(AGENTE, this, QDBusConnection::ExportAdaptors);
    chamar("/org/bluez", "org.bluez.AgentManager1", "RegisterAgent", {QVariant::fromValue(QDBusObjectPath(AGENTE)), "NoInputNoOutput"}, [this, parear](const QDBusMessage &r) {
        m_temAgente = r.type() != QDBusMessage::ErrorMessage || r.errorName().endsWith("AlreadyExists");
        parear();
    });
}

void Bluetooth::desconectar(const QString &id) { chamar(id, "org.bluez.Device1", "Disconnect", {}, [this](const QDBusMessage &) { atualizar(); }); }
void Bluetooth::desligarControle(const QString &endereco)
{
    chamar("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", {}, [this, endereco](const QDBusMessage &r) {
        const Objetos o = r.type() == QDBusMessage::ReplyMessage ? qdbus_cast<Objetos>(r.arguments().value(0)) : Objetos();
        for (auto it = o.cbegin(); it != o.cend(); ++it) {
            const QVariantMap d = it->value("org.bluez.Device1");
            if (endereco.isEmpty() || !d["Connected"].toBool() || d["Address"].toString().compare(endereco, Qt::CaseInsensitive)) continue;
            const QString nome = d["Alias"].toString();
            chamar(it.key().path(), "org.bluez.Device1", "Disconnect", {}, [this, nome](const QDBusMessage &r) {
                const bool ok = r.type() != QDBusMessage::ErrorMessage;
                emit terminou(nome, ok, ok ? tr("%1 desligado.").arg(nome) : tr("Não consegui desligar %1.").arg(nome));
                atualizar();
            });
            return;
        }
        emit terminou({}, false, tr("Não achei este controle no Bluetooth."));
    }, 5000);
}
void Bluetooth::esquecer(const QString &id) { chamar(m_adaptador, "org.bluez.Adapter1", "RemoveDevice", {QVariant::fromValue(QDBusObjectPath(id))}, [this](const QDBusMessage &) { atualizar(); }); }

// ---- Energia ----
static const QHash<QString, QString> METODOS{{"suspender", "Suspend"}, {"reiniciar", "Reboot"}, {"desligar", "PowerOff"}};

static QDBusMessage logind(const QString &m) { return QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", m); }

void Energia::atualizar()
{
    for (const QString &a : {QString("suspender"), QString("reiniciar"), QString("desligar")})
        pedir(this, logind("Can" + METODOS[a]), [this, a](const QDBusMessage &r) {
            const bool sim = r.arguments().value(0).toString() == "yes";
            if (sim == m_pode.contains(a)) return;
            if (sim) m_pode << a;
            else m_pode.removeAll(a);
            emit mudou();
        }, 3000);
}

void Energia::fazer(const QString &acao)
{
    if (!METODOS.contains(acao)) return;
    if (acao != "suspender") emit saindo();
    QDBusMessage m = logind(METODOS[acao]);
    m << false;
    pedir(this, m, [this](const QDBusMessage &r) { if (r.type() == QDBusMessage::ErrorMessage) emit falhou(tr("O sistema não deixou: %1").arg(r.errorMessage())); });
}
