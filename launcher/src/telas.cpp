#include "telas.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>
#include <numeric>

Telas::Telas(const QProcessEnvironment &ambiente, bool gamescope, const QString &configuracao, QObject *pai)
    : QObject(pai), m_ambiente(ambiente), m_gamescope(gamescope), m_arquivo(configuracao + "/cronos/resolucao")
{
    m_prazo.setInterval(1000);
    connect(&m_prazo, &QTimer::timeout, this, [this] { if (--m_faltam <= 0) desfazer(); else emit contagem(); });
}

// Fechou no meio da pergunta: ninguém confirmou.
Telas::~Telas() { if (m_faltam > 0 && !m_antes.isEmpty()) aplicar(m_antes); }

QString Telas::proporcaoDe(QSize s)
{
    if (s.isEmpty()) return {};
    // Nomes de venda: um monitor "21:9" tem, na verdade, 64:27 ou 43:18.
    static const QList<QPair<double, const char *>> nomes{{16.0 / 9, "16:9"}, {16.0 / 10, "16:10"}, {21.4 / 9, "21:9"}, {32.0 / 9, "32:9"}, {4.0 / 3, "4:3"}, {5.0 / 4, "5:4"}, {3.0 / 2, "3:2"}, {32.0 / 10, "32:10"}};
    const double p = double(s.width()) / s.height();
    const auto m = std::min_element(nomes.cbegin(), nomes.cend(), [p](const auto &a, const auto &b) { return std::abs(a.first - p) < std::abs(b.first - p); });
    if (std::abs(m->first - p) / p < 0.022) return m->second;
    const int d = std::gcd(s.width(), s.height());
    return QString("%1:%2").arg(s.width() / d).arg(s.height() / d);
}

// ---- Ler ----
QList<Telas::Tela> Telas::lerKscreen(const QByteArray &json)
{
    QList<Tela> l;
    // O programa pode escrever avisos antes.
    const qsizetype i = json.indexOf('{');
    int menor = 1 << 20;
    QList<int> ordem;
    for (const QJsonValue &v : QJsonDocument::fromJson(i < 0 ? QByteArray() : json.mid(i))["outputs"].toArray()) {
        if (!v["connected"].toBool() || !v["enabled"].toBool()) continue;
        Tela t;
        t.saida = v["name"].toString();
        // "LG Electronics" + "LG ULTRAWIDE": a marca uma vez só.
        const QString marca = v["vendor"].toString().simplified(), modelo = v["model"].toString().simplified();
        t.nome = !modelo.isEmpty() && modelo.startsWith(marca.section(' ', 0, 0), Qt::CaseInsensitive) ? modelo : (marca + ' ' + modelo).trimmed();
        t.modo = v["currentModeId"].toVariant().toString();
        QStringList preferidos;
        for (const QJsonValue &p : v["preferredModes"].toArray()) preferidos << p.toVariant().toString();
        for (const QJsonValue &m : v["modes"].toArray()) {
            const QString id = m["id"].toVariant().toString();
            t.modos << Modo{id, {m["size"]["width"].toInt(), m["size"]["height"].toInt()}, m["refreshRate"].toDouble(), preferidos.contains(id)};
        }
        const int p = v["priority"].toInt(1 << 19);
        ordem << p;
        menor = std::min(menor, p);
        l << t;
    }
    for (qsizetype k = 0; k < l.size(); ++k) l[k].principal = ordem[k] == menor;
    return l;
}

QList<Telas::Tela> Telas::lerXrandr(const QString &texto)
{
    static const QRegularExpression saida("^(\\S+) connected( primary)?"), modo("^\\s+(\\d+)x(\\d+)i?\\s+(.+)$"), taxa("([\\d.]+)(\\*?)\\s?(\\+?)");
    QList<Tela> l;
    bool dentro = false;
    for (const QString &x : texto.split('\n')) {
        if (const auto s = saida.match(x); s.hasMatch()) { l << Tela{s.captured(1), s.captured(1), {}, {}, !s.captured(2).isEmpty()}; dentro = true; continue; }
        if (!x.startsWith(' ')) { dentro = false; continue; }
        const auto m = modo.match(x);
        if (!dentro || !m.hasMatch() || x.contains(QRegularExpression("^\\s+\\d+x\\d+i\\s"))) continue;
        for (auto it = taxa.globalMatch(m.captured(3)); it.hasNext();) {
            const auto t = it.next();
            const QString id = m.captured(1) + 'x' + m.captured(2) + '@' + t.captured(1);
            l.last().modos << Modo{id, {m.captured(1).toInt(), m.captured(2).toInt()}, t.captured(1).toDouble(), !t.captured(3).isEmpty()};
            if (!t.captured(2).isEmpty()) l.last().modo = id;
        }
    }
    l.erase(std::remove_if(l.begin(), l.end(), [](const Tela &t) { return t.modo.isEmpty(); }), l.end());
    return l;
}

QString Telas::nomeNoEdid(const QByteArray &e)
{
    // Quatro descritores de 18 bytes; o que começa com 00 00 00 FC é o nome.
    for (int i = 54; i + 18 <= 126 && i + 18 <= e.size(); i += 18)
        if (e.mid(i, 4) == QByteArray("\0\0\0\xfc", 4)) return QString::fromLatin1(e.mid(i + 5, 13)).section('\n', 0, 0).trimmed();
    return {};
}

QList<Telas::Tela> Telas::lerSys(const QString &pasta)
{
    QList<Tela> l;
    for (const QString &d : QDir(pasta).entryList({"card*-*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto ler = [&](const char *a) { QFile f(pasta + '/' + d + '/' + a); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        if (ler("status").trimmed() != "connected" || ler("enabled").trimmed() == "disabled") continue;
        Tela t;
        t.saida = d.section('-', 1);
        t.nome = nomeNoEdid(ler("edid"));
        if (t.nome.isEmpty()) t.nome = t.saida;
        // O primeiro é o preferido do monitor. As taxas não aparecem aqui.
        for (const QByteArray &m : ler("modes").split('\n')) {
            const QList<QByteArray> p = m.trimmed().split('x');
            if (p.size() != 2 || m.contains('i') || std::any_of(t.modos.cbegin(), t.modos.cend(), [&](const Modo &x) { return x.id == QString::fromLatin1(m.trimmed()); })) continue;
            t.modos << Modo{QString::fromLatin1(m.trimmed()), {p[0].toInt(), p[1].toInt()}, 0, t.modos.isEmpty()};
        }
        t.principal = l.isEmpty();
        if (!t.modos.isEmpty()) l << t;
    }
    return l;
}

// ---- Estado ----
Telas::Modo Telas::modo() const
{
    for (const Modo &m : m_tela.modos) if (m.id == m_tela.modo) return m;
    return {};
}

Telas::Modo Telas::nativo() const
{
    for (const Modo &m : m_tela.modos) if (m.preferido) return m;
    Modo r;
    for (const Modo &m : m_tela.modos) if (m.tamanho.width() * m.tamanho.height() > r.tamanho.width() * r.tamanho.height()) r = m;
    return r;
}

bool Telas::automatica() const { return m_gamescope ? !QFile::exists(m_arquivo) : modo().tamanho == nativo().tamanho; }

const Telas::Modo *Telas::escolher(const Tela &t, const QString &resolucao, double hz)
{
    const Modo *r = nullptr;
    for (const Modo &m : t.modos) {
        if (texto(m.tamanho) != resolucao) continue;
        if (!r || (hz > 0 ? std::abs(m.hz - hz) < std::abs(r->hz - hz) : m.hz > r->hz)) r = &m;
    }
    return r;
}

QVariantList Telas::resolucoes() const
{
    QList<QSize> l;
    for (const Modo &m : m_tela.modos) if (!l.contains(m.tamanho) && m.tamanho.height() >= 720) l << m.tamanho;
    std::sort(l.begin(), l.end(), [](QSize a, QSize b) { return a.width() * a.height() > b.width() * b.height(); });
    QVariantList r;
    for (QSize s : std::as_const(l)) r << QVariantMap{{"res", texto(s)}, {"proporcao", proporcaoDe(s)}, {"nativa", s == nativo().tamanho}};
    return r;
}

QVariantList Telas::taxas() const
{
    QList<double> l;
    for (const Modo &m : m_tela.modos) if (m.tamanho == modo().tamanho && m.hz > 0 && std::none_of(l.cbegin(), l.cend(), [&](double x) { return std::abs(x - m.hz) < 0.2; })) l << m.hz;
    std::sort(l.begin(), l.end(), std::greater<>());
    return QVariantList(l.cbegin(), l.cend());
}

void Telas::rodar(const QStringList &c, std::function<void(bool, QByteArray)> pronto)
{
    auto *p = new QProcess(this);
    p->setProcessEnvironment(m_ambiente);
    connect(p, &QProcess::finished, this, [p, pronto](int codigo, QProcess::ExitStatus s) { p->deleteLater(); pronto(s == QProcess::NormalExit && codigo == 0, p->readAllStandardOutput()); });
    connect(p, &QProcess::errorOccurred, this, [p, pronto](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); pronto(false, {}); } });
    QTimer::singleShot(8000, p, &QProcess::kill);
    p->start(c.first(), c.mid(1));
}

void Telas::receber(const QList<Tela> &l)
{
    const QString qual = m_qual ? m_qual() : QString();
    Tela t;
    for (const Tela &x : l) if (t.saida.isEmpty() || x.saida == qual || (x.principal && t.saida != qual)) t = x;
    // O KDE nem sempre sabe o nome de venda do monitor; o próprio monitor sabe.
    for (const Tela &x : lerSys(m_sys)) if (x.saida == t.saida && x.nome != x.saida) t.nome = x.nome;
    if (t.nome.isEmpty()) t.nome = t.saida;
    m_tela = t;
    emit mudou();
}

static QString achar(const char *nome, const QProcessEnvironment &e) { return QStandardPaths::findExecutable(nome, e.value("PATH", "/usr/bin:/bin").split(':', Qt::SkipEmptyParts)); }

void Telas::atualizar()
{
    if (m_gamescope) {
        m_como = m_ambiente.contains("CRONOS_SESSAO") ? Sessao : Nada;       // a de outra distro não lê a nossa escolha
        QList<Tela> l = lerSys(m_sys);
        QFile f(m_arquivo);
        const QString salvo = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed().section('@', 0, 0) : QString();
        for (Tela &t : l) { t.modo = t.modos.first().id; for (const Modo &m : t.modos) if (m.id == salvo) t.modo = salvo; }
        receber(l);
        return;
    }
    const QString k = achar("kscreen-doctor", m_ambiente), x = achar("xrandr", m_ambiente);
    const bool kde = m_ambiente.value("XDG_CURRENT_DESKTOP").contains("KDE"), wayland = m_ambiente.contains("WAYLAND_DISPLAY");
    if (kde && !k.isEmpty()) rodar({k, "-j"}, [this](bool ok, const QByteArray &t) { m_como = ok ? Kscreen : Nada; receber(ok ? lerKscreen(t) : lerSys(m_sys)); });
    // No Wayland, o xrandr só enxerga uma tela de mentira.
    else if (!wayland && !x.isEmpty()) rodar({x, "--query"}, [this](bool ok, const QByteArray &t) { m_como = ok ? Xrandr : Nada; receber(ok ? lerXrandr(QString::fromUtf8(t)) : lerSys(m_sys)); });
    else { m_como = Nada; receber(lerSys(m_sys)); }
}

// ---- Trocar ----
bool Telas::aplicar(const QString &id)
{
    QProcess p;
    p.setProcessEnvironment(m_ambiente);
    if (m_como == Kscreen) p.start(achar("kscreen-doctor", m_ambiente), {"output." + m_tela.saida + ".mode." + id});
    else if (m_como == Xrandr) p.start(achar("xrandr", m_ambiente), {"--output", m_tela.saida, "--mode", id.section('@', 0, 0), "--rate", id.section('@', 1)});
    else return false;
    return p.waitForFinished(8000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

void Telas::usar(const QString &resolucao, double hz)
{
    if (m_faltam > 0 || m_tela.modos.isEmpty()) return;
    const Modo *m = escolher(m_tela, resolucao.isEmpty() ? nativa() : resolucao, hz);
    if (!m) return;
    if (m_gamescope) {
        // Lido por dados/cronos-sessao, ao abrir o Gamescope.
        bool ok = true;
        if (resolucao.isEmpty()) ok = !QFile::exists(m_arquivo) || QFile::remove(m_arquivo);
        else {
            QDir().mkpath(QFileInfo(m_arquivo).path());
            QSaveFile f(m_arquivo);
            ok = f.open(QIODevice::WriteOnly) && f.write(m->id.toUtf8() + '\n') > 0 && f.commit();
        }
        emit avisou(ok ? tr("Pronto. A resolução muda quando você sair do modo de jogo e entrar de novo.") : tr("Não consegui salvar a resolução."), !ok);
        atualizar();
        return;
    }
    if (m->id == m_tela.modo || (hz <= 0 && m->tamanho == modo().tamanho)) return;
    const QString novo = m->id, antes = m_tela.modo;
    if (!aplicar(novo)) { emit avisou(tr("O monitor ou o sistema não aceitou esta resolução. Nada mudou."), true); atualizar(); return; }
    m_antes = antes;
    m_tela.modo = novo;
    m_faltam = PRAZO;
    m_prazo.start();
    emit mudou();
    emit contagem();
}

void Telas::confirmar()
{
    if (!m_faltam) return;
    m_prazo.stop();
    m_faltam = 0;
    m_antes.clear();
    emit contagem();
    atualizar();
}

void Telas::desfazer()
{
    if (m_antes.isEmpty()) return;
    m_prazo.stop();
    m_faltam = 0;
    const QString antes = std::exchange(m_antes, {});
    if (aplicar(antes)) m_tela.modo = antes;
    else emit avisou(tr("Não consegui voltar à resolução anterior. Mude nas configurações do sistema."), true);
    emit contagem();
    atualizar();
}
