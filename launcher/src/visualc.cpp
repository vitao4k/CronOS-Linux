#include "visualc.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <csignal>
#include <unistd.h>

// O programa e tudo o que ele abriu. Depois que ele termina, o número é 0, e o sinal iria para o próprio launcher.
static void encerrar(const QProcess *p, int sinal)
{
    if (const qint64 n = p ? p->processId() : 0; n > 1) ::kill(-pid_t(n), sinal);
}

VisualC::VisualC(const QString &cache, const QString &dados, const QProcessEnvironment &ambiente, QObject *pai)
    : QObject(pai), m_cache(cache + "/visualc"), m_arquivo(dados + "/visualc.json"), m_ambiente(ambiente), m_pacote(&VisualC::pacote), m_oficial(&VisualC::enderecoOficial), m_rede(new QNetworkAccessManager(this))
{
    m_downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QFile f(m_arquivo);
    if (f.open(QIODevice::ReadOnly)) for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll())["ignorados"].toArray()) m_ignorados.insert(v.toString());
}

VisualC::~VisualC()
{
    QThreadPool::globalInstance()->waitForDone(3000);
    if (m_processo) { m_processo->disconnect(this); encerrar(m_processo, SIGKILL); m_processo->waitForFinished(1000); }
}

void VisualC::guardar()
{
    QDir().mkpath(QFileInfo(m_arquivo).path());
    QSaveFile f(m_arquivo);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject{{"ignorados", QJsonArray::fromStringList(QStringList(m_ignorados.cbegin(), m_ignorados.cend()))}}).toJson()); f.commit(); }
}

bool VisualC::ignorado(const QString &id) const { return m_ignorados.contains(id); }
void VisualC::ignorar(const QString &id, bool sim)
{
    if (sim == m_ignorados.contains(id)) return;
    if (sim) m_ignorados.insert(id); else m_ignorados.remove(id);
    guardar();
    emit mudou();
}

// ---- O que o programa usa: a tabela de importação dele ----
VisualC::Programa VisualC::ler(const QString &arquivo)
{
    Programa r;
    QFile f(arquivo);
    if (!f.open(QIODevice::ReadOnly)) return r;
    // Só pedaços: há jogos com programas de centenas de megabytes.
    auto pedaco = [&](qint64 onde, qint64 n) { return onde >= 0 && onde + 1 < f.size() && f.seek(onde) ? f.read(n) : QByteArray(); };
    auto u16 = [](const QByteArray &b, qsizetype i) { return i >= 0 && i + 2 <= b.size() ? qFromLittleEndian<quint16>(b.constData() + i) : quint16(0); };
    auto u32 = [](const QByteArray &b, qsizetype i) { return i >= 0 && i + 4 <= b.size() ? qFromLittleEndian<quint32>(b.constData() + i) : quint32(0); };
    const QByteArray mz = pedaco(0, 64);
    if (!mz.startsWith("MZ")) return r;
    const qint64 pe = u32(mz, 60);
    const QByteArray c = pedaco(pe, 4 + 20 + 240);
    if (!c.startsWith(QByteArray("PE\0\0", 4))) return r;
    const int secoes = u16(c, 6), opcional = u16(c, 20), magico = u16(c, 24);
    if (magico != 0x10b && magico != 0x20b) return r;
    r.x64 = magico == 0x20b;
    r.ok = true;
    const qsizetype pastas = 24 + (r.x64 ? 112 : 96);
    if (opcional < (r.x64 ? 112 : 96) + 16) return r;
    const quint32 importa = u32(c, pastas + 8), atrasada = opcional >= pastas - 24 + 14 * 8 ? u32(c, pastas + 13 * 8) : 0;
    struct Secao { quint32 rva, tamanho, onde; };
    QList<Secao> l;
    const QByteArray t = pedaco(pe + 24 + opcional, qint64(std::min(secoes, 96)) * 40);
    for (qsizetype i = 0; i + 40 <= t.size(); i += 40) l << Secao{u32(t, i + 12), std::max(u32(t, i + 8), u32(t, i + 16)), u32(t, i + 20)};
    auto noArquivo = [&](quint32 rva) -> qint64 { for (const Secao &s : l) if (rva >= s.rva && rva - s.rva < s.tamanho) return qint64(s.onde) + (rva - s.rva); return -1; };
    // Tabela normal: 20 bytes por biblioteca, nome no byte 12. Tabela de carga atrasada: 32 bytes, nome no byte 4.
    for (const auto &[rva, passo, nome] : {std::tuple{importa, 20, 12}, std::tuple{atrasada, 32, 4}}) {
        if (!rva) continue;
        const QByteArray d = pedaco(noArquivo(rva), passo * 512);
        for (qsizetype i = 0; i + passo <= d.size(); i += passo) {
            const quint32 n = u32(d, i + nome);
            if (!n) break;
            const QByteArray texto = pedaco(noArquivo(n), 128);
            const QString b = QString::fromLatin1(texto.left(std::max<qsizetype>(0, texto.indexOf('\0')))).toLower();
            if (!b.isEmpty() && !r.bibliotecas.contains(b)) r.bibliotecas << b;
        }
    }
    return r;
}

QString VisualC::chaveDe(const QString &b, bool x64)
{
    // As versões de teste, com "d" no fim, não são distribuídas: um jogo que as pede está com defeito.
    static const QRegularExpression nome("^(?:msvcp|msvcr|vcruntime|concrt|vccorlib|vcomp|vcamp|mfc|atl)(90|100|110|120|140)(?:u|_[a-z0-9]+)*\\.dll$");
    const QString v = nome.match(b).captured(1);
    return v.isEmpty() ? QString() : (v == "140" ? "14" : v == "90" ? "9" : v.left(2)) + (x64 ? "-x64" : "-x86");
}

QStringList VisualC::precisa(const Local &l)
{
    // O programa do jogo e as bibliotecas ao lado dele. Na Unreal, o de verdade fica em Projeto/Binaries/Win64.
    QStringList pastas;
    auto por = [&](const QString &p) { if (!p.isEmpty() && !pastas.contains(p) && QFileInfo(p).isDir()) pastas << p; };
    if (!l.programa.isEmpty()) por(QFileInfo(l.programa).path());
    por(l.pasta);
    for (const QString &a : QDir(l.pasta).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        const QString d = l.pasta + '/' + a, n = a.toLower();
        if (n == "bin" || n == "bin64" || n == "x64" || n == "win64" || n == "binaries") { por(d); por(d + "/Win64"); por(d + "/x64"); }
        if (n != "engine") for (const char *b : {"/Binaries/Win64", "/Binaries/WinGDK"}) por(d + b);
    }
    static const QRegularExpression instaladores("(?:vc_?redist|dxsetup|unins|setup|crash|ue\\dprereq|dotnet|oalinst)", QRegularExpression::CaseInsensitiveOption);
    QSet<QString> r;
    int lidos = 0;
    for (const QString &p : std::as_const(pastas))
        for (const QFileInfo &a : QDir(p).entryInfoList({"*.exe", "*.dll"}, QDir::Files)) {
            if (instaladores.match(a.fileName()).hasMatch() || ++lidos > 400) continue;
            const QString n = a.fileName().toLower();
            if (!chaveDe(n, true).isEmpty()) continue;        // é uma das próprias bibliotecas, que o jogo trouxe
            const Programa x = ler(a.filePath());
            for (const QString &b : x.bibliotecas)
                // O jogo que traz a biblioteca junto não precisa dela no Windows.
                if (const QString c = chaveDe(b, x.x64); !c.isEmpty() && QDir(p).entryList({b}, QDir::Files).isEmpty()) r.insert(c);
        }
    QStringList o(r.cbegin(), r.cend());
    std::sort(o.begin(), o.end());
    return o;
}

// ---- O que o Windows do jogo já tem ----
bool VisualC::original(const QString &dll)
{
    QFile f(dll);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray c = f.read(128);
    return c.startsWith("MZ") && !c.contains("Wine builtin DLL") && !c.contains("Wine placeholder DLL");
}

bool VisualC::tem(const QString &windows, const QString &chave)
{
    const QString v = chave.section('-', 0, 0), w = windows + "/drive_c/windows";
    const bool x64 = chave.endsWith("x64"), so32 = !QFileInfo(w + "/syswow64").isDir();
    if (v == "9") {
        // A de 2008 fica em uma pasta com nome e versão.
        for (const QString &d : QDir(w + "/winsxs").entryList({QString(x64 ? "amd64" : "x86") + "_microsoft.vc90.crt_*"}, QDir::Dirs))
            if (original(w + "/winsxs/" + d + "/msvcr90.dll")) return true;
        return false;
    }
    const QString pasta = w + (x64 || so32 ? "/system32/" : "/syswow64/");
    return original(pasta + (v == "14" ? "vcruntime140.dll" : "msvcr" + v + "0.dll")) && original(pasta + "msvcp" + v + "0.dll");
}

void VisualC::procurar(const QString &id)
{
    const Local l = m_local ? m_local(id) : Local{};
    if (l.pasta.isEmpty() && l.programa.isEmpty()) { emit visto(id, {}, {}); return; }
    QThreadPool::globalInstance()->start([eu = QPointer<VisualC>(this), id, l] {
        QStringList faltam;
        for (const QString &c : precisa(l)) if (!tem(l.windows, c)) faltam << c;
        if (!eu) return;
        QMetaObject::invokeMethod(eu, [eu, id, faltam] {
            if (!eu) return;
            eu->m_faltam[id] = faltam;
            QStringList nomes;
            for (const QString &c : faltam) if (const QString n = pacote(c).nome.section(" (", 0, 0); !nomes.contains(n)) nomes << n;
            emit eu->visto(id, faltam, nomes.join(tr(" e ")));
        }, Qt::QueuedConnection);
    });
}

// ---- Instalar ----
// Endereços da própria Microsoft: learn.microsoft.com/cpp/windows/latest-supported-vc-redist
VisualC::Pacote VisualC::pacote(const QString &chave)
{
    const QString v = chave.section('-', 0, 0), a = chave.section('-', 1), fim = " (" + a + ")";
    const QStringList novo{"/install", "/quiet", "/norestart"};
    if (v == "14") return {chave, "Visual C++ 2015-2026" + fim, "https://aka.ms/vc14/vc_redist." + a + ".exe", novo, {"https://aka.ms/vs/17/release/vc_redist." + a + ".exe",
        // A versão 14.52, no endereço para onde os de cima levam.
        QString("https://download.visualstudio.microsoft.com/download/pr/78d061c5-9ef3-42ab-98ed-3309d1095dc4/") + (a == "x64" ? "9C02C9ED120F671B900E6B9471D890E3B2414117A7E53F4AE2E855466FA2B7C9" : "7B0117E6E20E9E349029C000A8A2715A52CF37C15B6BB697B2908E8BC7066CDF") + "/VC_redist." + a + ".exe"}};
    if (v == "12") return {chave, "Visual C++ 2013" + fim, "https://aka.ms/highdpimfc2013" + a + "enu", novo};
    if (v == "11") return {chave, "Visual C++ 2012" + fim, "https://download.microsoft.com/download/1/6/B/16B06F60-3B20-4FF2-B699-5E9B7962F9AE/VSU_4/vcredist_" + a + ".exe", novo};
    if (v == "10") return {chave, "Visual C++ 2010" + fim, "https://download.microsoft.com/download/1/6/5/165255E7-1014-4D0A-B094-B6A430A6BFFC/vcredist_" + a + ".exe", {"/q", "/norestart"}};
    if (v == "9") return {chave, "Visual C++ 2008" + fim, "https://download.microsoft.com/download/5/D/8/5D8C65CB-C849-4025-8E95-C3966CAFD8AE/vcredist_" + a + ".exe", {"/q"}};
    return {};
}

bool VisualC::enderecoOficial(const QUrl &u)
{
    const QString h = u.host().toLower();
    return u.scheme() == "https" && (h == "aka.ms" || h == "microsoft.com" || h.endsWith(".microsoft.com"));
}

// Um programa de Windows inteiro e com assinatura dentro. Evita abrir uma página de erro ou um arquivo pela metade.
bool VisualC::pareceInstalador(const QString &arquivo)
{
    QFile f(arquivo);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 1 << 20 || f.size() > 200 << 20) return false;
    const QByteArray c = f.read(4096);
    if (!c.startsWith("MZ") || c.size() < 1024) return false;
    const qsizetype pe = qFromLittleEndian<qint32>(c.constData() + 60);
    if (pe < 64 || pe + 300 > c.size() || c.mid(pe, 4) != QByteArray("PE\0\0", 4)) return false;
    const qsizetype pastas = pe + 24 + (qFromLittleEndian<quint16>(c.constData() + pe + 24) == 0x20b ? 112 : 96);
    // 5ª pasta: a assinatura digital, que fica no fim do arquivo.
    const qint64 onde = qFromLittleEndian<quint32>(c.constData() + pastas + 32), n = qFromLittleEndian<quint32>(c.constData() + pastas + 36);
    if (onde <= 0 || n <= 0 || onde + n > f.size() || !f.seek(onde)) return false;
    return f.read(n).contains("Microsoft Corporation");
}

bool VisualC::inteiro(const QString &arquivo)
{
    QFile f(arquivo);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 1 << 20 || f.size() > 200 << 20) return false;
    const QByteArray c = f.read(8192);
    const qsizetype pe = c.size() > 64 ? qFromLittleEndian<qint32>(c.constData() + 60) : 0;
    return c.startsWith("MZ") && pe >= 64 && c.mid(pe, 4) == QByteArray("PE\0\0", 4);
}

QStringList VisualC::trazidos(const Local &l, const QString &chave)
{
    const QString v = chave.section('-', 0, 0), a = chave.section('-', 1), ano = v == "12" ? "2013" : v == "11" ? "2012" : v == "10" ? "2010" : v == "9" ? "2008" : QString();
    if (l.pasta.isEmpty() || QFileInfo(l.pasta).canonicalFilePath() == QDir::homePath()) return {};
    const QRegularExpression nome("^vc_?redist[._-]?" + a + "\\.exe$", QRegularExpression::CaseInsensitiveOption);
    QList<QPair<qint64, QString>> r;
    int vistos = 0;
    for (QDirIterator it(l.pasta, {"vc*.exe", "VC*.exe"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext() && ++vistos < 200;) {
        const QString f = it.next(), pasta = QFileInfo(f).path().toLower();
        if (!nome.match(QFileInfo(f).fileName()).hasMatch()) continue;
        // Os de antes de 2015 têm todos o mesmo nome: a pasta diz o ano. A Steam os guarda em _CommonRedist/vcredist/<ano>.
        static const QRegularExpression numero("(?:^|[^0-9])(20[0-9]{2})(?:[^0-9]|$)");
        const int y = numero.match(pasta.mid(l.pasta.size())).captured(1).toInt();
        if (ano.isEmpty() ? (y && y < 2015) || (!y && !QFileInfo(f).fileName().contains("vc_redist", Qt::CaseInsensitive)) : y != ano.toInt()) continue;
        if (pareceInstalador(f)) r << qMakePair(qint64(y) * (1LL << 32) + QFileInfo(f).size(), f);
    }
    std::sort(r.begin(), r.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
    QStringList o;
    for (const auto &x : std::as_const(r)) o << x.second;
    return o;
}

void VisualC::dizer(const QString &t, int pct)
{
    if (m_calado) return;
    if (t == m_texto && pct == m_pct) return;
    m_texto = t;
    m_pct = pct;
    emit mudou();
}

void VisualC::instalar(const QString &id)
{
    if (instalando()) return;
    if (m_calado) cancelar();               // o que estava sendo adiantado dá lugar a quem está esperando
    m_fila = m_faltam.value(id);
    if (m_fila.isEmpty()) { emit terminou(id, true, {}); return; }
    m_id = id;
    m_nome = m_local ? m_local(id).nome : QString();
    m_total = int(m_fila.size());
    m_texto.clear();
    proximo();
}

void VisualC::proximo()
{
    if (m_fila.isEmpty()) { acabar(true, tr("Visual C++ instalado.")); return; }
    m_atual = m_pacote(m_fila.first());
    if (m_atual.url.isEmpty()) { acabar(false, tr("Não sei instalar esta versão do Visual C++.")); return; }
    m_motivo.clear();
    m_fontes.clear();
    // Primeiro o que não depende da internet: o já baixado, o que veio com o jogo e o que a pessoa deixou em Downloads.
    const QString nosso = m_cache + '/' + m_atual.chave + ".exe";
    if (inteiro(nosso)) m_fontes << Fonte{Fonte::Arquivo, nosso};
    if (!m_calado) {
        for (const QString &f : trazidos(m_local ? m_local(m_id) : Local{}, m_atual.chave)) m_fontes << Fonte{Fonte::Arquivo, f};
        if (m_atual.chave.startsWith("14-") && !m_downloads.isEmpty())
            for (const QFileInfo &f : QDir(m_downloads).entryInfoList({"vc_redist*" + m_atual.chave.mid(3) + "*.exe"}, QDir::Files, QDir::Time)) if (pareceInstalador(f.filePath())) m_fontes << Fonte{Fonte::Arquivo, f.filePath()};
    }
    for (const QString &u : QStringList{m_atual.url} + m_atual.outros) m_fontes << Fonte{Fonte::Qt, u};
    // Por fim, com outro programa: se o problema for a nossa forma de baixar, ele não o tem.
    if (!QStandardPaths::findExecutable("curl", m_ambiente.value("PATH").split(':')).isEmpty()) for (const QString &u : QStringList{m_atual.url} + m_atual.outros) m_fontes << Fonte{Fonte::Curl, u};
    tentar();
}

void VisualC::tentar()
{
    if (m_fontes.isEmpty()) {
        acabar(false, (m_motivo.isEmpty() ? tr("Não consegui baixar o instalador.") : m_motivo) + (m_atual.chave.startsWith("14-")
            ? "\n" + tr("Se continuar assim, baixe o VC_redist.%1.exe no site da Microsoft e deixe em Downloads: eu uso esse arquivo.").arg(m_atual.chave.mid(3)) : QString()));
        return;
    }
    const Fonte f = m_fontes.takeFirst();
    if (f.tipo == Fonte::Arquivo) { anotar("arquivo " + f.onde); rodar(m_atual, f.onde); }
    else if (!m_oficial(QUrl(f.onde))) { m_motivo = tr("O endereço do instalador não é da Microsoft."); tentar(); }
    else if (f.tipo == Fonte::Qt) baixar(f.onde);
    else comCurl(f.onde);
}

void VisualC::anotar(const QString &t)
{
    QDir().mkpath(m_cache);
    QFile f(m_cache + "/registro-download.txt");
    if (f.size() > 256 * 1024) f.remove();
    if (f.open(QIODevice::WriteOnly | QIODevice::Append)) f.write((QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm:ss ") + m_atual.chave + "  " + t + '\n').toUtf8());
}

// O que veio serve? temp: o arquivo baixado. motivo: vazio, ou por que a conexão falhou.
void VisualC::chegou(const QString &temp, const QString &motivo, const QString &detalhe)
{
    const auto limpar = qScopeGuard([&] { QFile::remove(temp); });
    QFile f(temp);
    const QByteArray comeco = f.open(QIODevice::ReadOnly) ? f.read(48) : QByteArray();
    const qint64 n = f.size();
    f.close();
    const bool serve = motivo.isEmpty() && inteiro(temp);
    anotar(QString("%1  %2 bytes, começa com %3  %4").arg(detalhe).arg(n).arg(QString::fromLatin1(comeco.left(16).toHex(' ')), serve ? "serve" : motivo.isEmpty() ? "não é um instalador" : motivo));
    if (serve) {
        const QString destino = m_cache + '/' + m_atual.chave + ".exe";
        QFile::remove(destino);
        if (QFile::rename(temp, destino)) { rodar(m_atual, destino); return; }
        m_motivo = tr("Não consegui gravar o instalador no disco.");
    } else if (motivo.isEmpty() || m_motivo.isEmpty())      // o que chegou diz mais do que uma conexão que falhou depois
        m_motivo = !motivo.isEmpty() ? motivo
        : comeco.trimmed().startsWith('<') ? tr("O site da Microsoft mandou uma página no lugar do instalador.")
        : n < 1 << 20 ? tr("O instalador chegou incompleto (%1 KB).").arg(n / 1024) : tr("O que chegou da Microsoft não é um instalador.");
    tentar();
}

void VisualC::baixar(const QString &url)
{
    dizer(tr("Baixando %1 da Microsoft").arg(m_atual.nome), 0);
    QDir().mkpath(m_cache);
    QNetworkRequest r{QUrl(url)};
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    r.setTransferTimeout(30000);
    r.setHeader(QNetworkRequest::UserAgentHeader, NOME_SISTEMA "-Launcher/" VERSAO_SISTEMA);
    r.setRawHeader("Accept-Encoding", "identity");      // o arquivo como ele é, sem compactação no caminho
    r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    QNetworkReply *b = m_baixa = m_rede->get(r);
    auto *f = new QFile(m_cache + "/baixando-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".exe", b);
    if (!f->open(QIODevice::WriteOnly | QIODevice::Truncate)) { b->abort(); b->deleteLater(); acabar(false, tr("Não consegui gravar o instalador no disco.")); return; }
    connect(b, &QNetworkReply::redirected, this, [this, b](const QUrl &para) { if (m_oficial(para)) emit b->redirectAllowed(); else { b->setProperty("fora", para.host()); b->abort(); } });
    connect(b, &QNetworkReply::readyRead, this, [b, f] { if (f->write(b->readAll()) < 0 || f->size() > 200 << 20) b->abort(); });
    connect(b, &QNetworkReply::downloadProgress, this, [this](qint64 feito, qint64 total) { if (total > 0) dizer(tr("Baixando %1 da Microsoft").arg(m_atual.nome), int(100 * feito / total)); });
    connect(b, &QNetworkReply::finished, this, [this, b, f] {
        b->deleteLater();
        if (m_baixa != b || m_id.isEmpty()) { f->remove(); return; }             // cancelado
        m_baixa = nullptr;
        const int s = b->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (b->error() == QNetworkReply::NoError) f->write(b->readAll());
        f->close();
        const qint64 anunciado = b->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        const QString fora = b->property("fora").toString();
        const QString motivo = !fora.isEmpty() ? tr("O endereço da Microsoft levou para outro site (%1).").arg(fora) : b->error() != QNetworkReply::NoError || s != 200
            ? (s >= 400 ? tr("A Microsoft não entregou o instalador (erro %1).").arg(s) : tr("Não consegui baixar o instalador. Confira a internet."))
            : anunciado > 0 && f->size() != anunciado ? tr("O instalador chegou incompleto.") : QString();
        chegou(f->fileName(), motivo, QString("%1 -> %2  HTTP %3  %4  anunciado %5  %6").arg(b->request().url().toString(), b->url().toString()).arg(s).arg(b->header(QNetworkRequest::ContentTypeHeader).toString()).arg(anunciado).arg(b->errorString()));
    });
}

void VisualC::comCurl(const QString &url)
{
    dizer(tr("Baixando %1 da Microsoft").arg(m_atual.nome), -1);
    const QString temp = m_cache + "/baixando-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".exe";
    auto *q = new QProcess(this);
    m_processo = q;
    q->setProcessEnvironment(m_ambiente);
    q->setChildProcessModifier([] { ::setsid(); });
    connect(q, &QProcess::errorOccurred, this, [this, q](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { q->deleteLater(); if (!m_id.isEmpty()) tentar(); } });
    connect(q, &QProcess::finished, this, [this, q, temp, url](int c) {
        q->deleteLater();
        if (m_id.isEmpty() || m_processo != q) { QFile::remove(temp); return; }
        const QString final = QString::fromUtf8(q->readAllStandardOutput()).trimmed();
        chegou(temp, c ? tr("Não consegui baixar o instalador. Confira a internet.") : m_oficial(QUrl(final)) ? QString() : tr("O endereço da Microsoft levou para outro site (%1).").arg(QUrl(final).host()),
               QString("curl %1 -> %2  saída %3  %4").arg(url, final).arg(c).arg(QString::fromUtf8(q->readAllStandardError()).simplified().left(200)));
    });
    q->start("curl", {"-fsSL", "--proto", "=https", "--proto-redir", "=https", "--max-redirs", "8", "--connect-timeout", "20", "--max-time", "600", "--max-filesize", "209715200", "-o", temp, "-w", "%{url_effective}", url});
}

// O Wine tem imitações destas bibliotecas e pode preferi-las. Com as da Microsoft instaladas, valem as dela.
QString VisualC::preferencia(const QString &windows)
{
    return tem(windows, "14-x64") || tem(windows, "14-x86")
        ? QStringLiteral("concrt140,msvcp140,msvcp140_1,msvcp140_2,msvcp140_atomic_wait,msvcp140_codecvt_ids,vcamp140,vccorlib140,vcomp140,vcruntime140,vcruntime140_1=n,b") : QString();
}

void VisualC::adiantar()
{
    if (!m_id.isEmpty()) return;
    m_fila.clear();
    for (const char *c : {"14-x64", "14-x86"}) if (!inteiro(m_cache + '/' + c + ".exe")) m_fila << c;
    if (m_fila.isEmpty()) return;
    m_calado = true;
    m_id = "adiantar";
    proximo();
}

void VisualC::rodar(const Pacote &p, const QString &instalador)
{
    if (m_calado) { m_fila.removeFirst(); proximo(); return; }       // era só para deixar pronto
    const Comando c = m_proton ? m_proton(m_id) : Comando{};
    if (!c.erro.isEmpty() || c.partes.isEmpty()) { acabar(false, c.erro.isEmpty() ? tr("Falta o Proton.") : c.erro); return; }
    dizer(tr("Instalando %1. Na primeira vez, o Proton também se prepara.").arg(p.nome), -1);
    if (!c.prefixo.isEmpty()) QDir().mkpath(c.prefixo);
    QProcessEnvironment e = m_ambiente;
    for (const auto &[k, v] : c.ambiente) e.insert(k, v);
    m_processo = new QProcess(this);
    m_processo->setProcessEnvironment(e);
    m_processo->setWorkingDirectory(m_cache);
    m_processo->setStandardInputFile(QProcess::nullDevice());
    m_processo->setStandardOutputFile(m_cache + "/registro.txt");
    m_processo->setStandardErrorFile(m_cache + "/registro.txt", QIODevice::Append);
    m_processo->setChildProcessModifier([] { ::setsid(); });
    QProcess *q = m_processo;
    auto *limite = new QTimer(q);
    limite->setSingleShot(true);
    connect(limite, &QTimer::timeout, q, [q] { encerrar(q, SIGKILL); });
    limite->start(10 * 60 * 1000);
    connect(q, &QProcess::errorOccurred, this, [this, q](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { q->deleteLater(); if (!m_id.isEmpty()) acabar(false, tr("Não consegui abrir o Proton.")); } });
    connect(q, &QProcess::finished, this, [this, q, p, instalador](int codigo) {
        q->deleteLater();
        if (m_id.isEmpty() || m_processo != q) return;
        // O código de saída varia: 3010 pede para reiniciar, 1638 diz que há uma mais nova. Vale o que ficou no Windows do jogo.
        const QString windows = m_local ? m_local(m_id).windows : QString();
        anotar(QString("instalador terminou com %1: %2").arg(codigo).arg(tem(windows, p.chave) ? "instalado" : "não instalou"));
        if (!tem(windows, p.chave)) {
            m_motivo = tr("O instalador do %1 terminou sem instalar (código %2).").arg(p.nome).arg(codigo);
            // Um estragado, ou velho demais para este jogo: vale tentar outro, uma vez. Baixar tudo de novo várias vezes, não.
            const bool deFora = !m_fontes.isEmpty() && instalador != m_cache + '/' + p.chave + ".exe";
            if (deFora) tentar(); else { m_fontes.clear(); acabar(false, m_motivo); }
            return;
        }
        m_faltam[m_id].removeAll(p.chave);
        m_fila.removeFirst();
        proximo();
    });
    q->start(c.partes.first(), c.partes.mid(1) + QStringList{instalador} + p.argumentos);
}

void VisualC::acabar(bool ok, const QString &texto)
{
    const QString id = std::exchange(m_id, {});
    const bool calado = std::exchange(m_calado, false);
    m_fila.clear();
    m_fontes.clear();
    m_texto.clear();
    m_pct = -1;
    emit mudou();
    if (!id.isEmpty() && !calado) emit terminou(id, ok, texto);
}

void VisualC::cancelar()
{
    if (m_id.isEmpty()) return;
    const QString id = std::exchange(m_id, {});
    const bool calado = std::exchange(m_calado, false);
    m_fila.clear();
    m_fontes.clear();
    if (m_baixa) m_baixa->abort();
    if (m_processo) { encerrar(m_processo, SIGTERM); m_processo = nullptr; }
    m_texto.clear();
    emit mudou();
    if (!calado) emit terminou(id, false, {});
}
