#include "anticheat.h"
#include "protons.h"
#include "rede.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QUrl>
#include <QSaveFile>
#include <QThreadPool>
#include <memory>

AntiCheat::AntiCheat(Rede *rede, const QString &dados, std::function<QStringList()> bibliotecas, QObject *pai)
    : QObject(pai), m_rede(rede), m_dados(dados + "/anticheat"), m_bibliotecas(std::move(bibliotecas))
{
    // O que se achou da última vez já vale ao abrir o launcher.
    QFile f(m_dados + "/achados.json");
    if (f.open(QIODevice::ReadOnly)) m_jogos = QJsonDocument::fromJson(f.readAll()).array().toVariantList();
}

void AntiCheat::guardar() const
{
    QDir().mkpath(m_dados);
    if (QSaveFile s(m_dados + "/achados.json"); s.open(QIODevice::WriteOnly)) { s.write(QJsonDocument(QJsonArray::fromVariantList(m_jogos)).toJson()); s.commit(); }
}

QString AntiCheat::problema(const QString &id) const
{
    for (const QVariant &v : m_jogos) {
        const QVariantMap m = v.toMap();
        if (m["id"] != id) continue;
        const QString l = m["linux"].toString();
        return l == "nao" || (l == "exige" && !falta().isEmpty()) ? l : QString();
    }
    return {};
}

QStringList AntiCheat::faltaEm(const QString &raiz)
{
    auto ler = [&](const QString &a) { QFile f(raiz + a); return f.open(QIODevice::ReadOnly) ? f.read(4096) : QByteArray(); };
    QStringList l;
    // Os quatro primeiros bytes são os atributos da variável; o quinto é o valor.
    const QByteArray sb = ler("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");
    if (sb.size() < 5 || sb[4] != 1) l << tr("Secure Boot");
    if (ler("/sys/class/tpm/tpm0/tpm_version_major").trimmed() != "2") l << tr("TPM 2.0");
    if (QDir(raiz + "/sys/class/iommu").entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).isEmpty()) l << tr("IOMMU ligado");
    if (const QByteArray b = ler("/sys/kernel/security/lockdown"); !b.contains("[integrity]") && !b.contains("[confidentiality]")) l << tr("kernel bloqueado (lockdown)");
    return l;
}

// O componente é um programa de Linux. O Wine o procura em v2/lib64, dentro da pasta indicada.
QString AntiCheat::conferir(const QString &pasta)
{
    for (const QString &p : {pasta, pasta + "/eac_runtime"}) {
        QFile f(p + "/v2/lib64/easyanticheat_x64.so");
        if (f.open(QIODevice::ReadOnly) && f.read(4) == QByteArray("\x7f" "ELF", 4)) return p;
    }
    // Um pacote com outra pasta por cima.
    for (const QFileInfo &x : QDir(pasta).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        QFile f(x.filePath() + "/v2/lib64/easyanticheat_x64.so");
        if (f.open(QIODevice::ReadOnly) && f.read(4) == QByteArray("\x7f" "ELF", 4)) return x.filePath();
    }
    return {};
}

static QString daSteam(const QStringList &bibliotecas)
{
    for (const QString &b : bibliotecas) if (const QString p = b + "/Proton EasyAntiCheat Runtime"; QFileInfo(p).isDir() && !AntiCheat::conferir(p).isEmpty()) return p;
    return {};
}

QString AntiCheat::runtime() const
{
    const QString s = daSteam(m_bibliotecas());
    return s.isEmpty() ? conferir(m_dados + "/eac") : s;
}

QString AntiCheat::estado() const
{
    if (m_baixando) return "baixando";
    if (!daSteam(m_bibliotecas()).isEmpty()) return "steam";
    return conferir(m_dados + "/eac").isEmpty() ? "" : "nosso";
}

bool AntiCheat::usa(const QString &pasta)
{
    // Fica perto da pasta principal, ou ao lado do programa do jogo.
    QStringList nivel{pasta};
    int n = 0;
    for (int fundo = 0; fundo < 5 && !nivel.isEmpty(); ++fundo) {
        QStringList abaixo;
        for (const QString &p : std::as_const(nivel))
            for (const QFileInfo &f : QDir(p).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
                if (++n > 40000) return false;
                const QString nome = f.fileName().toLower();
                if (nome.startsWith("easyanticheat") || nome == "start_protected_game.exe") return true;
                if (f.isDir()) abaixo << f.filePath();
            }
        nivel = abaixo;
    }
    return false;
}

static QString simples(QString n)
{
    static const QRegularExpression fora("[^a-z0-9]");
    return n.toLower().remove(fora);
}

QString AntiCheat::aceita(const QJsonArray &lista, const QString &nome, quint32 appid)
{
    const QString alvo = simples(nome);
    QString peloNome;
    for (const QJsonValue &v : lista) {
        const QString s = v["status"].toString();
        QString r = s == "Supported" || s == "Running" ? "sim" : s == "Denied" || s == "Broken" ? "nao" : "";
        if (r == "sim") for (const QJsonValue &n : v["notes"].toArray()) if (const QString t = n[0].toString(); t.contains("Secure", Qt::CaseInsensitive) && t.contains("TPM", Qt::CaseInsensitive)) r = "exige";
        if (appid && v["storeIds"]["steam"].toString() == QString::number(appid)) return r;
        if (!alvo.isEmpty() && simples(v["name"].toString()) == alvo) peloNome = r;
    }
    return peloNome;
}

void AntiCheat::procurar(bool deNovo)
{
    if (m_procurando || !m_locais) return;
    const QList<Ampliador::Local> l = m_locais();
    QStringList ids;
    for (const auto &x : l) ids << x.id + x.pasta;
    if (!deNovo && ids == m_olhados) { emit mudou(); return; }
    m_olhados = ids;
    m_procurando = true;
    auto achados = std::make_shared<QVariantList>();
    QThreadPool::globalInstance()->start([eu = QPointer<AntiCheat>(this), l, achados] {
        for (const auto &x : l)
            if (!x.pasta.isEmpty() && usa(x.pasta)) *achados << QVariantMap{{"id", x.id}, {"nome", x.nome}, {"linux", ""}};
        QMetaObject::invokeMethod(eu, [eu, achados] {
            if (!eu) return;
            eu->m_procurando = false;
            // Até a lista chegar, vale o que já se sabia de cada um.
            for (QVariant &v : *achados) { QVariantMap m = v.toMap(); for (const QVariant &a : std::as_const(eu->m_jogos)) if (a.toMap()["id"] == m["id"]) m["linux"] = a.toMap()["linux"]; v = m; }
            eu->m_jogos = *achados;
            eu->guardar();
            emit eu->mudou();
            if (achados->isEmpty()) return;
            eu->classificar();
            // Há jogo que precisa dele, e ele falta: vem sozinho, uma tentativa por vez que o launcher abre.
            if (eu->estado().isEmpty() && !eu->m_tentou && !eu->m_pausado) { eu->m_tentou = true; eu->baixar(false); }
        }, Qt::QueuedConnection);
    });
}

// Quem diz se o jogo aceita Linux é a lista da comunidade, guardada por um dia.
void AntiCheat::classificar()
{
    const QString arq = m_dados + "/jogos.json";
    auto usar = [this](const QByteArray &b) {
        const QJsonArray lista = QJsonDocument::fromJson(b).array();
        if (lista.isEmpty()) return false;
        for (QVariant &v : m_jogos) {
            QVariantMap m = v.toMap();
            const QString id = m["id"].toString();
            quint32 app = 0;
            if (id.startsWith("steam-")) app = id.mid(6).toUInt();
            m["linux"] = aceita(lista, m["nome"].toString(), app);
            v = m;
        }
        guardar();
        emit mudou();
        return true;
    };
    QFile f(arq);
    const bool novo = QFileInfo(arq).lastModified().secsTo(QDateTime::currentDateTime()) < 86400;
    if (f.open(QIODevice::ReadOnly) && usar(f.readAll()) && novo) return;
    m_rede->obter(QUrl(m_lista), this, [this, arq, usar](const Rede::Resposta &r) {
        if (!r.ok() || !usar(r.corpo)) return;
        QDir().mkpath(m_dados);
        if (QSaveFile s(arq); s.open(QIODevice::WriteOnly)) { s.write(r.corpo); s.commit(); }
    });
}

QString AntiCheat::enderecoDe(const QByteArray &catalogo)
{
    for (const QJsonValue &v : QJsonDocument::fromJson(catalogo).array())
        if (v["name"] == "eac_runtime") {
            const QUrl u(v["url"].toString());
            return u.isValid() && u.scheme() == "https" && u.userInfo().isEmpty() ? u.toString() : QString();
        }
    return {};
}

void AntiCheat::baixar(bool avisarSempre)
{
    if (m_baixando) return;
    m_baixando = true;
    emit mudou();
    auto falhou = [this, avisarSempre](const QString &t) { m_baixando = false; emit mudou(); if (avisarSempre) emit avisou(t, true); };
    m_rede->obter(QUrl(m_catalogo), this, [this, avisarSempre, falhou](const Rede::Resposta &r) {
        const QString u = r.ok() ? enderecoDe(r.corpo) : QString();
        if (u.isEmpty()) { falhou(r.semInternet() ? tr("Não consegui buscar o EasyAntiCheat. Confira a internet.") : tr("O catálogo não trouxe o componente do EasyAntiCheat. Tente mais tarde, ou instale pela Steam.")); return; }
        m_rede->obter(QUrl(u), this, [this, avisarSempre, falhou](const Rede::Resposta &r) {
            if (!r.ok() || r.corpo.size() < 1000) { falhou(tr("O download do EasyAntiCheat falhou. Tente de novo.")); return; }
            receber(r.corpo, avisarSempre);
        });
    });
}

void AntiCheat::receber(const QByteArray &pacote, bool avisarSempre)
{
    QThreadPool::globalInstance()->start([eu = QPointer<AntiCheat>(this), pacote, base = m_dados, avisarSempre] {
        const QString temp = base + "/.novo", arq = base + "/.pacote", alvo = base + "/eac";
        QString e;
        QDir(temp).removeRecursively();
        QDir().mkpath(temp);
        QFile f(arq);
        if (!f.open(QIODevice::WriteOnly) || f.write(pacote) != pacote.size()) e = f.errorString();
        f.close();
        if (e.isEmpty()) e = Protons::abrirPacote(arq, temp);
        QFile::remove(arq);
        // Só entra se for mesmo o que se espera. O de antes continua no lugar até aqui.
        if (const QString dentro = e.isEmpty() ? conferir(temp) : QString(); dentro.isEmpty()) { if (e.isEmpty()) e = tr("o pacote não é o que se esperava"); }
        else { QDir(alvo).removeRecursively(); if (!QDir().rename(dentro, alvo)) e = tr("sem espaço ou sem permissão"); }
        QDir(temp).removeRecursively();
        QMetaObject::invokeMethod(eu, [eu, e, avisarSempre] {
            if (!eu) return;
            eu->m_baixando = false;
            emit eu->mudou();
            if (e.isEmpty()) emit eu->avisou(tr("Suporte ao EasyAntiCheat instalado."), false);
            else if (avisarSempre) emit eu->avisou(tr("Não consegui instalar o EasyAntiCheat: %1.").arg(e), true);
        }, Qt::QueuedConnection);
    });
}
