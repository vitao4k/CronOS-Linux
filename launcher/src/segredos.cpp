#include "segredos.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>

static constexpr auto SO_DONO = QFile::ReadOwner | QFile::WriteOwner;

bool Segredos::criarPasta(const QString &pasta)
{
    return QDir().mkpath(pasta) && QFile::setPermissions(pasta, SO_DONO | QFile::ExeOwner);
}

bool Segredos::gravar(const QString &arquivo, const QByteArray &dados)
{
    if (!criarPasta(QFileInfo(arquivo).absolutePath())) return false;
    QSaveFile f(arquivo);
    // A permissão vem antes do conteúdo: não existe um instante em que outro usuário possa ler.
    return f.open(QIODevice::WriteOnly) && f.setPermissions(SO_DONO) && f.write(dados) == dados.size() && f.commit();
}

QByteArray Segredos::ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void Segredos::apagar(const QString &arquivo)
{
    QFile f(arquivo);
    if (f.open(QIODevice::ReadWrite)) {
        f.write(QByteArray(int(f.size()), '\0'));
        f.flush();
        f.close();
    }
    f.remove();
}

void Segredos::proteger(const QString &pasta)
{
    if (!QFileInfo(pasta).isDir()) return;
    criarPasta(pasta);
    QDirIterator it(pasta, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (it.fileInfo().isSymLink()) continue;
        QFile::setPermissions(it.filePath(), it.fileInfo().isDir() ? SO_DONO | QFile::ExeOwner : SO_DONO);
    }
}

QString Segredos::ocultar(QString t)
{
    // Argumentos do jogo da Epic, cabeçalhos, JSON e endereços de login.
    static const QRegularExpression r(
        "(-AUTH_PASSWORD=|-epicovt=\"?|\\bBearer |[?&](?:code|refresh_token|access_token|client_secret)=|"
        "\"(?:access_token|refresh_token|session_id|authorizationCode|code|exchangeCode)\"\\s*:\\s*\")([^\"&\\s,'\\]]+)",
        QRegularExpression::CaseInsensitiveOption);
    return t.replace(r, "\\1***");
}
