#include "atualizador.h"
#include "rede.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>
#include <QVersionNumber>

static QString ler(const QString &a) { QFile f(a); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(65536)) : QString(); }

Atualizador::Atualizador(const QString &dados, const QString &downloads, const QString &raiz, QObject *pai)
    : QObject(pai), m_raiz(raiz), m_pasta(dados + "/launcher"), m_downloads(downloads)
{
    m_aoVivo = QFileInfo(raiz + "/run/archiso").isDir();
    m_instalado = !m_aoVivo && QFileInfo::exists(raiz + "/etc/cronos/instalado");
    static const QRegularExpression v("^VERSION_ID=\"?([^\"\\n]*)", QRegularExpression::MultilineOption);
    const QString os = ler(raiz + "/etc/os-release");
    if (os.contains("\nID=cronos\n") || os.startsWith("ID=cronos\n")) m_versao = v.match(os).captured(1);
    const QStringList boot = ler(raiz + "/proc/cmdline").simplified().split(' ');
    m_semProtecoes = boot.contains("mitigations=off");
    m_usbComDefeito = m_instalado && boot.contains("iommu=off");
    procurar();
}

bool Atualizador::anterior() const { return m_instalado && QFileInfo::exists(m_raiz + "/var/lib/cronos/tem-anterior"); }

Atualizador::~Atualizador() { if (m_resposta) { m_resposta->disconnect(this); m_resposta->abort(); } if (m_teste) { m_teste->disconnect(this); m_teste->kill(); m_teste->waitForFinished(2000); } }

bool Atualizador::maisNova(const QString &a, const QString &b) { return QVersionNumber::compare(QVersionNumber::fromString(a), QVersionNumber::fromString(b)) > 0; }

bool Atualizador::ehAppImage(const QString &arquivo)
{
    QFile f(arquivo);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 1 << 20) return false;
    const QByteArray b = f.read(11);
    return b.startsWith("\x7f" "ELF") && b.mid(8, 3) == QByteArray("AI\x02", 3);
}

void Atualizador::procurar()
{
    QString novo;
    if (m_instalado)
        for (const QFileInfo &i : QDir(m_downloads).entryInfoList({"CronOS-Launcher*.AppImage"}, QDir::Files | QDir::Readable, QDir::Time))
            if (novo.isEmpty() && ehAppImage(i.filePath())) novo = i.filePath();
    if (novo == m_arquivo) return;
    m_arquivo = novo;
    emit mudou();
}

void Atualizador::acabar(bool ok, const QString &texto)
{
    if (m_teste) { m_teste->disconnect(this); m_teste->deleteLater(); m_teste = nullptr; }
    if (!ok) QDir(m_pasta + ".novo").removeRecursively();
    if (!m_parte.fileName().isEmpty()) QFile::remove(m_parte.fileName());       // o baixado já foi copiado, ou não serviu
    if (ok) m_nova.clear();
    emit mudou();
    emit trocou(ok, texto);
}

// ---- GitHub ----
QVariantMap Atualizador::escolher(const QByteArray &json, const QString &atual)
{
    static const QRegularExpression v("^v?(\\d+(?:\\.\\d+)+)$"), sha("^sha256:([0-9a-f]{64})$");
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const QString versao = v.match(o["tag_name"].toString()).captured(1);
    if (o["draft"].toBool() || o["prerelease"].toBool() || versao.isEmpty() || !maisNova(versao, atual)) return {};
    for (const QJsonValue &a : o["assets"].toArray()) {
        const QString url = a["browser_download_url"].toString(), soma = sha.match(a["digest"].toString().toLower()).captured(1);
        const qint64 bytes = a["size"].toInteger();
        // Sem a soma não há como saber se o arquivo chegou inteiro e igual: não serve.
        if (a["name"].toString() != "CronOS-Launcher-x86_64.AppImage" || soma.isEmpty() || bytes < 1 << 20 || bytes > 1 << 30 || !url.startsWith("https://github.com/" REPOSITORIO "/releases/download/")) continue;
        return {{"versao", versao}, {"bytes", bytes}, {"notas", o["body"].toString().left(4000)}, {"url", url}, {"soma", soma}};
    }
    return {};
}

void Atualizador::procurarNaInternet()
{
    if (m_procurando || m_baixado >= 0 || m_teste) return;
    m_procurando = true;
    emit mudou();
    const QString u = "https://api.github.com/repos/" REPOSITORIO "/releases/latest";
    auto ler = [this](const QByteArray &corpo, bool ok) {
        m_procurando = false;
        if (ok) m_nova = escolher(corpo, QCoreApplication::applicationVersion());
        emit mudou();
        emit procurou(ok);
    };
    if (m_trocar) { QFile f(m_trocar(u)); const bool ok = f.open(QIODevice::ReadOnly); ler(ok ? f.readAll() : QByteArray(), ok); return; }
    if (!m_rede) { ler({}, false); return; }
    // 404: ainda não há nenhuma versão publicada. Não é uma falha.
    m_rede->obter(QUrl(u), this, [ler](const Rede::Resposta &r) { ler(r.corpo, r.ok() || r.status == 404); });
}

void Atualizador::parar(const QString &erro)
{
    if (QNetworkReply *r = std::exchange(m_resposta, nullptr)) { r->abort(); r->deleteLater(); }
    m_parte.close();
    m_baixado = -1;
    emit andou();
    if (!erro.isNull()) { QFile::remove(m_parte.fileName()); emit trocou(false, erro); }
}

void Atualizador::cancelarDownload() { if (m_baixado >= 0) parar(tr("Download cancelado.")); }

void Atualizador::baixarNova()
{
    if (m_nova.isEmpty() || m_baixado >= 0 || m_teste) return;
    QDir().mkpath(QFileInfo(m_pasta).path());
    m_parte.setFileName(m_pasta + ".parte");
    if (!m_parte.open(QIODevice::WriteOnly | QIODevice::Truncate)) { emit trocou(false, tr("Não consegui gravar na sua pasta.")); return; }
    m_baixado = 0;
    emit andou();
    if (!m_net) m_net = new QNetworkAccessManager(this);
    const QString url = m_nova["url"].toString();
    QNetworkRequest p(QUrl(m_trocar ? m_trocar(url) : url));
    p.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    p.setTransferTimeout(30000);
    p.setHeader(QNetworkRequest::UserAgentHeader, NOME_SISTEMA "-Launcher/" VERSAO_SISTEMA);
    QNetworkReply *r = m_resposta = m_net->get(p);
    r->setReadBufferSize(4 << 20);
    const qint64 total = m_nova["bytes"].toLongLong();
    auto guardar = [this, r, total] {
        if (r != m_resposta) return;
        const QByteArray b = r->readAll();
        if (m_parte.write(b) != b.size()) { parar(tr("O disco encheu.")); return; }
        if (m_parte.size() > total) { parar(tr("O arquivo veio diferente do anunciado e foi apagado.")); return; }
        if (const int pct = int(m_parte.size() * 100 / total); pct != m_baixado) { m_baixado = pct; emit andou(); }
    };
    connect(r, &QNetworkReply::readyRead, this, guardar);
    connect(r, &QNetworkReply::finished, this, [this, r, guardar] {
        r->deleteLater();
        if (r == m_resposta && r->error() == QNetworkReply::NoError) guardar();
        if (r != m_resposta) return;
        m_resposta = nullptr;
        if (r->error() != QNetworkReply::NoError) { parar(tr("O download falhou: %1").arg(r->errorString())); return; }
        m_parte.close();
        QFile a(m_parte.fileName());
        QCryptographicHash h(QCryptographicHash::Sha256);
        if (!a.open(QIODevice::ReadOnly) || !h.addData(&a) || h.result().toHex() != m_nova["soma"].toString().toLatin1()) { parar(tr("O arquivo chegou diferente do original e foi apagado. Tente de novo.")); return; }
        a.close();
        parar({});
        trocarPor(m_parte.fileName());
    });
}

void Atualizador::trocar() { trocarPor(m_arquivo); }

void Atualizador::trocarPor(const QString &arquivo)
{
    if (m_teste || arquivo.isEmpty()) return;
    const QString novo = m_pasta + ".novo", prog = novo + "/CronOS-Launcher.AppImage";
    QDir(novo).removeRecursively();
    m_teste = new QProcess(this);
    emit mudou();
    if (!QDir().mkpath(novo) || !QFile::copy(arquivo, prog) || !QFile::setPermissions(prog, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
        acabar(false, tr("Não consegui copiar o arquivo. Confira o espaço livre."));
        return;
    }
    // Pergunta a versão para ele mesmo: se nem isso ele responde, não serve.
    QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
    e.insert("APPIMAGE_EXTRACT_AND_RUN", "1");
    e.insert("QT_QPA_PLATFORM", "offscreen");
    m_teste->setProcessEnvironment(e);
    connect(m_teste, &QProcess::errorOccurred, this, [this](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) acabar(false, tr("O arquivo não abre neste PC. Baixe de novo.")); });
    connect(m_teste, &QProcess::finished, this, [this, novo](int codigo, QProcess::ExitStatus s) {
        static const QRegularExpression v("^cronos-launcher (\\d+(\\.\\d+)+)\\s*$", QRegularExpression::MultilineOption);
        const QString versao = v.match(QString::fromUtf8(m_teste->readAllStandardOutput())).captured(1);
        if (s != QProcess::NormalExit || codigo || versao.isEmpty()) { acabar(false, tr("O arquivo não abre neste PC. Baixe de novo.")); return; }
        if (!maisNova(versao, QCoreApplication::applicationVersion())) { acabar(false, tr("O arquivo é da versão %1, e a sua já é a %2.").arg(versao, QCoreApplication::applicationVersion())); return; }
        QFile f(novo + "/versao");
        if (!f.open(QIODevice::WriteOnly) || f.write(versao.toLatin1() + '\n') < 0) { acabar(false, tr("Não consegui gravar na sua pasta.")); return; }
        f.close();
        QDir(m_pasta + ".velho").removeRecursively();
        // O programa em uso continua funcionando: o arquivo dele só troca de nome.
        if (QFileInfo::exists(m_pasta)) QDir().rename(m_pasta, m_pasta + ".velho");
        if (!QDir().rename(novo, m_pasta)) { QDir().rename(m_pasta + ".velho", m_pasta); acabar(false, tr("Não consegui gravar na sua pasta.")); return; }
        acabar(true, versao);
    });
    QTimer::singleShot(60000, m_teste, [t = m_teste] { t->kill(); });
    m_teste->start(prog, {"--version"});
}
