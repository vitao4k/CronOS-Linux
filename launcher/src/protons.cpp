#include "protons.h"
#include "proton.h"
#include "rede.h"
#include "vdf.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThreadPool>
#include <QTimer>
#include <QUuid>
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <utility>

static constexpr int POR_PAGINA = 30;
static constexpr qint64 VALIDADE = 3600 * 1000;       // sem conta, o GitHub aceita 60 consultas por hora
static constexpr const char *MARCA = "/.cronos.json";

// As fontes do ProtonPlus (Vysp3r/ProtonPlus, GPL-3.0). Fica fora só a Rosemary, que abre jogos de macOS.
const QList<Protons::Fonte> &Protons::todas()
{
    static const QList<Fonte> l{
        {"proton-cachyos", "Proton-CachyOS", "CachyOS/proton-cachyos", tr("O que já vem no CronOS. Rápido e com os recursos mais novos.")},
        {"proton-ge", "GE-Proton", "GloriousEggroll/proton-ge-custom", tr("O mais usado. Traz correções para jogos específicos e para vídeos.")},
        {"dw-proton", "DW-Proton", "dawn-winery/dwproton-mirror", tr("Da Dawn Winery. Correções extras, com foco em jogos de anime.")},
        {"proton-cachyos-wineland", "Proton-Wineland", "nanomatters/proton-cachyos", tr("Usa o Wayland direto. Bom para telas HDR, ainda em desenvolvimento."), GitHub, true, {"beta"}},
        {"proton-em", "Proton-EM", "BananaWorks07/Proton", tr("Experimental: FSR 4, HDR e Wayland.")},
        {"proton-tkg", "Proton-Tkg", "Frogging-Family/wine-tkg-git", tr("Montado todos os dias com o código mais novo. Pode falhar."), Actions},
        {"proton-ge-rtsp", "Proton-RTSP", "SpookySkeletons/proton-rtsp", tr("Vídeos e transmissões dentro do VRChat.")},
        {"we-proton", "WE-Proton", "SHORiN-KiWATA/we-proton", tr("Para o WeGame, da Tencent.")},
        {"proton-anime", "Proton-Anime", "MrLGamer/proton-anime", tr("Para jogos de anime do tipo gacha e os launchers deles.")},
        {"proton-hevc", "Proton-HEVC", "changeforan/zzz-cloud-hevc", tr("Vídeo HEVC pela placa, para jogos na nuvem.")},
        {"luxtorpeda", "Luxtorpeda", "luxtorpeda/luxtorpeda", tr("Abre jogos antigos da Steam com motores feitos para Linux."), Forgejo, false},
        {"boxtron", "Boxtron", "dreamer/boxtron", tr("Abre jogos de DOS da Steam no DOSBox."), GitHub, false},
        {"roberta", "Roberta", "dreamer/roberta", tr("Abre jogos de aventura antigos da Steam no ScummVM."), GitHub, false}};
    return l;
}

Protons::Protons(Rede *rede, const QString &cache, std::function<QString()> raiz, std::function<QStringList()> bibliotecas, QObject *pai)
    : QObject(pai), m_rede(rede), m_net(new QNetworkAccessManager(this)), m_cache(cache + "/protons"), m_raiz(std::move(raiz)), m_bibliotecas(std::move(bibliotecas))
{
}

Protons::~Protons()
{
    if (m_parar) *m_parar = true;
    if (m_resposta) { m_resposta->disconnect(this); m_resposta->abort(); }
    QThreadPool::globalInstance()->waitForDone(5000);
}

const Protons::Fonte *Protons::fonte(const QString &id) const
{
    for (const Fonte &f : todas()) if (f.id == id) return &f;
    return nullptr;
}

QVariantList Protons::fontes() const
{
    QVariantList l;
    for (const Fonte &f : todas()) l << QVariantMap{{"id", f.id}, {"nome", f.nome}, {"desc", f.desc}, {"proton", f.proton}};
    return l;
}

QString Protons::pasta() const { return Proton::pasta(m_raiz()); }

// ---- O que está instalado ----
void Protons::atualizar()
{
    m_instalados.clear();
    const QString minha = QFileInfo(pasta()).canonicalFilePath();
    const QStringList bib = m_bibliotecas();
    QStringList vistos;
    auto por = [&](const QString &id, const QString &nome, const QString &caminho, bool proton) {
        vistos << caminho;
        const QString de = !minha.isEmpty() && QFileInfo(caminho).path() == minha ? "voce"
            : std::any_of(bib.cbegin(), bib.cend(), [&](const QString &b) { return caminho.startsWith(QFileInfo(b).canonicalFilePath() + '/'); }) ? "steam" : "sistema";
        m_instalados << QVariantMap{{"id", id}, {"nome", nome}, {"caminho", caminho}, {"de", de}, {"proton", proton}, {"padrao", proton && m_instalados.isEmpty()}, {"bytes", m_bytes.value(caminho, -1)}};
    };
    for (const Proton::Versao &v : Proton::versoes({m_raiz()}, bib)) por(v.id, v.nome, v.caminho, true);
    // Ferramentas da Steam que não são um Proton.
    if (!minha.isEmpty()) for (const QFileInfo &f : QDir(minha).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (!vistos.contains(f.canonicalFilePath()) && QFile::exists(f.filePath() + "/compatibilitytool.vdf")) por(f.fileName(), f.fileName(), f.canonicalFilePath(), false);
    avisar();
    medir();
}

void Protons::medir()
{
    QStringList falta;
    for (const QVariant &v : std::as_const(m_instalados)) if (const QString c = v.toMap()["caminho"].toString(); !m_bytes.contains(c)) { falta << c; m_bytes.insert(c, -1); }
    if (falta.isEmpty()) return;
    QThreadPool::globalInstance()->start([eu = QPointer<Protons>(this), falta] {
        QHash<QString, qint64> r;
        for (const QString &c : falta) {
            qint64 n = 0;       // não segue atalhos: o "z:" de um Windows de mentira aponta para o disco inteiro
            for (QDirIterator it(c, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();) { it.next(); n += it.fileInfo().size(); }
            r.insert(c, n);
        }
        QMetaObject::invokeMethod(eu, [eu, r] {
            if (!eu) return;
            for (auto it = r.cbegin(); it != r.cend(); ++it) eu->m_bytes[it.key()] = it.value();
            for (QVariant &v : eu->m_instalados) { QVariantMap m = v.toMap(); m["bytes"] = eu->m_bytes.value(m["caminho"].toString(), -1); v = m; }
            eu->avisar();
        }, Qt::QueuedConnection);
    });
}

static QString semExtensao(QString n)
{
    static const QRegularExpression e("\\.(tar\\.(gz|xz|zst|bz2)|tgz|zip)$", QRegularExpression::CaseInsensitiveOption);
    return n.remove(e);
}

bool Protons::temInstalada(const Fonte &f, const Versao &v, QString *id) const
{
    const QString pacote = semExtensao(v.arquivo.nome);
    // Os nomes de pasta que o próprio pacote, o ProtonPlus e o ProtonUp-Qt usam.
    const QStringList nomes{v.tag, v.nome, pacote, "Proton-" + v.tag, f.nome + '-' + v.nome, f.nome + ' ' + v.nome};
    for (const QVariant &x : m_instalados) {
        const QVariantMap m = x.toMap();
        const QString c = m["caminho"].toString();
        bool e = nomes.contains(m["id"].toString(), Qt::CaseInsensitive);
        if (QFile a(c + MARCA); !e && a.open(QIODevice::ReadOnly)) { const QJsonObject o = QJsonDocument::fromJson(a.read(4096)).object(); e = o["fonte"] == f.id && o["tag"] == v.tag; }
        if (QFile a(c + "/version"); !e && a.open(QIODevice::ReadOnly)) { const QString t = QString::fromUtf8(a.read(300)).simplified().section(' ', 1, 1); e = !t.isEmpty() && nomes.contains(t, Qt::CaseInsensitive); }
        if (e) { if (id) *id = m["id"].toString(); return true; }
    }
    return false;
}

void Protons::remover(const QString &id)
{
    for (const QVariant &x : std::as_const(m_instalados)) {
        const QVariantMap m = x.toMap();
        const QString c = m["caminho"].toString();
        if (m["id"] != id) continue;
        // A padrão é a que os jogos em Automático usam.
        if (m["padrao"].toBool()) { emit avisou(tr("%1 é a versão padrão. Escolha outra como padrão antes de remover.").arg(m["nome"].toString()), true); return; }
        QString manifesto;
        if (m["de"] == "steam") {
            // .../steamapps/common/Proton X: o que a Steam sabe dele está em .../steamapps/appmanifest_N.acf
            const QDir apps(QFileInfo(QFileInfo(c).path()).path());
            if (QFileInfo(c).path() != apps.filePath("common")) continue;
            for (const QString &a : apps.entryList({"appmanifest_*.acf"}, QDir::Files))
                if (Vdf::ler(apps.filePath(a))["appstate"].toMap()["installdir"].toString() == QFileInfo(c).fileName()) manifesto = apps.filePath(a);
            static const QRegularExpression numero("appmanifest_(\\d+)\\.acf$");
            const QString n = numero.match(manifesto).captured(1);
            if (n.isEmpty()) { emit avisou(tr("A Steam não reconhece %1. Remova por ela.").arg(m["nome"].toString()), true); return; }
            if (m_steamAberta && m_steamAberta()) {
                if (m_pedirSteam) m_pedirSteam("steam://uninstall/" + n);
                emit avisou(tr("A Steam está aberta: confirme nela a remoção de %1.").arg(m["nome"].toString()), false);
                return;
            }
        } else if (m["de"] != "voce" || QFileInfo(c).path() != QFileInfo(pasta()).canonicalFilePath()) continue;       // o do sistema, quem tira é ele
        // Primeiro muda de nome: assim some da lista na hora, e um apagar interrompido não deixa um Proton pela metade.
        const QString lixo = QFileInfo(c).path() + "/.cronos-apagando-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!QDir().rename(c, lixo)) { emit avisou(tr("Não consegui remover %1.").arg(m["nome"].toString()), true); return; }
        if (!manifesto.isEmpty()) QFile::remove(manifesto);
        m_bytes.remove(c);
        QThreadPool::globalInstance()->start([lixo] { QDir(lixo).removeRecursively(); });
        atualizar();
        emit avisou(tr("%1 foi removido.").arg(m["nome"].toString()), false);
        return;
    }
}

// ---- As listas de versões ----
bool Protons::processadorV3()
{
    static const bool v3 = [] { __builtin_cpu_init(); return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("bmi2") && __builtin_cpu_supports("fma"); }();
    return v3;
}

bool Protons::enderecoCerto(const Fonte &f, const QString &url)
{
    const QString casa = f.tipo == Forgejo ? "https://codeberg.org/" + f.repo + "/releases/download/" : f.tipo == Actions ? "https://nightly.link/" + f.repo + "/actions/runs/" : "https://github.com/" + f.repo + "/releases/download/";
    return url.startsWith(casa, Qt::CaseInsensitive) && !url.contains("..") && !url.contains('\\');
}

Protons::Arquivo Protons::escolher(const QJsonArray &arquivos, const Fonte &f, bool v3)
{
    static const QRegularExpression pacote("\\.(tar\\.(gz|xz|zst)|tgz)$"), outros("aarch64|arm64|armv|source|-src|llvm|debug|symbols|x86_64_v4|x86-64-v4|freebsd|macos|windows");
    Arquivo melhor;
    int nota = -1;
    for (const QJsonValue &v : arquivos) {
        const QString nome = v["name"].toString(), n = nome.toLower();
        if (!pacote.match(n).hasMatch() || outros.match(n).hasMatch() || !enderecoCerto(f, v["browser_download_url"].toString())) continue;
        const bool ehV3 = n.contains("x86_64_v3") || n.contains("x86-64-v3");
        if (ehV3 && !v3) continue;
        const int k = (ehV3 ? 4 : n.contains("wow64") ? 1 : 3) * 2 + (n.endsWith(".zst") ? 1 : 0);
        if (k <= nota) continue;
        nota = k;
        static const QRegularExpression sha("^sha256:[0-9a-f]{64}$");
        const QString d = v["digest"].toString().toLower();
        melhor = {nome, v["browser_download_url"].toString(), sha.match(d).hasMatch() ? d : QString(), v["size"].toInteger()};
    }
    // As versões de antes de o GitHub informar a soma costumam trazê-la em um arquivo ao lado.
    if (!melhor.nome.isEmpty() && melhor.soma.isEmpty()) {
        const QString base = semExtensao(melhor.nome);
        for (const QJsonValue &v : arquivos) {
            const QString nome = v["name"].toString(), u = v["browser_download_url"].toString();
            if (enderecoCerto(f, u) && (nome == base + ".sha512sum" || nome == melhor.nome + ".sha512sum")) melhor.soma = "sha512:" + u;
        }
    }
    return melhor;
}

QList<Protons::Versao> Protons::ler(const Fonte &f, const QByteArray &json, bool v3, bool *cheia)
{
    const QJsonDocument d = QJsonDocument::fromJson(json);
    const QJsonArray todos = f.tipo == Actions ? d["workflow_runs"].toArray() : d.array();
    if (cheia) *cheia = todos.size() >= POR_PAGINA;
    QList<Versao> l;
    for (const QJsonValue &r : todos) {
        Versao v;
        if (f.tipo == Actions) {
            v.execucao = r["id"].toInteger();
            const qint64 n = r["run_number"].toInteger();
            if (r["status"] != "completed" || r["conclusion"] != "success" || v.execucao <= 0 || n <= 0) continue;
            v.tag = v.nome = QString::number(n);
            v.data = r["created_at"].toString().left(10);
            v.teste = true;
            v.arquivo = {"proton-tkg-build.zip", QString("https://nightly.link/%1/actions/runs/%2/proton-tkg-build.zip").arg(f.repo).arg(v.execucao), {}, 0};
            l << v;
            continue;
        }
        v.tag = r["tag_name"].toString();
        v.nome = r["name"].toString().trimmed();
        if (v.nome.isEmpty() || v.nome.size() > 70) v.nome = v.tag;
        v.data = (r["published_at"].toString().isEmpty() ? r["created_at"] : r["published_at"]).toString().left(10);
        v.teste = r["prerelease"].toBool();
        if (v.tag.isEmpty() || r["draft"].toBool() || std::any_of(f.sem.cbegin(), f.sem.cend(), [&](const QString &s) { return v.tag.contains(s, Qt::CaseInsensitive); })) continue;
        v.arquivo = escolher(r["assets"].toArray(), f, v3);
        if (!v.arquivo.nome.isEmpty()) l << v;
    }
    return l;
}

QString Protons::titulo(const Fonte &f, const Versao &v)
{
    if (f.tipo == Actions || !f.proton) return f.nome + ' ' + v.nome;
    return v.nome;
}

void Protons::receber(const Fonte &f, int pagina, const QByteArray &corpo)
{
    Lista &a = m_listas[f.id];
    bool cheia = false;
    const QList<Versao> novas = ler(f, corpo, processadorV3(), &cheia);
    if (pagina == 1) a.l.clear();
    for (const Versao &v : novas) if (std::none_of(a.l.cbegin(), a.l.cend(), [&](const Versao &x) { return x.tag == v.tag; })) a.l << v;
    a.pagina = pagina;
    a.temMais = cheia;
}

void Protons::carregar(const QString &id, bool mais)
{
    const Fonte *f = fonte(id);
    if (!f) return;
    Lista &a = m_listas[id];
    if (a.carregando || (mais && !a.temMais)) return;
    const qint64 agora = QDateTime::currentMSecsSinceEpoch();
    const QString arq = m_cache + '/' + id + ".json";
    if (!mais && a.pagina == 0) if (QFile c(arq); c.open(QIODevice::ReadOnly)) { a.quando = QFileInfo(arq).lastModified().toMSecsSinceEpoch(); receber(*f, 1, c.readAll()); }
    if (!mais && a.pagina > 0 && a.erro.isEmpty() && agora - a.quando < VALIDADE) { avisar(); return; }
    const int pagina = mais ? a.pagina + 1 : 1;
    a.carregando = true;
    a.erro.clear();
    avisar();
    const QString p = QString("page=%1").arg(pagina);
    const QString url = f->tipo == Forgejo ? QString("https://codeberg.org/api/v1/repos/%1/releases?limit=%2&%3").arg(f->repo).arg(POR_PAGINA).arg(p)
        : f->tipo == Actions ? QString("https://api.github.com/repos/%1/actions/workflows/proton-valvexbe-sniper.yml/runs?per_page=%2&%3").arg(f->repo).arg(POR_PAGINA).arg(p)
                             : QString("https://api.github.com/repos/%1/releases?per_page=%2&%3").arg(f->repo).arg(POR_PAGINA).arg(p);
    m_rede->obter(QUrl(url), this, [this, f, id, pagina, arq](const Rede::Resposta &r) {
        Lista &a = m_listas[id];
        a.carregando = false;
        const QJsonDocument d = r.json();
        if (r.ok() && (f->tipo == Actions ? d.isObject() : d.isArray())) {
            receber(*f, pagina, r.corpo);
            if (pagina == 1) {
                a.quando = QDateTime::currentMSecsSinceEpoch();
                QDir().mkpath(m_cache);
                if (QSaveFile s(arq); s.open(QIODevice::WriteOnly)) { s.write(r.corpo); s.commit(); }
            }
        } else a.erro = r.semInternet() ? tr("Não consegui falar com o site. Confira a internet.")
                      : r.status == 403 || r.status == 429 ? tr("O GitHub limita as consultas por hora. Espere um pouco e tente de novo.") : tr("O site respondeu com um erro (%1). Tente mais tarde.").arg(r.status);
        avisar();
    });
}

QVariantMap Protons::lista(const QString &id) const
{
    const Fonte *f = fonte(id);
    if (!f) return {};
    const Lista a = m_listas.value(id);
    QVariantList l;
    for (const Versao &v : a.l) {
        QString ja;
        const bool tem = temInstalada(*f, v, &ja);
        l << QVariantMap{{"tag", v.tag}, {"nome", titulo(*f, v)}, {"data", v.data}, {"teste", v.teste}, {"bytes", v.arquivo.bytes}, {"instalada", tem}, {"idInstalada", ja},
                         {"semSoma", v.arquivo.soma.isEmpty() && f->tipo != Actions}};
    }
    return {{"versoes", l}, {"carregando", a.carregando}, {"erro", a.erro}, {"temMais", a.temMais && a.pagina > 0}};
}

// ---- Baixar e instalar ----
void Protons::instalar(const QString &id, const QString &tag)
{
    const Fonte *f = fonte(id);
    if (!f) return;
    if (!m_baixa.isEmpty()) { emit avisou(tr("Espere %1 terminar.").arg(m_baixa["nome"].toString()), true); return; }
    for (const Versao &v : std::as_const(m_listas[id].l)) {
        if (v.tag != tag) continue;
        if (temInstalada(*f, v)) { emit avisou(tr("%1 já está instalado.").arg(titulo(*f, v)), false); return; }
        m_fonte = *f;
        m_falhas = 0;
        m_baixa = {{"fonte", id}, {"tag", tag}, {"nome", titulo(*f, v)}, {"fase", "preparando"}, {"pct", 0}, {"feito", 0}, {"total", v.arquivo.bytes}};
        emit andou();
        avisar();
        if (f->tipo != Actions) { comecar(v); return; }
        // A soma e o tamanho destes ficam em outra consulta.
        m_rede->obter(QUrl(QString("https://api.github.com/repos/%1/actions/runs/%2/artifacts").arg(f->repo).arg(v.execucao)), this, [this, v](const Rede::Resposta &r) {
            if (m_baixa["tag"] != v.tag) return;             // cancelado enquanto isso
            Versao x = v;
            for (const QJsonValue &a : r.json()["artifacts"].toArray())
                if (a["name"] == "proton-tkg-build" && !a["expired"].toBool(true) && a["digest"].toString().startsWith("sha256:")) { x.arquivo.soma = a["digest"].toString().toLower(); x.arquivo.bytes = a["size_in_bytes"].toInteger(); }
            if (x.arquivo.soma.isEmpty()) { fim(r.ok() ? tr("Esta versão já foi apagada pelo GitHub. Escolha uma mais nova.") : tr("Não consegui consultar esta versão. Tente mais tarde.")); return; }
            comecar(x);
        });
        return;
    }
}

void Protons::comecar(const Versao &v)
{
    m_versao = v;
    const QString onde = pasta();
    if (!QDir().mkpath(onde)) { fim(tr("Não consegui criar a pasta do Proton.")); return; }
    // Aberto, ocupa umas quatro vezes o pacote.
    if (const qint64 livre = QStorageInfo(onde).bytesAvailable(); v.arquivo.bytes > 0 && livre < v.arquivo.bytes * 5) { fim(tr("Falta espaço: são necessários %1 GB livres.").arg(QString::number(v.arquivo.bytes * 5 / 1e9, 'f', 1).replace('.', ','))); return; }
    m_tmp = onde + "/.cronos-baixando";
    QFile::remove(m_tmp);
    m_arquivo.setFileName(m_tmp);
    m_baixa["total"] = v.arquivo.bytes;
    m_baixa["fase"] = m_pausado ? "pausado" : "baixando";
    emit andou();
    if (!m_pausado) baixar();
}

void Protons::baixar()
{
    const qint64 ja = QFileInfo(m_tmp).size();
    if (!m_arquivo.isOpen() && !m_arquivo.open(QIODevice::WriteOnly | QIODevice::Append)) { fim(m_arquivo.errorString()); return; }
    QNetworkRequest p(QUrl(m_trocar ? m_trocar(m_versao.arquivo.url) : m_versao.arquivo.url));
    p.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    p.setTransferTimeout(30000);
    p.setHeader(QNetworkRequest::UserAgentHeader, NOME_SISTEMA "-Launcher/" VERSAO_SISTEMA);
    if (ja > 0) p.setRawHeader("Range", "bytes=" + QByteArray::number(ja) + '-');
    QNetworkReply *r = m_resposta = m_net->get(p);
    r->setReadBufferSize(4 << 20);
    auto guardar = [this, r, ja, primeiro = true]() mutable {
        if (r != m_resposta) return;
        if (std::exchange(primeiro, false) && ja > 0 && r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 206) { m_arquivo.resize(0); m_arquivo.seek(0); }     // recomeçou do zero
        const QByteArray b = r->readAll();
        if (m_arquivo.write(b) != b.size()) { fim(tr("O disco encheu.")); return; }
        const qint64 feito = m_arquivo.size(), total = m_versao.arquivo.bytes;
        if (feito > (total > 0 ? total : 4LL << 30)) { fim(tr("O pacote veio maior do que o anunciado e foi apagado.")); return; }
        const int pct = total > 0 ? int(feito * 100 / total) : -1;
        const bool andar = pct != m_baixa["pct"].toInt() || feito - m_baixa["feito"].toLongLong() > 8 << 20;
        if (!andar) return;
        m_baixa["pct"] = pct;
        m_baixa["feito"] = feito;
        emit andou();
    };
    connect(r, &QNetworkReply::readyRead, this, guardar);
    connect(r, &QNetworkReply::finished, this, [this, r, guardar]() mutable {
        r->deleteLater();
        if (r != m_resposta) return;
        if (r->error() == QNetworkReply::NoError) guardar();
        if (r != m_resposta) return;
        m_resposta = nullptr;
        m_arquivo.close();
        if (r->error() == QNetworkReply::NoError) { conferir(); return; }
        const int cod = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // A internet piscou: continua de onde parou.
        if (cod < 400 && ++m_falhas <= 5) { QTimer::singleShot(m_trocar ? 50 : 3000 * m_falhas, this, [this, tag = m_versao.tag] { if (!m_resposta && !m_pausado && m_baixa["tag"] == tag && m_baixa["fase"] == "baixando") baixar(); }); return; }
        fim(cod == 404 ? tr("Este pacote não existe mais.") : tr("O download falhou: %1").arg(r->errorString()));
    });
}

void Protons::pausar(bool sim)
{
    if (m_pausado == sim) return;
    m_pausado = sim;
    if (sim && m_baixa["fase"] == "baixando") {
        if (QNetworkReply *r = std::exchange(m_resposta, nullptr)) { r->abort(); r->deleteLater(); }
        m_arquivo.close();
        m_baixa["fase"] = "pausado";
        emit andou();
    } else if (!sim && m_baixa["fase"] == "pausado") {
        m_baixa["fase"] = "baixando";
        emit andou();
        baixar();
    }
}

void Protons::cancelar()
{
    if (m_baixa.isEmpty()) return;
    if (m_parar) *m_parar = true;
    fim({});
    emit avisou(tr("Download cancelado."), false);
}

void Protons::fim(const QString &erro)
{
    if (QNetworkReply *r = std::exchange(m_resposta, nullptr)) { r->abort(); r->deleteLater(); }
    m_arquivo.close();
    if (!m_tmp.isEmpty() && !m_parar) QFile::remove(m_tmp);      // se estiver sendo aberto, quem apaga é a outra linha
    m_parar.reset();
    m_baixa.clear();
    emit andou();
    avisar();
    if (!erro.isEmpty()) emit avisou(erro, true);
}

void Protons::conferir()
{
    if (m_versao.arquivo.bytes > 0 && QFileInfo(m_tmp).size() != m_versao.arquivo.bytes) { fim(tr("O download veio incompleto. Tente de novo.")); return; }
    m_baixa["fase"] = "conferindo";
    m_baixa["pct"] = 100;
    emit andou();
    auto seguir = [this](const QByteArray &soma, QCryptographicHash::Algorithm qual) {
        // Um nome só dele: quem cancelar e baixar outro não disputa o mesmo arquivo.
        const QString pacote = m_tmp + '-' + QString::number(QDateTime::currentMSecsSinceEpoch());
        if (!QFile::rename(m_tmp, pacote)) { fim(tr("Não consegui preparar o pacote.")); return; }
        m_parar = std::make_shared<std::atomic_bool>(false);
        QThreadPool::globalInstance()->start([eu = QPointer<Protons>(this), parar = m_parar, pacote, soma, qual, destino = pasta(), f = m_fonte, tag = m_versao.tag] {
            QString e, nome;
            if (!soma.isEmpty()) {
                QFile a(pacote);
                QCryptographicHash h(qual);
                if (!a.open(QIODevice::ReadOnly)) e = a.errorString();
                while (e.isEmpty() && !a.atEnd() && !*parar) h.addData(a.read(4 << 20));
                if (e.isEmpty() && !*parar && h.result().toHex() != soma) e = tr("O pacote chegou diferente do original e foi apagado. Tente de novo.");
            }
            if (e.isEmpty() && !*parar) e = montar(pacote, destino, f, tag, &nome, parar.get());
            QFile::remove(pacote);
            QMetaObject::invokeMethod(eu, [eu, parar, e, nome] {
                if (!eu || *parar) return;
                eu->m_parar.reset();
                eu->fim(e);
                if (!e.isEmpty()) return;
                eu->atualizar();
                emit eu->avisou(tr("%1 está instalado. Escolha em Opções > Versão do Proton de cada jogo.").arg(nome), false);
            }, Qt::QueuedConnection);
        });
    };
    const QString s = m_versao.arquivo.soma;
    if (s.startsWith("sha256:")) { seguir(s.mid(7).toLatin1(), QCryptographicHash::Sha256); return; }
    if (!s.startsWith("sha512:")) { seguir({}, QCryptographicHash::Sha256); return; }
    m_rede->obter(QUrl(s.mid(7)), this, [this, seguir, tag = m_versao.tag](const Rede::Resposta &r) {
        if (m_baixa["tag"] != tag || m_parar) return;
        static const QRegularExpression e("\\b([0-9a-fA-F]{128})\\b");
        const auto m = e.match(QString::fromLatin1(r.corpo.left(4096)));
        if (!r.ok() || !m.hasMatch()) { fim(tr("Não consegui conferir o pacote: a soma dele não chegou. Tente de novo.")); return; }
        seguir(m.captured(1).toLower().toLatin1(), QCryptographicHash::Sha512);
    });
}

// Abre um pacote .tar ou .zip. Nada pode sair da pasta de destino.
static QString abrir(const QString &pacote, const QString &destino, const std::atomic_bool *parar)
{
    std::unique_ptr<archive, decltype(&archive_read_free)> a(archive_read_new(), archive_read_free);
    std::unique_ptr<archive, decltype(&archive_write_free)> d(archive_write_disk_new(), archive_write_free);
    archive_read_support_format_tar(a.get());
    archive_read_support_format_gnutar(a.get());
    archive_read_support_format_zip(a.get());
    archive_read_support_filter_all(a.get());
    // Os atalhos dentro do pacote são normais (o "Windows" do Proton usa), mas nada pode ser gravado através deles.
    archive_write_disk_set_options(d.get(), ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_SECURE_NODOTDOT);
    if (archive_read_open_filename(a.get(), QFile::encodeName(pacote).constData(), 1 << 18) != ARCHIVE_OK) return QString::fromUtf8(archive_error_string(a.get()));
    const QByteArray base = QFile::encodeName(destino) + '/';
    auto dentro = [](const char *n) { const QByteArray x(n ? n : ""); return !x.isEmpty() && !x.startsWith('/') && x != ".." && !x.startsWith("../") && !x.contains("/../") && !x.endsWith("/.."); };
    archive_entry *e = nullptr;
    int r;
    qint64 total = 0;
    while ((r = archive_read_next_header(a.get(), &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        if (parar && *parar) return QStringLiteral("cancelado");
        const char *nome = archive_entry_pathname(e);
        const auto tipo = archive_entry_filetype(e);
        if (!dentro(nome)) return QStringLiteral("nome inválido no pacote");
        if (tipo != AE_IFREG && tipo != AE_IFDIR && tipo != AE_IFLNK && !archive_entry_hardlink(e)) continue;     // nada de dispositivos
        archive_entry_set_pathname(e, (base + nome).constData());
        if (const char *h = archive_entry_hardlink(e)) { if (!dentro(h)) return QStringLiteral("atalho inválido no pacote"); archive_entry_set_hardlink(e, (base + h).constData()); }
        archive_entry_set_perm(e, (archive_entry_perm(e) & 0755) | (tipo == AE_IFDIR ? 0700 : 0600));
        if (archive_write_header(d.get(), e) < ARCHIVE_WARN) return QString::fromUtf8(archive_error_string(d.get()));
        const void *b;
        size_t n;
        la_int64_t em;
        int x;
        while ((x = archive_read_data_block(a.get(), &b, &n, &em)) == ARCHIVE_OK) {
            if ((total += qint64(n)) > 12LL << 30) return QStringLiteral("pacote grande demais");
            if (archive_write_data_block(d.get(), b, n, em) < ARCHIVE_WARN) return QString::fromUtf8(archive_error_string(d.get()));
            if (parar && *parar) return QStringLiteral("cancelado");
        }
        if (x != ARCHIVE_EOF) return QString::fromUtf8(archive_error_string(a.get()));
        archive_write_finish_entry(d.get());
    }
    if (r != ARCHIVE_EOF) return QString::fromUtf8(archive_error_string(a.get()));
    archive_write_close(d.get());
    return {};
}

QString Protons::abrirPacote(const QString &pacote, const QString &destino) { return abrir(pacote, destino, nullptr); }

QString Protons::montar(const QString &pacote, const QString &destino, const Fonte &f, const QString &tag, QString *nome, const std::atomic_bool *parar)
{
    // Sobras de uma instalação interrompida (o PC desligou no meio).
    for (const QFileInfo &x : QDir(destino).entryInfoList({".cronos-novo-*", ".cronos-apagando-*"}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot))
        if (x.lastModified().secsTo(QDateTime::currentDateTime()) > 6 * 3600) QDir(x.filePath()).removeRecursively();
    // O caminho real: a pasta pessoal pode ser um atalho (no Bazzite, /home aponta para /var/home).
    const QString temp = QFileInfo(destino).canonicalFilePath() + "/.cronos-novo-" + QString::number(QDateTime::currentMSecsSinceEpoch());
    if (!QDir().mkpath(temp)) return tr("sem espaço ou sem permissão");
    const auto limpar = qScopeGuard([&] { QDir(temp).removeRecursively(); });
    QString e = abrir(pacote, temp, parar), dentro;
    auto procurar = [&](const QString &onde) {
        QStringList l{onde};
        for (int n = 0; n < 2; ++n) for (const QString &p : QStringList(l)) for (const QFileInfo &x : QDir(p).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) if (!l.contains(x.filePath())) l << x.filePath();
        for (const QString &p : std::as_const(l)) if (QFile::exists(p + "/compatibilitytool.vdf")) return p;
        return QString();
    };
    if (e.isEmpty()) dentro = procurar(temp);
    if (e.isEmpty() && dentro.isEmpty()) {
        // Um pacote dentro do outro: é como o Proton-Tkg vem.
        for (QDirIterator it(temp, {"*.tar*"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext() && dentro.isEmpty() && e.isEmpty();) {
            const QString a = it.next(), sub = temp + "/dentro";
            QDir().mkpath(sub);
            e = abrir(a, sub, parar);
            QFile::remove(a);
            dentro = procurar(sub);
        }
    }
    if (!e.isEmpty()) return e == "cancelado" ? e : tr("Não consegui abrir o pacote: %1").arg(e);
    if (dentro.isEmpty() || !QFile::exists(dentro + "/toolmanifest.vdf") || (f.proton && !QFileInfo(dentro + "/proton").isFile())) return tr("O pacote não tem um Proton dentro. Nada foi instalado.");
    QString final = QFileInfo(dentro).fileName();
    if (dentro == temp || final == "dentro") final = f.tipo == Actions || !f.proton ? f.nome + '-' + tag : tag;
    static const QRegularExpression ruim("[^\\w.+ -]");
    final.replace(ruim, "_");
    if (final.startsWith('.')) final.prepend("Proton");
    const QString alvo = destino + '/' + final;
    if (QFileInfo::exists(alvo)) return tr("Já existe uma pasta %1. Remova-a antes.").arg(final);
    if (QFile m(dentro + MARCA); m.open(QIODevice::WriteOnly)) m.write(QJsonDocument(QJsonObject{{"fonte", f.id}, {"tag", tag}}).toJson());
    if (parar && *parar) return "cancelado";
    if (!QDir().rename(dentro, alvo)) return tr("sem espaço ou sem permissão");
    if (nome) *nome = final;
    return {};
}
