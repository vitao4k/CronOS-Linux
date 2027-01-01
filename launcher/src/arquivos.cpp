#include "arquivos.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>

static bool ehImagem(const QFileInfo &f)
{
    static const QStringList ext{"png", "jpg", "jpeg", "webp", "bmp"};
    return ext.contains(f.suffix().toLower());
}

bool Arquivos::ehElf(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) && f.read(4) == QByteArray("\x7f" "ELF", 4);
}

static bool ehBiblioteca(const QFileInfo &f)
{
    return f.fileName().endsWith(".so") || f.fileName().contains(".so.");
}

static QString tipoExecutavel(const QFileInfo &f)
{
    const QString ext = f.suffix().toLower();
    if (ext == "exe") return "exe";
    if (ext == "sh") return "sh";
    if (ext == "appimage") return "appimage";
    if (!ehBiblioteca(f) && f.isReadable() && Arquivos::ehElf(f.filePath())) return "elf";
    return {};
}

QVariantList Arquivos::listar(const QString &pasta, const QString &filtro, bool tudo) const
{
    QDir dir(pasta);
    QDir::Filters fl = QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot;
    if (tudo) fl |= QDir::Hidden;
    QVariantList saida;
    const auto itens = dir.entryInfoList(fl, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase | QDir::LocaleAware);
    for (const QFileInfo &f : itens) {
        QString tipo;
        if (f.isDir()) {
            tipo = "pasta";
        } else if (filtro == "imagem") {
            tipo = ehImagem(f) ? "imagem" : QString();
        } else {
            tipo = tipoExecutavel(f);
        }
        if (tipo.isEmpty() && !tudo) continue;
        saida.append(QVariantMap{
            {"nome", f.fileName()},
            {"caminho", f.absoluteFilePath()},
            {"pasta", f.isDir()},
            {"tipo", tipo.isEmpty() ? QStringLiteral("outro") : tipo},
            {"detalhe", f.isDir() ? QString() : QLocale(QLocale::Portuguese, QLocale::Brazil).formattedDataSize(f.size(), 1, QLocale::DataSizeTraditionalFormat)},
        });
    }
    return saida;
}

QVariantList Arquivos::lugares() const
{
    QVariantList l{QVariantMap{{"nome", tr("Pasta pessoal")}, {"caminho", QDir::homePath()}, {"icone", "inicio"}}};
    const QString down = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (QDir(down).exists() && down != QDir::homePath())
        l.append(QVariantMap{{"nome", tr("Downloads")}, {"caminho", down}, {"icone", "baixar"}});
    for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
        const QString r = v.rootPath();
        if (r.startsWith("/run/media/") || r.startsWith("/media/") || ((r.startsWith("/mnt/") || r.startsWith("/var/mnt/")) && v.isReady()))
            l.append(QVariantMap{{"nome", v.name().isEmpty() ? QFileInfo(r).fileName() : v.name()}, {"caminho", r}, {"icone", "disco"}});
    }
    l.append(QVariantMap{{"nome", tr("Sistema")}, {"caminho", "/"}, {"icone", "disco"}});
    return l;
}

QString Arquivos::pai(const QString &caminho) const
{
    QDir d(caminho);
    return d.cdUp() ? d.absolutePath() : QString();
}

QString Arquivos::pastaInicial() const { return QDir::homePath(); }

bool Arquivos::existe(const QString &caminho) const { return !caminho.isEmpty() && QFileInfo::exists(caminho); }

QString Arquivos::nomeSugerido(const QString &arquivo)
{
    const QFileInfo f(arquivo);
    QString n = f.fileName();
    static const QRegularExpression ext("\\.(exe|sh|appimage)$", QRegularExpression::CaseInsensitiveOption);
    n.remove(ext);
    // Nomes genéricos dizem pouco: nesses casos o nome da pasta é melhor.
    static const QRegularExpression generico(
        "^(game|launcher|start|run|play|setup|install|main|app|client|jogo)$|win(64|32)-shipping$",
        QRegularExpression::CaseInsensitiveOption);
    if (generico.match(n).hasMatch()) {
        QDir d = f.absoluteDir();
        static const QRegularExpression pastaGenerica("^(bin|binaries|win64|win32|x64|x86|build|linux)$",
                                                      QRegularExpression::CaseInsensitiveOption);
        while (pastaGenerica.match(d.dirName()).hasMatch() && d.cdUp()) {}
        if (!d.isRoot() && d.absolutePath() != QDir::homePath()) n = d.dirName();
    }
    static const QRegularExpression arq("[-_. ](x86[-_]64|amd64|x64|win64|linux64|linux)\\b.*$",
                                        QRegularExpression::CaseInsensitiveOption);
    n.remove(arq);
    n.replace(QRegularExpression("[_]+|(?<=\\D)-(?=\\D)"), " ");
    return n.simplified();
}

QVariantMap Arquivos::analisar(const QString &arquivo) const
{
    const QFileInfo f(arquivo);
    auto erro = [](const QString &m) { return QVariantMap{{"valido", false}, {"erro", m}}; };
    if (arquivo.isEmpty()) return erro(tr("Escolha um arquivo."));
    if (!f.exists()) return erro(tr("O arquivo não existe mais."));
    if (!f.isFile()) return erro(tr("Isto é uma pasta, não um arquivo."));
    if (!f.isReadable()) return erro(tr("Sem permissão para ler este arquivo."));
    const QString tipo = tipoExecutavel(f);
    if (tipo.isEmpty())
        return erro(tr("Formato não reconhecido. Use .exe, .sh, AppImage ou um programa Linux."));
    return {{"valido", true},
            {"erro", QString()},
            {"tipo", tipo},
            {"execucao", tipo == "exe" ? "proton" : "nativo"},
            {"semPermissao", tipo != "exe" && !f.isExecutable()},
            {"nome", nomeSugerido(arquivo)}};
}

bool Arquivos::permitirExecucao(const QString &arquivo) const
{
    QFile f(arquivo);
    return f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
}
