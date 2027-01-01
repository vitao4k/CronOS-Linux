#include "desinstalador.h"
#include "armazenamento.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using QRE = QRegularExpression;
static bool dentro(const QString &p, const QString &de) { return !de.isEmpty() && (p == de || p.startsWith(de.endsWith('/') ? de : de + '/')); }
static QString limpo(const QString &n) { return n.toLower().remove(QRE("[ _.-]+")); }

// Pastas que juntam vários jogos ou programas: a de um jogo é sempre a de dentro.
static bool ehEstante(const QString &nome)
{
    static const QSet<QString> l{"jogos", "games", "meusjogos", "mygames", "pcgames", "jogospc", "jogosdepc", "jogoswindows", "jogoslinux", "jogosnativos", "goggames", "epicgames", "gog", "epic", "steam",
        "steamlibrary", "steamapps", "common", "heroic", "lutris", "bottles", "programfiles", "programfiles(x86)", "arquivosdeprogramas", "arquivosdeprogramas(x86)", "drivec", "programas", "programs", "apps",
        "applications", "aplicativos", "appimages", "emuladores", "emulators", "emulacao", "emulação", "roms", "isos", "downloads", "download", "transferências", "transferencias", "documentos", "documents",
        "desktop", "áreadetrabalho", "areadetrabalho", "imagens", "pictures", "fotos", "photos", "vídeos", "videos", "músicas", "musicas", "music", "projetos", "projects", "público", "publico", "public",
        "modelos", "templates", "backup", "backups", "biblioteca", "library", "instalados", "installed", "arquivos", "files", "diversos", "coisas", "novapasta", "newfolder", "tmp", "temp"};
    return l.contains(limpo(nome));
}

// Onde o executável costuma ficar dentro do jogo: a raiz está acima.
static bool ehParte(const QString &nome)
{
    static const QSet<QString> l{"bin", "bin32", "bin64", "binary", "binaries", "x64", "x86", "x8664", "amd64", "i386", "i686", "win", "win32", "win64", "wingdk", "windows", "windowsnoeditor", "linux", "linux32", "linux64",
        "linuxnoeditor", "release", "retail", "shipping", "final", "build", "dist", "exe", "system", "system32", "system64", "game", "gamedata", "engine", "client", "launcher", "program", "app", "runtime", "windowsx64", "winx64", "win64shipping"};
    return l.contains(limpo(nome));
}

static bool ehPecaDeJogo(const QString &arquivo)
{
    static const QRE r("\\.(dll|pak|pck|so(\\.\\d+)*|dat|bin|vpk|bsa|ba2|rpa|wad|cpk|arc|forge|bdt|bhd|assets|resource|bundle|info|cat|vdf|x86_64|x86)$|^(unins\\w*|uninstall\\w*)\\.exe$|^(steam_appid|version)\\.txt$|^data\\.win$|^start\\.sh$", QRE::CaseInsensitiveOption);
    return arquivo.contains(r);
}
static bool ehPastaDeJogo(const QString &nome)
{
    static const QSet<QString> l{"data", "content", "assets", "resources", "engine", "redist", "commonredist", "directx", "support", "plugins", "mods", "movies", "sounds", "sound", "audio", "textures", "maps", "levels", "shaders",
        "config", "lib", "libs", "localization", "locale", "lang", "scripts", "renpy", "www", "monobleedingedge", "saves", "save", "dlc", "gamedata", "streamingassets", "packages", "tools", "tool", "editor", "server", "dedicatedserver", "benchmark", "sdk", "battleye", "easyanticheat", "crashreporter", "updater", "thirdparty", "extras", "bonus"};
    return l.contains(limpo(nome)) || nome.endsWith("_Data");
}
static bool abre(const QString &arquivo)
{
    static const QRE r("\\.(exe|x86_64|x86|appimage|bat)$", QRE::CaseInsensitiveOption);
    static const QRE ferramenta("^(unins|uninstall|setup|install|redist|vc_?redist|dxsetup|crash|unitycrash|config|settings|launcher|dotnet|oalinst|physx)", QRE::CaseInsensitiveOption);
    return arquivo.contains(r) && !arquivo.contains(ferramenta);
}

static QStringList arquivosDe(const QString &p) { return QDir(p).entryList(QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot); }
static QStringList pastasDe(const QString &p) { return QDir(p).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks); }

// A pasta tem cara de ser deste jogo, mesmo com o executável mais para dentro?
static bool temPecas(const QString &p, const QString &caminhoUsado)
{
    for (const QString &a : arquivosDe(p)) if (ehPecaDeJogo(a) || abre(a)) return true;
    for (const QString &d : pastasDe(p)) if (d != caminhoUsado && ehPastaDeJogo(d)) return true;
    return false;
}

// Coisas que ninguém guarda na pasta de um jogo. Devolve uma delas.
static QString pessoal(const QString &raiz)
{
    static const QRE doc("\\.(docx?|xlsx?|pptx?|od[tsp]|dwg|dxf|psd|kdbx?|torrent|pst|eml|cr2|nef|heic|sldprt|blend1?|qcow2|vdi|iso|ovpn|crdownload|part)$", QRE::CaseInsensitiveOption);
    static const QRE pacote("\\.(zip|rar|7z|tar\\.\\w+|deb|rpm|flatpakref|msi|apk)$", QRE::CaseInsensitiveOption);
    int pacotes = 0;
    const QStringList soltos = arquivosDe(raiz);
    for (const QString &a : soltos) { if (a.contains(doc)) return a; if (a.contains(pacote) && ++pacotes >= 2) return a; }
    for (const QString &d : pastasDe(raiz)) {
        if (d == ".git" || d == "DCIM") return d;
        if (ehPastaDeJogo(d) || ehParte(d)) continue;
        for (const QString &a : arquivosDe(raiz + '/' + d)) if (a.contains(doc)) return d + '/' + a;
    }
    return {};
}

// Quantas pastas de dentro parecem ser, cada uma, um jogo separado.
static int jogosDentro(const QString &raiz, const QString &caminhoUsado)
{
    int n = 0;
    for (const QString &d : pastasDe(raiz)) {
        if (d == caminhoUsado || ehParte(d) || ehPastaDeJogo(d) || limpo(d).contains("redist")) continue;
        const QStringList a = arquivosDe(raiz + '/' + d);
        const bool solto = std::any_of(a.begin(), a.end(), abre), pecas = std::any_of(a.begin(), a.end(), ehPecaDeJogo) || std::any_of(a.begin(), a.end(), [](const QString &x) { return x.endsWith("_Data"); });
        if (solto && (pecas || !pastasDe(raiz + '/' + d).isEmpty())) ++n;
    }
    return n;
}

QStringList Desinstalador::montagensDe(const QByteArray &m)
{
    QStringList l;
    for (const QByteArray &x : m.split('\n')) {
        QByteArray p = x.split(' ').value(4);
        for (const auto &[de, para] : {std::pair{"\\040", " "}, {"\\011", "\t"}, {"\\012", "\n"}, {"\\134", "\\"}}) p.replace(de, para);
        if (!p.isEmpty()) l << QFile::decodeName(p);
    }
    l.removeDuplicates();
    return l;
}

Desinstalador::Achado Desinstalador::procurar(const QString &arquivo, const QString &argumentos, const Lugar &l)
{
    auto nao = [](const QString &m) { return Achado{{}, m}; };
    const QFileInfo f(arquivo);
    if (!f.isAbsolute() || !f.exists() || !f.isFile()) return nao(tr("O executável não está mais no disco."));
    if (f.isSymLink()) return nao(tr("O executável é um atalho para outro lugar."));
    const QString exe = f.canonicalFilePath(), nome = QFileInfo(exe).fileName(), casa = QFileInfo(l.casa).canonicalFilePath();
    // Um emulador com o jogo nos argumentos: a pasta é do emulador, e serve a outros jogos.
    static const QRE caminho("[/\\\\]\\S");
    if (argumentos.contains(caminho)) return nao(tr("Ele abre outro arquivo pelos argumentos, então a pasta pode ser de um emulador ou de outro programa."));

    auto canonico = [](const QStringList &v) { QSet<QString> s; for (const QString &x : v) { s << QDir::cleanPath(x); if (const QString c = QFileInfo(x).canonicalFilePath(); !c.isEmpty()) s << c; } return s; };
    const QSet<QString> comuns = canonico(l.comuns), montagens = canonico(l.montagens), proibidas = canonico(l.proibidas);
    // Só na pasta da pessoa ou em um disco de dados. Nada do sistema.
    QString base;
    if (dentro(exe, casa)) base = casa;
    for (const QString &m : montagens) {
        static const QRE dados("^/(run/media|media|mnt|var/mnt|var/run/media)/");
        if ((m + '/').contains(dados) && dentro(exe, m) && m.size() > base.size()) base = m;
    }
    if (base.isEmpty() || base == "/") return nao(tr("Ele está em uma pasta do sistema."));
    for (const QString &p : proibidas) if (dentro(exe, p)) return nao(tr("Ele está na pasta de outro programa ou loja, que cuida da própria remoção."));
    if (exe.contains("/steamapps/", Qt::CaseInsensitive)) return nao(tr("Ele está na pasta da Steam. Desinstale por ela."));
    // Pastas escondidas guardam configurações. A exceção é o disco C: de um Windows do Wine.
    const QString rel = exe.mid(base.size());
    static const QRE escondida("/\\.[^/]");
    if (QString r = rel; r.contains(escondida)) {
        const int c = r.indexOf("/drive_c/");
        if (c < 0 || r.mid(c).contains(escondida)) return nao(tr("Ele está em uma pasta escondida, de configurações."));
        if (r.mid(c).startsWith("/drive_c/windows/", Qt::CaseInsensitive)) return nao(tr("Ele está em uma pasta do sistema."));
    }
    auto limite = [&](const QString &p) { return p == base || p == "/" || p == casa || comuns.contains(p) || montagens.contains(p) || proibidas.contains(p) || ehEstante(QFileInfo(p).fileName()); };

    QString raiz = QFileInfo(exe).path(), usado;      // usado: por qual pasta de dentro se chegou
    if (limite(raiz)) {
        if (nome.endsWith(".appimage", Qt::CaseInsensitive)) {
            for (const QString &o : l.outros) if (QFileInfo(o).canonicalFilePath() == exe) return nao(tr("Outro item da biblioteca usa o mesmo arquivo."));
            return {exe, {}, true};
        }
        return nao(tr("O executável está solto em \"%1\", junto de outras coisas.").arg(QFileInfo(raiz).fileName()));
    }
    for (int passo = 0;; ++passo) {
        if (passo > 12) return nao(tr("Não consegui achar com certeza a pasta do jogo."));
        const QString pai = QFileInfo(raiz).path(), este = QFileInfo(raiz).fileName();
        const bool parte = ehParte(este);
        if (limite(pai)) {
            if (parte) return nao(tr("A pasta \"%1\" tem um nome comum demais para eu ter certeza de que é do jogo.").arg(este));
            break;
        }
        if (parte) {
            if (!temPecas(pai, este)) {
                // Duas seguidas ("Binaries/Win64") continuam subindo: quem responde é a pasta de cima.
                if (!ehParte(QFileInfo(pai).fileName())) return nao(tr("Não há sinais suficientes de que \"%1\" é a pasta do jogo.").arg(QFileInfo(pai).fileName()));
            }
            usado = este;
            raiz = pai;
            continue;
        }
        const QStringList soltos = arquivosDe(pai), irmas = pastasDe(pai);
        // Unreal: Jogo/Engine e Jogo/NomeInterno/Binaries/Win64. E quem tem desinstalador, biblioteca da Steam ou da GOG é a raiz.
        const bool unreal = irmas.contains("Engine") && QDir(raiz + "/Binaries").exists();
        static const QRE forte("^(unins\\w*|uninstall\\w*)\\.exe$|^goggame-\\d+\\.info$|^steam_appid\\.txt$|^steam_api(64)?\\.dll$|^UnityPlayer\\.dll$", QRE::CaseInsensitiveOption);
        if (unreal || std::any_of(soltos.begin(), soltos.end(), [](const QString &a) { return a.contains(forte); })) { usado = este; raiz = pai; continue; }
        static const QRE fraco("\\.(dll|exe|pak|pck)$", QRE::CaseInsensitiveOption);
        if (std::any_of(soltos.begin(), soltos.end(), [](const QString &a) { return a.contains(fraco); }))
            return nao(tr("A pasta de cima, \"%1\", também tem arquivos de programa: não dá para saber qual das duas é a do jogo.").arg(QFileInfo(pai).fileName()));
        break;
    }

    // ---- Últimas conferências ----
    if (limite(raiz) || dentro(casa, raiz) || dentro(base, raiz)) return nao(tr("Não consegui achar com certeza a pasta do jogo."));
    for (const QString &m : montagens) if (dentro(m, raiz)) return nao(tr("Há outro disco montado dentro da pasta."));
    for (const QString &p : proibidas + comuns) if (dentro(p, raiz)) return nao(tr("A pasta guarda coisas de outros programas."));
    for (const QString &o : l.outros) {
        const QString c = QFileInfo(o).canonicalFilePath();
        if (dentro(c.isEmpty() ? QDir::cleanPath(o) : c, raiz)) return nao(tr("Há outro item da biblioteca nesta pasta: %1.").arg(QFileInfo(o).fileName()));
    }
    if (const QString p = pessoal(raiz); !p.isEmpty()) return nao(tr("Há arquivos na pasta que não parecem ser do jogo, como \"%1\".").arg(p));
    if (jogosDentro(raiz, usado) >= 2) return nao(tr("A pasta \"%1\" parece guardar mais de um jogo.").arg(QFileInfo(raiz).fileName()));
    return {raiz, {}, false};
}

// Não segue atalhos nem entra em outro disco.
static QString apagarDentro(int fd, dev_t disco, const QString &onde)
{
    DIR *d = ::fdopendir(fd);
    if (!d) { const int e = errno; ::close(fd); return onde + ": " + QString::fromLocal8Bit(std::strerror(e)); }
    QString erro;
    auto falhou = [&](const QString &n) { if (erro.isEmpty()) erro = onde + '/' + n + ": " + QString::fromLocal8Bit(std::strerror(errno)); };
    while (const dirent *e = ::readdir(d)) {
        if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
        struct stat s;
        const QString n = QFile::decodeName(e->d_name);
        if (::fstatat(::dirfd(d), e->d_name, &s, AT_SYMLINK_NOFOLLOW) != 0) { falhou(n); continue; }
        if (S_ISDIR(s.st_mode)) {
            if (s.st_dev != disco) { errno = EXDEV; falhou(n); continue; }
            if ((s.st_mode & 0700) != 0700) (void)!::fchmodat(::dirfd(d), e->d_name, (s.st_mode & 07777) | 0700, 0);
            const int dentro = ::openat(::dirfd(d), e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (dentro < 0) { falhou(n); continue; }
            if (const QString x = apagarDentro(dentro, disco, onde + '/' + n); !x.isEmpty()) { if (erro.isEmpty()) erro = x; continue; }
            if (::unlinkat(::dirfd(d), e->d_name, AT_REMOVEDIR) != 0) falhou(n);
        } else if (::unlinkat(::dirfd(d), e->d_name, 0) != 0) falhou(n);
    }
    ::closedir(d);
    return erro;
}

QString Desinstalador::apagarTudo(const QString &pasta)
{
    const QByteArray p = QFile::encodeName(pasta);
    struct stat s;
    if (::lstat(p.constData(), &s) != 0) return QString::fromLocal8Bit(std::strerror(errno));
    if (S_ISDIR(s.st_mode)) {
        const int fd = ::open(p.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) return QString::fromLocal8Bit(std::strerror(errno));
        if (const QString e = apagarDentro(fd, s.st_dev, pasta); !e.isEmpty()) return e;
        return ::rmdir(p.constData()) == 0 ? QString() : QString::fromLocal8Bit(std::strerror(errno));
    }
    return ::unlink(p.constData()) == 0 ? QString() : QString::fromLocal8Bit(std::strerror(errno));
}

Desinstalador::~Desinstalador() { esperar(); }

void Desinstalador::esperar()
{
    if (m_parar) *m_parar = true;
    for (QThread *t : {m_medindo, m_apagando}) if (t) { t->disconnect(this); t->wait(); delete t; }
    m_medindo = m_apagando = nullptr;
}

QVariantMap Desinstalador::verificar(const QString &id)
{
    if (m_apagando) return {{"id", id}, {"pode", false}, {"motivo", tr("Outro jogo está sendo desinstalado. Espere terminar.")}};
    largar();
    const Pedido p = m_pedido(id);
    QString motivo = m_impedimento ? m_impedimento(id) : QString();
    Achado a;
    if (motivo.isEmpty()) { a = procurar(p.arquivo, p.argumentos, m_lugar()); motivo = a.motivo; }
    m_atual = {{"id", id}, {"nome", p.nome}, {"pode", motivo.isEmpty() && a.certo()}, {"motivo", motivo}, {"pasta", a.pasta}, {"soArquivo", a.soArquivo}, {"bytes", -1.0}, {"apagando", false}};
    if (m_atual["pode"].toBool()) {
        m_parar = std::make_shared<std::atomic_bool>(false);
        auto soma = std::make_shared<double>(0);
        m_medindo = QThread::create([soma, parar = m_parar, pasta = a.pasta] { *soma = Armazenamento::tamanho(pasta, {}, parar.get()); });
        connect(m_medindo, &QThread::finished, this, [this, soma] { m_medindo->deleteLater(); m_medindo = nullptr; m_atual["bytes"] = *soma; emit mudou(); });
        m_medindo->start(QThread::LowPriority);
    }
    emit mudou();
    return m_atual;
}

void Desinstalador::largar()
{
    if (m_apagando) return;
    if (m_medindo) { *m_parar = true; m_medindo->disconnect(this); connect(m_medindo, &QThread::finished, m_medindo, &QObject::deleteLater); if (m_medindo->isFinished()) m_medindo->deleteLater(); m_medindo = nullptr; }
    m_atual.clear();
    emit mudou();
}

void Desinstalador::apagar(const QString &id, const QString &pasta)
{
    if (m_apagando) return;
    const Pedido p = m_pedido(id);
    const QString motivo = m_impedimento ? m_impedimento(id) : QString();
    // O disco pode ter mudado desde a pergunta: só apaga se a resposta ainda for exatamente a que a pessoa leu.
    const Achado a = motivo.isEmpty() ? procurar(p.arquivo, p.argumentos, m_lugar()) : Achado{};
    if (!a.certo() || a.pasta != pasta) {
        emit terminou(id, p.nome, false, motivo.isEmpty() ? tr("A pasta mudou desde a pergunta. Nada foi apagado.") : motivo, 0);
        return;
    }
    const double bytes = m_atual["id"] == id ? m_atual["bytes"].toDouble() : 0;
    largar();
    m_atual = {{"id", id}, {"nome", p.nome}, {"pasta", pasta}, {"apagando", true}};
    emit mudou();
    auto erro = std::make_shared<QString>();
    m_apagando = QThread::create([erro, pasta] { *erro = apagarTudo(pasta); });
    connect(m_apagando, &QThread::finished, this, [this, erro, id, nome = p.nome, bytes] {
        m_apagando->deleteLater();
        m_apagando = nullptr;
        m_atual.clear();
        emit mudou();
        emit terminou(id, nome, erro->isEmpty(), *erro, std::max(0.0, bytes));
    });
    m_apagando->start();
}
