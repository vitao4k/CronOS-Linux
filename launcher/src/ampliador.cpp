#include "ampliador.h"
#include <QCryptographicHash>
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
#include <QThread>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

Ampliador::Ampliador(const QString &dados, QObject *pai) : QObject(pai), m_dados(dados), m_rede(new QNetworkAccessManager(this))
{
    QFile f(m_dados + "/fsr4.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const QVariantMap m = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    m_ligados = m["jogos"].toMap();
    m_marca = m["marca"].toBool();
}

void Ampliador::guardar()
{
    QSaveFile f(m_dados + "/fsr4.json");
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject::fromVariantMap({{"jogos", m_ligados}, {"marca", m_marca}})).toJson()); f.commit(); }
}

Ampliador::Local Ampliador::local(const QString &id) const
{
    if (m_locais) for (const Local &l : m_locais()) if (l.id == id) return l;
    return {};
}

bool Ampliador::rdna4(const QString &p) { static const QRegularExpression r("\\bRX\\s*90[5-9]0", QRegularExpression::CaseInsensitiveOption); return p.contains(r) || p.contains("gfx12", Qt::CaseInsensitive); }

// ---- Quais jogos servem ----
static bool exe64(const QString &arq)
{
    QFile f(arq);
    if (!f.open(QIODevice::ReadOnly) || f.read(2) != "MZ" || !f.seek(0x3c)) return false;
    const QByteArray p = f.read(4);
    if (p.size() < 4 || !f.seek(uchar(p[0]) | uchar(p[1]) << 8 | uchar(p[2]) << 16)) return false;
    return f.read(6) == QByteArray("PE\0\0\x64\x86", 6);
}

Ampliador::Analise Ampliador::analisar(const QString &pasta)
{
    static const QStringList anti{"easyanticheat", "battleye", "beclient", "beservice", "anticheat", "anti-cheat", "start_protected_game", "gameguard", "nprotect", "punkbuster", "equ8", "xigncode", "vgk."};
    static const QStringList fora{"unins", "setup", "install", "crash", "redist", "vcredist", "dxsetup", "launcher", "helper", "report", "unitycrash", "prereq", "cefprocess", "subprocess", "benchmark"};
    Analise a;
    QString maior, unreal;
    qint64 tamanho = 0;
    int n = 0;
    for (QDirIterator it(pasta, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext() && n < 300000; ++n) {
        it.next();
        const QString nome = it.fileName().toLower();
        for (const QString &x : anti) if (nome.contains(x)) { a.bloqueio = it.fileName(); return a; }
        if (nome == "nvngx_dlss.dll") a.entrada = "DLSS";
        else if (a.entrada.isEmpty() && nome.startsWith("amd_fidelityfx_") && nome.endsWith("dx12.dll")) a.entrada = "FSR 3";
        else if (a.entrada.isEmpty() && nome.startsWith("ffx_fsr2_api") && nome.endsWith(".dll")) a.entrada = "FSR 2";
        else if (a.entrada.isEmpty() && nome == "libxess.dll") a.entrada = "XeSS";
        else if (nome.endsWith(".exe")) {
            const QFileInfo f = it.fileInfo();
            if (nome.endsWith("-shipping.exe") && !f.path().contains("/Engine/")) unreal = f.filePath();
            if (f.size() > tamanho && std::none_of(fora.cbegin(), fora.cend(), [&](const QString &x) { return nome.contains(x); })) { tamanho = f.size(); maior = f.filePath(); }
        }
    }
    // Precisa ficar ao lado do programa que desenha o jogo. Na Unreal, ele não é o da pasta principal.
    const QString exe = unreal.isEmpty() ? maior : unreal;
    if (!exe.isEmpty() && exe64(exe)) a.pasta = QFileInfo(exe).path();
    return a;
}

void Ampliador::procurar(bool deNovo)
{
    if (m_procurando || !m_locais) return;
    // Os mesmos jogos de antes: não lê o disco outra vez.
    QStringList ids;
    for (const Local &l : m_locais()) ids << l.id + l.pasta;
    if (!deNovo && ids == m_olhados) return;
    m_olhados = ids;
    m_procurando = true;
    avisar();
    const QList<Local> l = m_locais();
    auto saida = std::make_shared<QVariantList>();
    // Desligar funciona mesmo que o jogo tenha mudado: por isso os ligados não dependem da análise.
    QThread *t = QThread::create([l, saida, ligados = m_ligados] {
        for (const Local &j : l) {
            if (ligados.contains(j.id)) { *saida << QVariantMap{{"id", j.id}, {"nome", j.nome}, {"estado", "ligado"}, {"entrada", ligados[j.id].toMap()["entrada"]}}; continue; }
            if (j.pasta.isEmpty()) continue;
            const Analise a = analisar(j.pasta);
            if (!a.bloqueio.isEmpty()) *saida << QVariantMap{{"id", j.id}, {"nome", j.nome}, {"estado", "anticheat"}, {"entrada", ""}};
            else if (a.compativel()) *saida << QVariantMap{{"id", j.id}, {"nome", j.nome}, {"estado", "pode"}, {"entrada", a.entrada}};
        }
    });
    t->setParent(this);
    connect(t, &QThread::finished, this, [this, t, saida] {
        t->deleteLater();
        std::sort(saida->begin(), saida->end(), [](const QVariant &a, const QVariant &b) {
            const QVariantMap x = a.toMap(), y = b.toMap();
            if ((x["estado"] == "anticheat") != (y["estado"] == "anticheat")) return y["estado"] == "anticheat";
            return QString::localeAwareCompare(x["nome"].toString(), y["nome"].toString()) < 0;
        });
        m_jogos = *saida;
        m_procurando = false;
        avisar();
    });
    t->start(QThread::LowPriority);
}

// ---- Baixar ----
QString Ampliador::extrair(const QString &arquivo, const QString &destino)
{
    std::unique_ptr<archive, decltype(&archive_read_free)> a(archive_read_new(), archive_read_free);
    archive_read_support_format_7zip(a.get());
    archive_read_support_format_zip(a.get());
    archive_read_support_filter_all(a.get());
    if (archive_read_open_filename(a.get(), QFile::encodeName(arquivo).constData(), 1 << 18) != ARCHIVE_OK) return QString::fromUtf8(archive_error_string(a.get()));
    archive_entry *e = nullptr;
    int r;
    qint64 total = 0;
    while ((r = archive_read_next_header(a.get(), &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        const char *cru = archive_entry_pathname_utf8(e);
        const QString nome = QDir::cleanPath(QString::fromUtf8(cru ? cru : archive_entry_pathname(e)).replace('\\', '/'));
        // Nada sai da pasta de destino, e só arquivos comuns entram.
        if (nome.isEmpty() || nome.startsWith('/') || nome == ".." || nome.startsWith("../") || nome.contains(':')) return QStringLiteral("nome inválido no pacote");
        if (archive_entry_filetype(e) != AE_IFREG) continue;
        const QString alvo = destino + '/' + nome;
        QDir().mkpath(QFileInfo(alvo).path());
        QFile f(alvo);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return f.errorString();
        QByteArray b(1 << 17, Qt::Uninitialized);
        la_ssize_t n;
        while ((n = archive_read_data(a.get(), b.data(), size_t(b.size()))) > 0) {
            if ((total += n) > 1LL << 30) return QStringLiteral("pacote grande demais");
            if (f.write(b.constData(), n) != n) return f.errorString();
        }
        if (n < 0) return QString::fromUtf8(archive_error_string(a.get()));
    }
    return r == ARCHIVE_EOF ? QString() : QString::fromUtf8(archive_error_string(a.get()));
}

void Ampliador::baixar(std::function<void(const QString &)> pronto)
{
    if (QFile::exists(pacote() + "/OptiScaler.dll")) { pronto({}); return; }
    if (m_pct >= 0) { pronto(tr("O OptiScaler ainda está baixando.")); return; }
    m_pct = 0;
    avisar();
    auto fim = [this, pronto](const QString &e) { m_pct = -1; avisar(); pronto(e); };
    auto pedido = [](const QUrl &u) {
        QNetworkRequest p(u);
        p.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        p.setTransferTimeout(30000);
        p.setRawHeader("User-Agent", NOME_SISTEMA "-Launcher");
        return p;
    };
    // O GitHub informa a soma de cada arquivo. Sem ela, não instala.
    QNetworkReply *info = m_rede->get(pedido(QUrl(QString("https://api.github.com/repos/optiscaler/OptiScaler/releases/tags/v%1").arg(VERSAO))));
    connect(info, &QNetworkReply::finished, this, [this, info, fim, pedido] {
        info->deleteLater();
        QString url, soma;
        for (const QJsonValue &v : QJsonDocument::fromJson(info->readAll())["assets"].toArray())
            if (const QString n = v["name"].toString(); n.startsWith("Optiscaler_", Qt::CaseInsensitive) && n.endsWith(".7z")) { url = v["browser_download_url"].toString(); soma = v["digest"].toString(); }
        if (!url.startsWith("https://github.com/optiscaler/OptiScaler/releases/download/", Qt::CaseInsensitive) || !soma.startsWith("sha256:")) {
            fim(info->error() == QNetworkReply::NoError ? tr("O GitHub não informou o pacote do OptiScaler.") : tr("Não consegui falar com o GitHub. Confira a internet."));
            return;
        }
        QDir().mkpath(m_dados + "/optiscaler");
        auto arq = std::make_shared<QFile>(m_dados + "/optiscaler/baixando.7z");
        if (!arq->open(QIODevice::WriteOnly | QIODevice::Truncate)) { fim(arq->errorString()); return; }
        auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
        QNetworkReply *r = m_rede->get(pedido(QUrl(url)));
        connect(r, &QNetworkReply::readyRead, this, [r, arq, hash] { const QByteArray b = r->readAll(); hash->addData(b); arq->write(b); if (arq->size() > 400LL << 20) r->abort(); });
        connect(r, &QNetworkReply::downloadProgress, this, [this](qint64 n, qint64 t) { if (const int p = t > 0 ? int(n * 99 / t) : 0; p != m_pct) { m_pct = p; avisar(); } });
        connect(r, &QNetworkReply::finished, this, [this, r, arq, hash, soma, fim] {
            r->deleteLater();
            arq->close();
            const auto apagar = qScopeGuard([&] { arq->remove(); });
            if (r->error() != QNetworkReply::NoError) { fim(tr("O download do OptiScaler falhou: %1").arg(r->errorString())); return; }
            if (hash->result().toHex() != soma.mid(7).toLatin1().toLower()) { fim(tr("O arquivo do OptiScaler chegou diferente do original e foi apagado. Tente de novo.")); return; }
            const QString temp = pacote() + ".novo";
            QDir(temp).removeRecursively();
            QString e = extrair(arq->fileName(), temp);
            if (e.isEmpty() && !QFile::exists(temp + "/OptiScaler.dll")) e = tr("o pacote mudou de formato");
            if (e.isEmpty()) { QDir(pacote()).removeRecursively(); if (!QDir().rename(temp, pacote())) e = tr("sem espaço ou sem permissão"); }
            if (!e.isEmpty()) QDir(temp).removeRecursively();
            fim(e.isEmpty() ? QString() : tr("Não consegui abrir o pacote do OptiScaler: %1").arg(e));
        });
    });
}

// ---- Instalar em um jogo ----
QByteArray Ampliador::editarIni(QByteArray ini, const QList<QPair<QByteArray, QByteArray>> &valores)
{
    const bool crlf = ini.contains("\r\n");
    QList<QByteArray> l = ini.split('\n');
    for (QByteArray &x : l) {
        const QByteArray t = x.trimmed();
        for (const auto &[c, v] : valores) if (t.startsWith(c + '=')) x = c + '=' + v + (crlf ? "\r" : "");
    }
    return l.join('\n');
}

static QList<QPair<QByteArray, QByteArray>> ajustes(const QString &placa, bool marca)
{
    // fsr31 também cobre o FSR 4. O índice 0 é o mais novo que a placa aceita.
    QList<QPair<QByteArray, QByteArray>> l{{"Dx12Upscaler", "fsr31"}, {"Dx11Upscaler", "fsr31_12"}, {"VulkanUpscaler", "fsr31_12"}, {"UpscalerIndex", "0"}, {"Fsr4Update", "true"},
                                           {"Fsr4EnableWatermark", marca ? "true" : "auto"}, {"CheckForUpdate", "false"}};
    // Fora da RDNA 4, o modelo leve (INT8 Lite). Na BC-250, que não se apresenta como APU, ele precisa ser pedido.
    if (!Ampliador::rdna4(placa)) l.append(qMakePair(QByteArray("Fsr4ForceEnableInt8"), QByteArray("3")));
    return l;
}

QString Ampliador::instalar(const QString &pacote, const QString &pasta, const QString &placa, bool marca, QVariantMap &registro)
{
    QString dll;
    for (const char *d : {"dxgi", "winmm", "version"}) if (!QFile::exists(pasta + '/' + d + ".dll")) { dll = d; break; }
    if (dll.isEmpty()) return tr("Este jogo já tem outros programas instalados nele.");
    QVariantList arquivos;
    QString erro;
    for (QDirIterator it(pacote, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        it.next();
        QString rel = QDir(pacote).relativeFilePath(it.filePath());
        const QString n = rel.toLower();
        if (n.startsWith("setup_") || n.startsWith("!!") || n.endsWith(".bat") || n.endsWith(".sh") || n.endsWith(".md") || n.endsWith(".txt")) continue;
        if (n == "optiscaler.dll") rel = dll + ".dll";
        const QString alvo = pasta + '/' + rel, copia = alvo + ".antes-do-cronos";
        const bool havia = QFile::exists(alvo);
        QDir().mkpath(QFileInfo(alvo).path());
        if (havia && !QFile::exists(copia) && !QFile::rename(alvo, copia)) { erro = alvo; break; }
        if (havia) QFile::remove(alvo);
        arquivos << QVariantMap{{"arquivo", alvo}, {"havia", havia}};
        if (!QFile::copy(it.filePath(), alvo)) { erro = alvo; break; }
        QFile::setPermissions(alvo, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    }
    registro = {{"dll", dll}, {"pasta", pasta}, {"arquivos", arquivos}, {"versao", VERSAO}};
    if (erro.isEmpty()) {
        QFile f(pasta + "/OptiScaler.ini");
        if (!f.open(QIODevice::ReadOnly)) erro = f.fileName();
        else {
            const QByteArray novo = editarIni(f.readAll(), ajustes(placa, marca));
            f.close();
            QSaveFile s(f.fileName());
            if (!s.open(QIODevice::WriteOnly) || s.write(novo) < 0 || !s.commit()) erro = f.fileName();
        }
    }
    if (erro.isEmpty()) return {};
    remover(registro);
    return tr("Não consegui gravar em %1.").arg(erro);
}

bool Ampliador::remover(const QVariantMap &r)
{
    bool ok = true;
    QStringList pastas;
    for (const QVariant &v : r["arquivos"].toList()) {
        const QString a = v.toMap()["arquivo"].toString(), copia = a + ".antes-do-cronos";
        if (QFile::exists(a)) ok &= QFile::remove(a);
        if (v.toMap()["havia"].toBool() && QFile::exists(copia)) ok &= QFile::rename(copia, a);
        if (const QString p = QFileInfo(a).path(); p != r["pasta"].toString() && !pastas.contains(p)) pastas << p;
    }
    for (const char *x : {"OptiScaler.log", "fakenvapi.log"}) QFile::remove(r["pasta"].toString() + '/' + x);
    std::sort(pastas.begin(), pastas.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
    for (const QString &p : std::as_const(pastas)) QDir().rmdir(p);      // só as que ficaram vazias
    return ok;
}

// O Wine só usa a DLL da pasta do jogo se for avisado. No registro vale também para jogos abertos pela Steam.
QByteArray Ampliador::editarRegistro(const QByteArray &reg, const QString &dll, bool ligar)
{
    QList<QByteArray> l = reg.split('\n');
    const QByteArray chave = '"' + dll.toLatin1() + "\"=";
    qsizetype secao = -1;
    for (qsizetype i = 0; i < l.size(); ++i) {
        if (l[i].startsWith("[Software\\\\Wine\\\\DllOverrides]")) { secao = i; continue; }
        if (secao < 0) continue;
        if (l[i].startsWith('[')) break;
        if (l[i].startsWith(chave)) { l.removeAt(i); break; }
    }
    if (!ligar) return l.join('\n');
    if (secao < 0) {
        while (!l.isEmpty() && l.last().isEmpty()) l.removeLast();
        l << QByteArray() << "[Software\\\\Wine\\\\DllOverrides]";
        secao = l.size() - 1;
        l << QByteArray();
    }
    qsizetype i = secao + 1;
    while (i < l.size() && l[i].startsWith('#')) ++i;
    l.insert(i, chave + "\"native,builtin\"");
    return l.join('\n');
}

bool Ampliador::noRegistro(const QString &windows, const QString &dll, bool ligar)
{
    for (const char *p : {"/user.reg", "/pfx/user.reg"}) {
        QFile f(windows + p);
        if (!f.open(QIODevice::ReadOnly) || !f.peek(4).startsWith("WINE")) continue;
        const QByteArray antes = f.readAll(), depois = editarRegistro(antes, dll, ligar);
        f.close();
        if (antes == depois) return true;
        QSaveFile s(f.fileName());
        return s.open(QIODevice::WriteOnly) && s.write(depois) == depois.size() && s.commit();
    }
    return false;
}

void Ampliador::ligar(const QString &id)
{
    baixar([this, id](const QString &e) { if (e.isEmpty()) instalarEm(id); else emit terminou(e, true); });
}

void Ampliador::instalarEm(const QString &id)
{
    const Local l = local(id);
    const Analise a = analisar(l.pasta);
    if (!a.bloqueio.isEmpty()) { emit terminou(tr("%1 tem anti-cheat. Usar o FSR 4 nele poderia banir a sua conta.").arg(l.nome), true); return; }
    if (!a.compativel()) { emit terminou(tr("%1 não tem DLSS, FSR 2, FSR 3 nem XeSS para aproveitar.").arg(l.nome), true); return; }
    QVariantMap r;
    if (const QString e = instalar(pacote(), a.pasta, m_placa ? m_placa() : QString(), m_marca, r); !e.isEmpty()) { emit terminou(e, true); return; }
    r["entrada"] = a.entrada;
    r["registrado"] = noRegistro(l.windows, r["dll"].toString(), true);
    m_ligados[id] = r;
    guardar();
    for (QVariant &v : m_jogos) { QVariantMap m = v.toMap(); if (m["id"] == id) { m["estado"] = "ligado"; v = m; } }
    avisar();
    emit terminou(tr("FSR 4.1 ligado em %1. No jogo, escolha %2 nas opções de imagem.").arg(l.nome, a.entrada), false);
}

void Ampliador::antesDeAbrir(const QString &id)
{
    if (!m_ligados.contains(id) || m_ligados[id].toMap()["registrado"].toBool()) return;
    QVariantMap r = m_ligados[id].toMap();
    if (!noRegistro(local(id).windows, r["dll"].toString(), true)) return;
    r["registrado"] = true;
    m_ligados[id] = r;
    guardar();
}

void Ampliador::desligar(const QString &id)
{
    if (!m_ligados.contains(id)) return;
    const QVariantMap r = m_ligados[id].toMap();
    const Local l = local(id);
    const bool ok = remover(r);
    if (ok) {
        noRegistro(l.windows, r["dll"].toString(), false);
        m_ligados.remove(id);
        guardar();
        for (QVariant &v : m_jogos) { QVariantMap m = v.toMap(); if (m["id"] == id) { m["estado"] = "pode"; v = m; } }
    }
    avisar();
    emit terminou(ok ? tr("FSR 4.1 desligado em %1. Os arquivos originais voltaram.").arg(l.nome) : tr("Não consegui tirar tudo de %1. O jogo está aberto?").arg(l.nome), !ok);
}

void Ampliador::definirMarca(bool m)
{
    if (m == m_marca) return;
    m_marca = m;
    for (const QVariant &v : std::as_const(m_ligados)) {
        QFile f(v.toMap()["pasta"].toString() + "/OptiScaler.ini");
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QByteArray novo = editarIni(f.readAll(), {{"Fsr4EnableWatermark", m ? "true" : "auto"}});
        f.close();
        QSaveFile s(f.fileName());
        if (s.open(QIODevice::WriteOnly)) { s.write(novo); s.commit(); }
    }
    guardar();
    avisar();
}
