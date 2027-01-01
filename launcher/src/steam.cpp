#include "steam.h"
#include "processos.h"
#include "vdf.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <QDateTime>
#include <QSet>
#include <sys/stat.h>
#include <utility>

Steam::Steam(const QString &casa, QObject *pai) : QObject(pai), m_casa(casa)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(1500);  // a Steam grava vários arquivos seguidos
    connect(&m_espera, &QTimer::timeout, this, &Steam::atualizar);
    connect(&m_vigia, &QFileSystemWatcher::directoryChanged, &m_espera, qOverload<>(&QTimer::start));
    connect(&m_checagem, &QTimer::timeout, this, &Steam::verificarAberta);
    m_checagem.start(5000);
    m_progresso.setInterval(3000);     // só anda enquanto há download
    connect(&m_progresso, &QTimer::timeout, this, &Steam::medirDownloads);
    atualizar();
    verificarAberta();
}

void Steam::achar()
{
    m_raiz.clear();
    m_comando.clear();
    const QString flatpak = m_casa + "/.var/app/com.valvesoftware.Steam/.local/share/Steam";
    for (const QString &p : {m_casa + "/.local/share/Steam", m_casa + "/.steam/root", m_casa + "/.steam/steam", flatpak}) {
        if (!QFileInfo::exists(p + "/steamapps")) continue;
        m_raiz = QFileInfo(p).canonicalFilePath();
        break;
    }
    const QString bin = QStandardPaths::findExecutable("steam");
    if (!bin.isEmpty() && m_raiz != QFileInfo(flatpak).canonicalFilePath()) m_comando = {bin};
    else if (QFileInfo::exists(m_casa + "/.var/app/com.valvesoftware.Steam") && !QStandardPaths::findExecutable("flatpak").isEmpty())
        m_comando = {QStandardPaths::findExecutable("flatpak"), "run", "com.valvesoftware.Steam"};
    else if (!bin.isEmpty()) m_comando = {bin};
}

// Runtimes e versões do Proton aparecem na Steam como se fossem jogos.
static bool ferramenta(quint32 id, const QString &nome)
{
    static const QList<quint32> ids{228980, 1070560, 1391110, 1628350, 1493710, 2180100, 1826330, 1161040};
    static const QRegularExpression proton("^Proton (\\d|Experimental|Hotfix|Next|EasyAntiCheat|BattlEye)");
    return ids.contains(id) || proton.match(nome).hasMatch() || nome.startsWith("Steam Linux Runtime")
        || nome.startsWith("Steamworks Common");
}

static QString primeiraImagem(const QStringList &candidatos)
{
    for (const QString &c : candidatos)
        if (QFileInfo::exists(c)) return c;
    return {};
}

// A Steam já usou três organizações diferentes nesta pasta; aceita todas.
static QString noCache(const QString &cache, quint32 id, const QStringList &nomes)
{
    const QString n = QString::number(id);
    for (const QString &x : nomes) {
        const QString direto = primeiraImagem({cache + '/' + n + '_' + x + ".jpg", cache + '/' + n + '_' + x + ".png",
                                               cache + '/' + n + '/' + x + ".jpg", cache + '/' + n + '/' + x + ".png"});
        if (!direto.isEmpty()) return direto;
    }
    QStringList filtros;
    for (const QString &x : nomes) filtros << x + ".jpg" << x + ".png";
    QDirIterator it(cache + '/' + n, filtros, QDir::Files, QDirIterator::Subdirectories);
    return it.hasNext() ? it.next() : QString();
}

// Quando o arquivo mudou pela última vez. A Steam troca o arquivo inteiro por outro, então o número dele também conta.
static qint64 versaoDe(const QString &arquivo)
{
    struct stat s;
    return ::stat(QFile::encodeName(arquivo).constData(), &s) == 0 ? qint64(s.st_mtim.tv_sec) * 1000000000 + s.st_mtim.tv_nsec + qint64(s.st_ino) * 7919 : 0;
}

bool Steam::mudouArquivo(const QString &arquivo)
{
    const QFileInfo f(arquivo);
    const QPair<qint64, qint64> agora{versaoDe(arquivo), f.exists() ? f.size() : -1};
    if (const auto it = m_vistos.constFind(arquivo); it != m_vistos.cend() && *it == agora) return false;
    m_vistos[arquivo] = agora;
    return true;
}

const QVariantMap &Steam::lerApp(const QString &arquivo)
{
    const QFileInfo f(arquivo);
    Lido &l = m_lidos[arquivo];
    if (const qint64 q = versaoDe(arquivo); l.quando != q || l.tamanho != f.size()) {
        l.quando = q;
        l.tamanho = f.size();
        const QVariantMap a = Vdf::ler(arquivo)["appstate"].toMap();
        l.dados.clear();
        for (const char *c : {"appid", "name", "installdir", "stateflags", "bytestodownload", "bytesdownloaded", "bytestostage", "bytesstaged", "lastplayed"}) if (a.contains(c)) l.dados[c] = a[c];
    }
    return l.dados;
}

bool Steam::andando(const QVariantMap &a)
{
    // EAppState: 512 = pausado; 256, 1024 e os maiores = trabalhando agora.
    const int e = a["stateflags"].toInt();
    return !(e & 512) && (e & (256 | 1024 | 0x7f0000));
}

void Steam::lerUso()
{
    const QString contas_ = m_raiz + "/config/loginusers.vdf";
    const bool outra = mudouArquivo(contas_);
    if (!outra && !m_conta.isEmpty() && !mudouArquivo(m_raiz + "/userdata/" + m_conta + "/config/localconfig.vdf")) return;
    m_uso.clear();
    m_grade.clear();
    m_conta.clear();
    m_usuario.clear();
    // Conta usada por último. A pasta usa o número curto (SteamID64 menos uma constante).
    QString conta;
    const QVariantMap usuarios = Vdf::ler(m_raiz + "/config/loginusers.vdf")["users"].toMap();
    for (auto it = usuarios.begin(); it != usuarios.end(); ++it)
        if (conta.isEmpty() || it->toMap()["mostrecent"].toString() == "1")
            { conta = QString::number(it.key().toULongLong() - 76561197960265728ULL); m_usuario = it->toMap()["personaname"].toString(); }
    if (conta.isEmpty() || !QFileInfo::exists(m_raiz + "/userdata/" + conta)) {
        const QStringList contas = QDir(m_raiz + "/userdata").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        conta.clear();
        for (const QString &c : contas)
            if (c != "0" && conta.isEmpty()) conta = c;
    }
    if (conta.isEmpty()) return;
    m_conta = conta;
    mudouArquivo(m_raiz + "/userdata/" + conta + "/config/localconfig.vdf");
    m_grade = m_raiz + "/userdata/" + conta + "/config/grid";
    const QVariantMap apps = Vdf::ler(m_raiz + "/userdata/" + conta + "/config/localconfig.vdf")["userlocalconfigstore"]
                                 .toMap()["software"].toMap()["valve"].toMap()["steam"].toMap()["apps"].toMap();
    for (auto it = apps.begin(); it != apps.end(); ++it) {
        const QVariantMap a = it->toMap();
        m_uso.insert(it.key().toUInt(), {a["lastplayed"].toLongLong() * 1000, a["playtime"].toInt()});
    }
}

void Steam::atualizar()
{
    const QStringList cmdFixo = m_comando;
    achar();
    if (m_comando.isEmpty()) m_comando = cmdFixo;
    m_bibliotecas.clear();
    m_manifestos.clear();
    if (m_raiz.isEmpty()) { m_conta.clear(); m_usuario.clear(); }
    const auto antes = std::exchange(m_baixando, {});
    const QList<JogoSteam> jogosAntes = std::exchange(m_jogos, {});
    m_andando = false;
    QSet<quint32> tinha;
    for (const JogoSteam &j : jogosAntes) tinha.insert(j.appid);
    if (!m_raiz.isEmpty()) {
        QStringList pastas{m_raiz};
        const QVariantMap lib = Vdf::ler(m_raiz + "/steamapps/libraryfolders.vdf")["libraryfolders"].toMap();
        for (const QVariant &v : lib) {
            const QString p = QFileInfo(v.toMap()["path"].toString()).canonicalFilePath();
            if (!p.isEmpty() && !pastas.contains(p)) pastas << p;  // disco desconectado: ignora
        }
        lerUso();
        const auto &uso = m_uso;
        const QString &grade = m_grade;
        const QVariantMap mapa = Vdf::ler(m_raiz + "/config/config.vdf")["installconfigstore"].toMap()["software"]
                                     .toMap()["valve"].toMap()["steam"].toMap()["compattoolmapping"].toMap();
        const QString cache = m_raiz + "/appcache/librarycache";
        QStringList vigiar;
        for (const QString &p : std::as_const(pastas)) {
            const QDir apps(p + "/steamapps");
            if (!apps.exists()) continue;
            m_bibliotecas << apps.filePath("common");
            vigiar << apps.path();
            for (const QString &arq : apps.entryList({"appmanifest_*.acf"}, QDir::Files)) {
                const QVariantMap &a = lerApp(apps.filePath(arq));
                JogoSteam j;
                j.appid = a["appid"].toUInt();
                j.nome = a["name"].toString();
                j.pasta = apps.filePath("common/" + a["installdir"].toString());
                const bool instalado = a["stateflags"].toInt() & 4;
                // 1026: atualização começada. O andamento parte dos bytes que a Steam anota.
                const double total = a["bytestodownload"].toDouble(), feito = a["bytesdownloaded"].toDouble();
                if (j.appid && ((a["stateflags"].toInt() != 4 && total > 0 && (feito < total || andando(a))) || !instalado)) {
                    Medida &m = m_medidas[j.appid];
                    m.b.appid = j.appid;
                    m.b.nome = j.nome;
                    m.b.novo = !instalado && !tinha.contains(j.appid);
                    m_manifestos[j.appid] = apps.filePath(arq);
                    m_baixando[j.appid] = int(medir(j.appid, a));
                }
                m_andando |= andando(a);
                if (!j.appid || j.nome.isEmpty() || !instalado || ferramenta(j.appid, j.nome)) continue;
                const QString id = QString::number(j.appid);
                j.proton = !mapa[id].toMap()["name"].toString().isEmpty() || QFileInfo::exists(apps.filePath("compatdata/" + id));
                j.ultimoUso = std::max(uso.value(j.appid).first, a["lastplayed"].toLongLong() * 1000);
                j.minutos = uso.value(j.appid).second;
                j.atualizar = a["stateflags"].toInt() & 2;
                // A arte que o usuário escolheu na Steam vale mais que a oficial.
                if (!grade.isEmpty()) {
                    j.capa = primeiraImagem({grade + '/' + id + "p.png", grade + '/' + id + "p.jpg"});
                    j.heroi = primeiraImagem({grade + '/' + id + "_hero.png", grade + '/' + id + "_hero.jpg"});
                }
                // A busca abre várias pastas por jogo: guarda o que achou enquanto o arquivo existir.
                auto &arte = m_artes[j.appid];
                if (arte.first.isEmpty() || !QFileInfo::exists(arte.first)) arte.first = noCache(cache, j.appid, {"library_600x900", "library_capsule"});
                if (arte.second.isEmpty() || !QFileInfo::exists(arte.second)) arte.second = noCache(cache, j.appid, {"library_hero"});
                if (j.capa.isEmpty()) j.capa = arte.first;
                if (j.heroi.isEmpty()) j.heroi = arte.second;
                m_jogos.append(j);
            }
        }
        const QStringList antigas = m_vigia.directories();
        if (!antigas.isEmpty()) m_vigia.removePaths(antigas);
        if (!vigiar.isEmpty()) m_vigia.addPaths(vigiar);
    }
    // Saiu da lista e está instalado: terminou. Fora da lista dos instalados, foi cancelado.
    for (auto it = m_medidas.begin(); it != m_medidas.end();) {
        if (m_baixando.contains(it.key())) { ++it; continue; }
        const quint32 id = it.key();
        const bool ok = std::any_of(m_jogos.cbegin(), m_jogos.cend(), [id](const JogoSteam &j) { return j.appid == id; });
        if (ok && it->anotado >= 0 && (it->b.novo || it->b.estado == "baixando")) QMetaObject::invokeMethod(this, [this, n = it->b.nome, novo = it->b.novo] { emit baixou(n, novo); }, Qt::QueuedConnection);
        it = m_medidas.erase(it);
    }
    if (m_baixando.isEmpty()) m_progresso.stop(); else if (!m_progresso.isActive()) m_progresso.start();
    // Só avisa se algo que aparece na tela mudou: cada aviso refaz as listas da interface.
    const QString agora = m_raiz + '|' + m_comando.join(' ') + '|' + m_conta + '|' + m_usuario + '|' + m_bibliotecas.join('|');
    if (jogosAntes == m_jogos && QSet<quint32>(antes.keyBegin(), antes.keyEnd()) == QSet<quint32>(m_baixando.keyBegin(), m_baixando.keyEnd()) && m_assinatura == agora) {
        if (antes != m_baixando) emit baixandoMudou();
        return;
    }
    m_assinatura = agora;
    emit mudou();
}

// Bytes que o programa da Steam já gravou desde que abriu.
static qint64 gravadoPor(const QString &proc, qint64 pid)
{
    if (pid <= 0) return -1;
    QFile f(proc + '/' + QString::number(pid) + "/io");
    if (!f.open(QIODevice::ReadOnly)) return -1;
    for (const QByteArray &l : f.readAll().split('\n')) if (l.startsWith("write_bytes:")) return l.mid(12).trimmed().toLongLong();
    return -1;
}

static qint64 ocupado(const QString &pasta)
{
    qint64 n = 0;
    for (QDirIterator it(pasta, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();) {
        struct stat s;
        if (::lstat(QFile::encodeName(it.next()).constData(), &s) == 0) n += qint64(s.st_blocks) * 512;
    }
    return n;
}

double Steam::medir(quint32 id, const QVariantMap &a)
{
    Medida &m = m_medidas[id];
    const double total = a["bytestodownload"].toDouble(), disco = a["bytestostage"].toDouble() > 0 ? a["bytestostage"].toDouble() : total;
    const double anotado = total > 0 ? std::min(100.0, 100 * a["bytesdownloaded"].toDouble() / total) : 0;
    const bool anda = andando(a);
    const qint64 agora = QDateTime::currentMSecsSinceEpoch(), gravado = gravadoPor(m_proc, m_pid);
    if (m.total != total) { m.b.pct = 0; m.historia.clear(); m.reservado = false; m.disco = -1; }    // outra atualização
    if (m.total != total || m.anotado != anotado || (gravado >= 0 && gravado < m.gravado)) {
        m.base = std::max(anotado, m.total == total ? m.b.pct : 0.0);
        m.gravado = gravado;
        m.anotado = anotado;
    }
    m.total = total;
    double pct = std::max(anotado, m.b.pct);
    if (anda && total > 0 && disco > 0) {
        if (gravado >= 0 && m.gravado >= 0) pct = std::max(pct, std::min(99.0, m.base + 100 * double(gravado - m.gravado) / disco));
        // O tamanho da pasta serve quando o launcher abriu no meio do download.
        const QString pasta = QFileInfo(m_manifestos.value(id)).path() + "/downloading/" + QString::number(id);
        if (!m.reservado && agora >= m_folga.value(pasta)) {
            const qint64 d = ocupado(pasta), levou = QDateTime::currentMSecsSinceEpoch() - agora;
            if (levou > 40) m_folga[pasta] = agora + levou * 100;
            const double p = 100 * double(d) / disco;
            // Cresceu bem mais do que ela gravou, ou já está cheia com pouco baixado: é só espaço reservado.
            if ((m.disco >= 0 && gravado >= 0 && m.ultimo >= 0 && d - m.disco > 3 * (gravado - m.ultimo) / 2 + (64 << 20)) || (p > 97 && pct < 90)) m.reservado = true;
            else if (m.disco >= 0) pct = std::max(pct, std::min(99.0, p));
            m.disco = d;
        }
        m.ultimo = gravado;
    }
    m.b.pct = pct;
    m.b.total = total;
    m.b.estado = !m_aberta ? "fila" : anda ? "baixando" : a["stateflags"].toInt() & 512 ? "pausado" : "fila";
    m.historia << qMakePair(agora, pct);
    while (m.historia.size() > 2 && agora - m.historia.first().first > 24000) m.historia.removeFirst();
    const double s = (agora - m.historia.first().first) / 1000.0, avancou = pct - m.historia.first().second;
    m.b.velocidade = m.b.estado == "baixando" && s >= 3 && avancou > 0 ? avancou / 100 * total / s : 0;
    m.b.falta = m.b.velocidade > 0 ? int((100 - pct) / 100 * total / m.b.velocidade) : -1;
    return pct;
}

QList<Steam::Baixa> Steam::downloads() const
{
    QList<Baixa> l;
    for (auto it = m_medidas.cbegin(); it != m_medidas.cend(); ++it)
        // Uma atualização que a Steam só anotou para depois não é um download: não ocupa a tela.
        if (it->b.appid && (it->b.novo || it->b.estado == "baixando" || it->b.pct > 0) && !ferramenta(it->b.appid, it->b.nome)) l << it->b;
    std::sort(l.begin(), l.end(), [](const Baixa &a, const Baixa &b) { return a.estado != b.estado ? a.estado == "baixando" : a.appid < b.appid; });
    return l;
}

// Relê só os arquivos dos jogos que estão baixando. Se algum terminou, aí sim atualiza tudo.
void Steam::medirDownloads()
{
    bool andam = false, mudou = false;
    const QHash<quint32, QString> quais = m_manifestos;
    for (auto it = quais.cbegin(); it != quais.cend(); ++it) {
        const QVariantMap a = lerApp(it.value());
        andam |= andando(a);
        if (a.isEmpty() || a["stateflags"].toInt() == 4) { m_espera.start(); return; }
        const int pct = int(medir(it.key(), a));
        if (std::exchange(m_baixando[it.key()], pct) != pct) mudou = true;
    }
    m_andando = andam;
    if (mudou) emit baixandoMudou();
    emit medidasMudaram();
}

void Steam::verificarAberta()
{
    bool aberta = false;
    m_pid = 0;
    for (const QString &p : {m_casa + "/.steam/steam.pid", m_casa + "/.var/app/com.valvesoftware.Steam/.steam/steam.pid"}) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const qint64 pid = f.readAll().trimmed().toLongLong();
        // O arquivo sobra depois que a Steam fecha: confere se o processo é mesmo ela.
        if (Processos::vivo(pid) && Processos::nome(pid).startsWith("steam")) { aberta = true; m_pid = pid; }
    }
    // Primeira vez neste PC: a pasta dela e a conta aparecem enquanto está aberta, e ainda não há o que vigiar.
    if ((aberta || m_aberta) && m_conta.isEmpty()) atualizar();
    if (aberta == m_aberta) return;
    m_aberta = aberta;
    emit abertaMudou();
}
