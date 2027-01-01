#include "rede.h"
#include "arte.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QNetworkReply>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>

static constexpr qint64 MAXIMO = 64 * 1024 * 1024;

Rede::Rede(QObject *pai) : QObject(pai)
{
    m_rede.setStrictTransportSecurityEnabled(true);
}

void Rede::obter(const QUrl &url, QObject *dono, Retorno r, const QString &token, const QHash<QByteArray, QByteArray> &cabecalhos)
{
    if (url.scheme() != "https") {
        QTimer::singleShot(0, dono, [r] { r({}); });
        return;
    }
    QNetworkRequest p(url);
    p.setTransferTimeout(20000);
    p.setHeader(QNetworkRequest::UserAgentHeader, NOME_SISTEMA "-Launcher/" VERSAO_SISTEMA);
    // Com um token no cabeçalho, um redirecionamento para outro site o entregaria a terceiros.
    p.setAttribute(QNetworkRequest::RedirectPolicyAttribute, token.isEmpty() && cabecalhos.isEmpty()
                       ? QNetworkRequest::NoLessSafeRedirectPolicy : QNetworkRequest::SameOriginRedirectPolicy);
    p.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    p.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    if (!token.isEmpty()) p.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    for (auto it = cabecalhos.cbegin(); it != cabecalhos.cend(); ++it) p.setRawHeader(it.key(), it.value());
    QNetworkReply *resp = m_rede.get(p);
    connect(resp, &QNetworkReply::downloadProgress, resp, [resp](qint64 n) { if (n > MAXIMO) resp->abort(); });
    connect(resp, &QNetworkReply::finished, this, [resp, r, d = QPointer<QObject>(dono)] {
        resp->deleteLater();
        if (!d) return;
        const bool cortado = resp->error() == QNetworkReply::OperationCanceledError;
        r({cortado ? 0 : resp->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), resp->readAll()});
    });
}

Imagens::Imagens(Rede *rede, const QString &pasta, QObject *pai) : QObject(pai), m_rede(rede), m_pasta(pasta)
{
    QDir().mkpath(m_pasta);
    QTimer::singleShot(15000, this, &Imagens::limpar);
}

QString Imagens::caminho(const QString &url) const
{
    return m_pasta + '/' + QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString Imagens::extensao(const QByteArray &d)
{
    if (d.startsWith("\xff\xd8\xff")) return "jpg";
    if (d.startsWith("\x89PNG")) return "png";
    if (d.startsWith("RIFF") && d.mid(8, 4) == "WEBP") return "webp";
    if (d.startsWith("GIF8")) return "gif";
    return {};
}

bool Imagens::pronta(const QString &url) const { return !url.isEmpty() && QFile::exists(caminho(url)); }

QString Imagens::pedir(const QString &url)
{
    if (url.isEmpty()) return {};
    const QString c = caminho(url);
    if (QFile::exists(c)) return c;
    if (!m_vistos.contains(url) && !m_falhas.contains(url)) {
        m_vistos.insert(url, true);
        // As últimas pedidas são as que estão na tela agora.
        m_fila.prepend(url);
        proxima();
    }
    return {};
}

QString Imagens::arte(const QString &nome, const QString &capa, const QString &heroi)
{
    return Arte::codificar({}, nome, pedir(capa), pedir(heroi));
}

QString Imagens::pedirUma(const QStringList &urls)
{
    for (const QString &u : urls) if (pronta(u)) return caminho(u);
    for (const QString &u : urls) if (!u.isEmpty() && !m_falhas.contains(u)) return pedir(u);
    return {};
}

QString Imagens::arteDe(const QString &nome, const QStringList &urls) { return Arte::codificar({}, nome, pedirUma(urls), {}); }

bool Imagens::algumaPronta(const QStringList &urls) const { return std::any_of(urls.begin(), urls.end(), [this](const QString &u) { return pronta(u); }); }

void Imagens::avisar()
{
    if (m_avisando) return;
    // Junta as que chegam juntas em uma única atualização da tela.
    m_avisando = true;
    QTimer::singleShot(150, this, [this] { m_avisando = false; ++m_revisao; emit mudou(); });
}

void Imagens::proxima()
{
    while (m_ativos < 6 && !m_fila.isEmpty()) {
        const QString url = m_fila.dequeue();
        ++m_ativos;
        m_rede->obter(QUrl(url), this, [this, url](const Rede::Resposta &r) {
            --m_ativos;
            if (r.ok() && !extensao(r.corpo).isEmpty()) {
                QSaveFile f(caminho(url));
                const bool salvou = f.open(QIODevice::WriteOnly) && f.write(r.corpo) == r.corpo.size() && f.commit();
                m_vistos.remove(url);
                m_tentativas.remove(url);
                if (!salvou) m_falhas.insert(url);
                avisar();
            } else if ((r.semInternet() || r.status == 429 || r.status >= 500) && ++m_tentativas[url] < 4) {
                // Conexão lenta ou servidor ocupado: volta sozinha para o fim da fila, cada vez mais tarde.
                QTimer::singleShot(3000 * m_tentativas[url], this, [this, url] { m_fila.enqueue(url); proxima(); });
            } else {
                m_vistos.remove(url);
                m_falhas.insert(url);
                // Sem internet não é culpa da imagem: libera para tentar depois.
                if (r.semInternet()) QTimer::singleShot(60000, this, [this, url] { m_falhas.remove(url); m_tentativas.remove(url); avisar(); });
                avisar();   // quem pediu passa para a próxima opção
            }
            proxima();
        });
    }
}

void Imagens::salvar(const QString &url, const QString &destino, QObject *dono, std::function<void(const QString &)> retorno)
{
    m_rede->obter(QUrl(url), dono, [destino, retorno](const Rede::Resposta &r) {
        const QString ext = r.ok() ? extensao(r.corpo) : QString();
        if (ext.isEmpty()) { retorno({}); return; }
        QDir().mkpath(QFileInfo(destino).absolutePath());
        const QString c = destino + '.' + ext;
        QSaveFile f(c);
        retorno(f.open(QIODevice::WriteOnly) && f.write(r.corpo) == r.corpo.size() && f.commit() ? c : QString());
    });
}

// Mantém o cache abaixo de 400 MB, apagando as imagens mais antigas.
void Imagens::limpar()
{
    qint64 total = 0;
    const auto l = QDir(m_pasta).entryInfoList(QDir::Files, QDir::Time);  // mais novas primeiro
    for (const QFileInfo &f : l) {
        total += f.size();
        if (total > 400LL * 1024 * 1024) QFile::remove(f.filePath());
    }
}
