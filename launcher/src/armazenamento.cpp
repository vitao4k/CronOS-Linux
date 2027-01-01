#include "armazenamento.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QThread>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <set>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using Secoes = QMap<QString, QVariantMap>;
using Objetos = QMap<QDBusObjectPath, Secoes>;
Q_DECLARE_METATYPE(Secoes)
Q_DECLARE_METATYPE(Objetos)
static const QString UDISKS = "org.freedesktop.UDisks2", FS = "org.freedesktop.UDisks2.Filesystem", BLOCO = "org.freedesktop.UDisks2.Block", UNIDADE = "org.freedesktop.UDisks2.Drive";
static const QString SUFIXO = ".cronos-movendo";

Armazenamento::Armazenamento(const QString &casa, const QString &estado, QObject *pai)
    : QObject(pai), m_casa(QFileInfo(casa).canonicalFilePath()), m_arquivoMudanca(estado + "/mudanca.txt")
{
    // O launcher fechou no meio de uma cópia: o jogo continua no lugar antigo, e a cópia pela metade sai.
    if (QFile f(m_arquivoMudanca); f.open(QIODevice::ReadOnly)) {
        const QString p = QString::fromUtf8(f.readAll()).trimmed();
        if (p.endsWith(SUFIXO) && QFileInfo(p).isDir()) fazer([p] { QDir(p).removeRecursively(); }, {});
        f.remove();
    }
}

Armazenamento::~Armazenamento()
{
    *m_parar = true;
    if (m_cancelar) *m_cancelar = true;
    for (QThread *t : std::as_const(m_linhas)) { t->disconnect(this); t->wait(10000); }
}

void Armazenamento::fazer(std::function<void()> trabalho, std::function<void()> depois)
{
    QThread *t = QThread::create([trabalho] {
        ::setpriority(PRIO_PROCESS, 0, 15);   // no Linux vale só para esta linha de execução
        trabalho();
    });
    m_linhas.insert(t);
    connect(t, &QThread::finished, this, [this, t, depois] { m_linhas.remove(t); t->deleteLater(); if (depois) depois(); });
    t->start();
}

// ---- Medir ----
double Armazenamento::tamanho(const QString &pasta, const QSet<QString> &fora, const std::atomic_bool *parar)
{
    struct stat r;
    const QByteArray raiz = QFile::encodeName(pasta);
    if (::lstat(raiz.constData(), &r) != 0) return 0;
    if (!S_ISDIR(r.st_mode)) return S_ISREG(r.st_mode) ? double(r.st_blocks) * 512 : 0;
    double soma = 0;
    std::set<std::pair<dev_t, ino_t>> repetidos;   // o mesmo arquivo com dois nomes só conta uma vez
    std::vector<QByteArray> pilha{raiz};
    while (!pilha.empty()) {
        if (parar && *parar) break;
        const QByteArray p = pilha.back();
        pilha.pop_back();
        DIR *d = ::opendir(p.constData());
        if (!d) continue;
        while (const dirent *e = ::readdir(d)) {
            if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
            struct stat s;
            if (::fstatat(::dirfd(d), e->d_name, &s, AT_SYMLINK_NOFOLLOW) != 0) continue;
            if (s.st_dev != r.st_dev) continue;    // outro disco montado aqui dentro
            if (s.st_nlink > 1 && !S_ISDIR(s.st_mode) && !repetidos.insert({s.st_dev, s.st_ino}).second) continue;
            if (S_ISDIR(s.st_mode)) {
                const QByteArray c = p + '/' + e->d_name;
                if (fora.contains(QFile::decodeName(c))) continue;
                pilha.push_back(c);
            }
            soma += double(s.st_blocks) * 512;
        }
        ::closedir(d);
    }
    return soma;
}

QVariantMap Armazenamento::fisico(const QString &sys, const QString &dispositivo)
{
    auto ler = [](const QString &c) { QFile f(c); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString(); };
    QString nome = QFileInfo(QFileInfo(dispositivo).canonicalFilePath()).fileName();
    if (nome.isEmpty()) nome = QFileInfo(dispositivo).fileName();
    QString p = QFileInfo(sys + "/class/block/" + nome).canonicalFilePath();
    // Disco criptografado ou LVM: o de verdade está em "slaves".
    for (int i = 0; i < 4 && !p.isEmpty(); ++i) {
        const QStringList s = QDir(p + "/slaves").entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System);
        if (s.isEmpty()) break;
        p = QFileInfo(p + "/slaves/" + s.first()).canonicalFilePath();
    }
    if (p.isEmpty()) return {};
    if (QFile::exists(p + "/partition")) p = QFileInfo(p).path();
    const QString bloco = QFileInfo(p).fileName();
    QVariantMap r{{"modelo", ler(p + "/device/model")}, {"removivel", ler(p + "/removable") == "1"}};
    if (const double setores = ler(p + "/size").toDouble(); setores > 0) r["bytes"] = setores * 512;
    if (bloco.startsWith("nvme")) {
        r["tipo"] = "nvme";
        static const QHash<QString, int> geracao{{"2.5", 1}, {"5.0", 2}, {"8.0", 3}, {"16.0", 4}, {"32.0", 5}, {"64.0", 6}};
        const int g = geracao.value(ler(p + "/device/device/current_link_speed").section(' ', 0, 0));
        const QString x = ler(p + "/device/device/current_link_width");
        if (g && !x.isEmpty()) r["ligacao"] = QString("PCIe %1.0 x%2").arg(g).arg(x);
    } else if (p.contains("/usb")) r["tipo"] = "usb";
    else if (bloco.startsWith("mmcblk")) r["tipo"] = "cartao";
    else r["tipo"] = ler(p + "/queue/rotational") == "1" ? "hd" : "ssd";
    return r;
}

QList<Armazenamento::Volume> Armazenamento::volumes() const
{
    QList<Volume> l;
    // O mesmo disco aparece montado em vários lugares (btrfs, sistemas atômicos como o Bazzite): conta uma vez só.
    for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
        const QString d = QString::fromUtf8(v.device()), r = v.rootPath(), f = QString::fromLatin1(v.fileSystemType());
        if (!d.startsWith("/dev/") || d.startsWith("/dev/loop") || !v.isReady() || v.bytesTotal() < 4000000000LL) continue;
        if (f == "squashfs" || f == "erofs" || f == "iso9660" || r.startsWith("/boot") || r.startsWith("/efi")) continue;
        int n = 0;
        while (n < l.size() && l[n].dispositivo != d) ++n;
        if (n == l.size()) l << Volume{d, r, f, v.name(), double(v.bytesTotal()), double(v.bytesAvailable()), false, false};
        Volume &x = l[n];
        if (r == "/" || r == "/sysroot" || r == "/usr" || r == "/var" || r == "/etc") x.sistema = true;
        if (r.size() < x.raiz.size()) x.raiz = r;
    }
    const QString casa = QString::fromUtf8(QStorageInfo(m_casa).device());
    for (Volume &x : l) {
        x.casa = x.dispositivo == casa;
        if (x.sistema) x.raiz = "/";
    }
    std::stable_sort(l.begin(), l.end(), [](const Volume &a, const Volume &b) { return (a.sistema || a.casa) > (b.sistema || b.casa); });
    return l;
}

static QString capacidade(double b)
{
    return b >= 999e9 ? QString::number(b / 1e12, 'f', b / 1e12 < 9.95 && std::fmod(b / 1e11, 10) >= 0.5 ? 1 : 0).replace('.', ',') + " TB" : QString::number(b / 1e9, 'f', 0) + " GB";
}

void Armazenamento::lerDiscos()
{
    static const QHash<QString, QString> nomes{{"nvme", tr("SSD NVMe")}, {"ssd", tr("SSD")}, {"hd", tr("HD")}, {"usb", tr("Disco USB")}, {"cartao", tr("Cartão de memória")}};
    m_discos.clear();
    const auto l = volumes();
    for (const Volume &v : l) {
        const QVariantMap f = fisico("/sys", v.dispositivo);
        const QString tipo = f["tipo"].toString();
        const bool externo = tipo == "usb" || tipo == "cartao" || f["removivel"].toBool();
        QStringList detalhe;
        if (const double b = f["bytes"].toDouble(); b > 0) detalhe << capacidade(b);
        if (!f["modelo"].toString().isEmpty()) detalhe << f["modelo"].toString();
        if (!f["ligacao"].toString().isEmpty()) detalhe << f["ligacao"].toString();
        const bool windows = v.formato.contains("fat") || v.formato.startsWith("ntfs") || v.formato == "fuseblk";
        const QString geral = nomes.value(tipo, tr("Disco"));
        m_discos << QVariantMap{{"nome", externo && !v.nome.isEmpty() ? v.nome : geral + (v.sistema ? tr(" do sistema") : externo ? QString() : tr(" interno"))},
                                {"tipo", tipo}, {"detalhe", detalhe.join("  •  ")}, {"formato", v.formato == "fuseblk" ? "ntfs" : v.formato}, {"montado", v.raiz},
                                {"total", v.total}, {"livre", v.livre}, {"externo", externo}, {"bloco", v.dispositivo}, {"windows", windows}};
    }
    for (const QVariant &s : std::as_const(m_soltos)) m_discos << s;
}

void Armazenamento::lerExternos()
{
    static const bool feito = [] { qDBusRegisterMetaType<Secoes>(); qDBusRegisterMetaType<Objetos>(); return true; }();
    Q_UNUSED(feito)
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(UDISKS, "/org/freedesktop/UDisks2", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"), 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        const QDBusMessage r = w->reply();
        w->deleteLater();
        if (r.type() != QDBusMessage::ReplyMessage) return;
        const Objetos o = qdbus_cast<Objetos>(r.arguments().value(0));
        m_soltos.clear();
        m_objetos.clear();
        m_unidades.clear();
        for (auto it = o.cbegin(); it != o.cend(); ++it) {
            if (!it->contains(FS) || !it->contains(BLOCO)) continue;
            const QVariantMap b = (*it)[BLOCO];
            const QString disp = QString::fromUtf8(b["Device"].toByteArray().constData());
            const QDBusObjectPath unidade = b["Drive"].value<QDBusObjectPath>();
            const QVariantMap u = o.value(unidade).value(UNIDADE);
            if (!u["Removable"].toBool() && u["ConnectionBus"].toString() != "usb" && u["ConnectionBus"].toString() != "sdio") continue;
            m_objetos[disp] = it.key().path();
            m_unidades[disp] = unidade.path();
            const auto pontos = qdbus_cast<QList<QByteArray>>((*it)[FS]["MountPoints"]);
            if (!pontos.isEmpty() || b["HintIgnore"].toBool() || b["Size"].toDouble() < 1e9) continue;
            const QString rotulo = b["IdLabel"].toString(), modelo = (u["Vendor"].toString() + ' ' + u["Model"].toString()).simplified();
            m_soltos << QVariantMap{{"nome", rotulo.isEmpty() ? tr("Disco USB") : rotulo}, {"tipo", "usb"}, {"detalhe", (QStringList{capacidade(b["Size"].toDouble())} + (modelo.isEmpty() ? QStringList() : QStringList{modelo})).join("  •  ")},
                                    {"formato", b["IdType"].toString()}, {"montado", QString()}, {"total", b["Size"].toDouble()}, {"livre", 0}, {"externo", true}, {"bloco", disp}};
        }
        lerDiscos();
        emit mudou();
    });
}

QHash<QString, QStringList> Armazenamento::pastasDeCache(const QString &casa, const Fontes &f)
{
    QHash<QString, QStringList> r;
    QSet<QString> instalados;
    for (const QString &a : f.steamapps)
        for (QString m : QDir(a).entryList({"appmanifest_*.acf"}, QDir::Files)) instalados.insert(m.remove("appmanifest_").remove(".acf"));
    for (const QString &a : f.steamapps)
        for (const QFileInfo &d : QDir(a + "/shadercache").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks))
            r[instalados.contains(d.fileName()) ? "steam" : "orfaos"] << d.filePath();
    for (const QString &c : {casa + "/.cache", casa + "/.var/app/com.valvesoftware.Steam/cache"})
        for (const QFileInfo &d : QDir(c).entryInfoList({"mesa_shader_cache*", "radv_builtin_shaders*"}, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks)) r["mesa"] << d.filePath();
    auto por = [&](const char *id, const QString &p) { if (const QFileInfo i(p); i.isDir() && !i.isSymLink()) r[id] << p; };
    por("miniaturas", casa + "/.cache/thumbnails");
    if (!f.imagens.isEmpty()) por("capas", f.imagens);
    por("lixeira", casa + "/.local/share/Trash/files");
    por("lixeira", casa + "/.local/share/Trash/info");
    return r;
}

void Armazenamento::atualizar(bool medir)
{
    lerDiscos();
    lerExternos();
    emit mudou();
    if (!medir || m_medindo || m_limpando || !m_fontes) return;
    m_medindo = true;
    emit mudou();
    struct Resultado { QVariantMap resumo; QVariantList jogos, limpezas; };
    auto r = std::make_shared<Resultado>();
    const Fontes f = m_fontes();
    const auto vols = volumes();
    fazer([r, f, vols, casa = m_casa, parar = m_parar] {
        auto real = [](const QString &p) { return QFileInfo(p).canonicalFilePath(); };
        auto disco = [](const QString &p) { return QString::fromUtf8(QStorageInfo(p).device()); };
        QHash<QString, double> porDisco;
        QSet<QString> fora;
        double jogos = 0, proton = 0;
        QList<QPair<double, QVariantMap>> lista;
        for (const Jogo &j : f.jogos) {
            const QString p = real(j.pasta);
            if (p.isEmpty() || p == casa || p == "/" || casa.startsWith(p + '/') || fora.contains(p)) continue;
            const double b = tamanho(p, {}, parar.get());
            fora.insert(p);
            jogos += b;
            porDisco[disco(p)] += b;
            lista << qMakePair(b, QVariantMap{{"id", j.id}, {"nome", j.nome}, {"pasta", p}, {"origem", j.origem}, {"bytes", b}, {"disco", disco(p)}});
        }
        for (const QString &x : f.proton) {
            const QString p = real(x);
            if (p.isEmpty() || p == casa || fora.contains(p)) continue;
            const double b = tamanho(p, fora, parar.get());
            fora.insert(p);
            proton += b;
            porDisco[disco(p)] += b;
        }
        const double resto = tamanho(casa, fora, parar.get());
        double total = 0, livre = 0, sistema = 0, outros = 0;
        for (const Volume &v : vols) {
            total += v.total;
            livre += v.livre;
            const double sobra = std::max(0.0, v.total - v.livre - porDisco.value(v.dispositivo));
            const double pessoal = v.sistema ? (v.casa ? std::min(resto, sobra) : 0) : sobra;
            outros += pessoal;
            sistema += sobra - pessoal;
        }
        std::stable_sort(lista.begin(), lista.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        for (const auto &x : std::as_const(lista)) r->jogos << x.second;
        r->resumo = {{"total", total}, {"livre", livre}, {"jogos", jogos}, {"proton", proton}, {"sistema", sistema}, {"outros", outros}};
        const auto caches = pastasDeCache(casa, f);
        for (const char *id : {"orfaos", "miniaturas", "capas", "steam", "mesa", "lixeira"}) {
            double b = 0;
            for (const QString &p : caches.value(id)) b += tamanho(p, {}, parar.get());
            r->limpezas << QVariantMap{{"id", id}, {"bytes", b}};
        }
    }, [this, r] {
        m_medindo = false;
        m_resumo = r->resumo;
        m_jogos = r->jogos;
        m_limpezas = r->limpezas;
        lerDiscos();
        emit mudou();
    });
}

// ---- Limpar ----
void Armazenamento::limpar(const QStringList &ids)
{
    if (m_limpando || m_medindo || !m_fontes || ids.isEmpty()) return;
    m_limpando = true;
    emit mudou();
    auto livrou = std::make_shared<double>(0);
    auto falhou = std::make_shared<bool>(false);
    const auto caches = pastasDeCache(m_casa, m_fontes());
    fazer([=] {
        for (const QString &id : ids)
            for (const QString &p : caches.value(id)) {
                const double b = tamanho(p);
                const QFileInfo i(p);
                const bool ok = i.isDir() ? QDir(p).removeRecursively() : QFile::remove(p);
                *livrou += b - (ok ? 0 : tamanho(p));
                *falhou |= !ok;
            }
    }, [=, this] {
        m_limpando = false;
        emit avisou(*livrou < 1e6 ? tr("Não havia o que limpar.") : tr("%1 liberados.").arg(*livrou >= 1e9 ? QString::number(*livrou / 1e9, 'f', 1).replace('.', ',') + " GB" : QString::number(*livrou / 1e6, 'f', 0) + " MB")
                        + (*falhou ? ' ' + tr("Alguns arquivos estavam em uso e ficaram.") : QString()), *livrou < 1e6 && *falhou);
        atualizar();
    });
}

bool Armazenamento::conferir(double minimo)
{
    const qint64 agora = QDateTime::currentSecsSinceEpoch();
    if (m_limpando || m_medindo || !m_fontes || agora - m_ultimaLimpeza < 6 * 3600) return false;
    if (QStorageInfo(m_casa).bytesAvailable() >= minimo) return false;
    m_ultimaLimpeza = agora;
    limpar({"orfaos", "miniaturas"});
    return true;
}

// ---- Mover ----
static QString motivo(const QString &arquivo)
{
    const int e = errno;
    if (e == ENOSPC || e == EDQUOT) return Armazenamento::tr("O disco de destino ficou sem espaço.");
    if (e == EPERM || e == EOPNOTSUPP) return Armazenamento::tr("O disco de destino não aceita um dos arquivos do jogo (%1). Use um disco em ext4 ou btrfs.").arg(QFileInfo(arquivo).fileName());
    return Armazenamento::tr("Falha ao copiar %1: %2.").arg(QFileInfo(arquivo).fileName(), QString::fromLocal8Bit(std::strerror(e)));
}

QString Armazenamento::copiar(const QString &de, const QString &para, const std::function<bool(double)> &andou)
{
    const QByteArray d = QFile::encodeName(de), p = QFile::encodeName(para);
    struct stat s;
    if (::lstat(d.constData(), &s) != 0) return motivo(de);
    if (S_ISLNK(s.st_mode)) {
        QByteArray alvo(8192, 0);
        const ssize_t n = ::readlink(d.constData(), alvo.data(), size_t(alvo.size()) - 1);
        if (n < 0) return motivo(de);
        alvo.truncate(n);
        return ::symlink(alvo.constData(), p.constData()) == 0 ? QString() : motivo(de);
    }
    const timespec datas[2] = {s.st_atim, s.st_mtim};
    if (S_ISDIR(s.st_mode)) {
        if (::mkdir(p.constData(), 0700) != 0) return motivo(de);
        for (const QString &n : QDir(de).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
            if (const QString e = copiar(de + '/' + n, para + '/' + n, andou); !e.isEmpty()) return e;
        ::chmod(p.constData(), s.st_mode & 07777);   // FAT e NTFS não guardam permissões: tudo bem
        ::utimensat(AT_FDCWD, p.constData(), datas, 0);
        return {};
    }
    if (!S_ISREG(s.st_mode)) return {};   // sockets e afins não fazem parte de um jogo
    const int a = ::open(d.constData(), O_RDONLY | O_CLOEXEC);
    if (a < 0) return motivo(de);
    const int b = ::open(p.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (b < 0) { const QString e = motivo(de); ::close(a); return e; }
    ::posix_fadvise(a, 0, 0, POSIX_FADV_SEQUENTIAL);
    static thread_local std::vector<char> memoria(4 << 20);
    QString erro;
    off_t copiado = 0;
    for (;;) {
        const ssize_t n = ::read(a, memoria.data(), memoria.size());
        if (n < 0) { if (errno == EINTR) continue; erro = motivo(de); break; }
        if (n == 0) break;
        ssize_t w = 0;
        while (w < n) {
            const ssize_t k = ::write(b, memoria.data() + w, size_t(n - w));
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) { erro = motivo(de); break; }
            w += k;
        }
        if (!erro.isEmpty()) break;
        copiado += n;
        if (!andou(double(n))) { erro = "cancelado"; break; }
    }
    if (erro.isEmpty() && copiado != s.st_size) erro = tr("%1 mudou durante a cópia.").arg(QFileInfo(de).fileName());
    // Garante que está no disco: o original vai ser apagado depois.
    if (erro.isEmpty() && ::fdatasync(b) != 0) erro = motivo(de);
    ::fchmod(b, s.st_mode & 07777);
    ::futimens(b, datas);
    ::close(a);
    if (::close(b) != 0 && erro.isEmpty()) erro = motivo(de);
    return erro;
}

QString Armazenamento::mover(const QString &id, const QString &base)
{
    if (!m_mudanca.isEmpty()) return tr("Espere terminar a mudança de %1.").arg(m_mudanca["nome"].toString());
    if (!m_fontes || !m_registro) return tr("Nada para mover.");
    Jogo jogo;
    for (const Jogo &j : m_fontes().jogos) if (j.id == id) jogo = j;
    if (jogo.id.isEmpty() || (jogo.origem != "epic" && jogo.origem != "gog")) return tr("Só dá para mover daqui os jogos da Epic e da GOG.");
    if (m_impedimento) if (const QString m = m_impedimento(id); !m.isEmpty()) return m;
    const QString de = QFileInfo(jogo.pasta).canonicalFilePath();
    if (de.isEmpty() || de == m_casa || m_casa.startsWith(de + '/') || de.count('/') < 2) return tr("A pasta do jogo não foi encontrada.");
    if (!QDir().mkpath(base) || !QFileInfo(base).isWritable()) return tr("Não é possível gravar em %1.").arg(base);
    const QString destino = QFileInfo(base).canonicalFilePath(), para = destino + '/' + QFileInfo(de).fileName(), meio = destino + "/." + QFileInfo(de).fileName() + SUFIXO;
    if (para == de) return tr("O jogo já está nesse lugar.");
    if ((destino + '/').startsWith(de + '/')) return tr("O destino não pode ficar dentro da pasta do jogo.");
    if (QFileInfo::exists(para)) return tr("Já existe uma pasta %1 no destino.").arg(QFileInfo(para).fileName());

    m_cancelar = std::make_shared<std::atomic_bool>(false);
    m_mudanca = {{"id", id}, {"nome", jogo.nome}, {"feito", 0.0}, {"total", 0.0}, {"fase", "medindo"}};
    emit mudancaMudou();
    QDir().mkpath(QFileInfo(m_arquivoMudanca).path());
    if (QFile f(m_arquivoMudanca); f.open(QIODevice::WriteOnly)) f.write(meio.toUtf8());

    auto erro = std::make_shared<QString>();
    auto cancelar = m_cancelar;
    QPointer<Armazenamento> eu(this);
    fazer([=] {
        QDir(meio).removeRecursively();
        if (::rename(QFile::encodeName(de).constData(), QFile::encodeName(para).constData()) == 0) return;   // mesmo disco: na hora
        const double total = tamanho(de, {}, cancelar.get()), livre = double(QStorageInfo(destino).bytesAvailable());
        if (livre < total * 1.02 + 1e9) { *erro = tr("Faltam %1 GB livres no destino.").arg(QString::number((total * 1.02 + 1e9 - livre) / 1e9, 'f', 1).replace('.', ',')); return; }
        double feito = 0;
        qint64 avisado = 0;
        *erro = copiar(de, meio, [&](double n) {
            feito += n;
            if (const qint64 t = QDateTime::currentMSecsSinceEpoch(); t - avisado > 400) {
                avisado = t;
                QMetaObject::invokeMethod(QCoreApplication::instance(), [eu, feito, total] {
                    if (!eu || eu->m_mudanca.isEmpty()) return;
                    eu->m_mudanca["fase"] = "copiando";
                    eu->m_mudanca["feito"] = std::min(feito, total);
                    eu->m_mudanca["total"] = total;
                    emit eu->mudancaMudou();
                }, Qt::QueuedConnection);
            }
            return !*cancelar;
        });
        if (erro->isEmpty() && *cancelar) *erro = "cancelado";
        if (erro->isEmpty() && ::rename(QFile::encodeName(meio).constData(), QFile::encodeName(para).constData()) != 0) *erro = motivo(para);
        if (!erro->isEmpty()) QDir(meio).removeRecursively();
    }, [=, this] {
        auto fim = [this, jogo](const QString &texto, bool ruim) {
            QFile::remove(m_arquivoMudanca);
            m_mudanca.clear();
            emit mudancaMudou();
            emit avisou(texto, ruim);
            atualizar();
        };
        if (!erro->isEmpty()) { fim(*erro == "cancelado" ? tr("Mudança cancelada. %1 continua onde estava.").arg(jogo.nome) : *erro, *erro != "cancelado"); return; }
        m_mudanca["fase"] = "terminando";
        emit mudancaMudou();
        // Só apaga o original depois que a loja aceitou o lugar novo. Se ela recusar, volta tudo.
        m_registro(jogo, para, [=, this](const QString &e) {
            const bool copiou = QFileInfo::exists(de);
            if (e.isEmpty()) {
                fazer([=] { if (copiou) QDir(de).removeRecursively(); }, [=] { fim(tr("%1 agora está em %2.").arg(jogo.nome, destino), false); });
            } else {
                fazer([=] {
                    if (copiou) QDir(para).removeRecursively();
                    else ::rename(QFile::encodeName(para).constData(), QFile::encodeName(de).constData());
                }, [=] { fim(e, true); });
            }
        });
    });
    return {};
}

void Armazenamento::cancelarMudanca() { if (m_cancelar && m_mudanca["fase"] != "terminando") *m_cancelar = true; }

// ---- Discos externos (UDisks, sem administrador) ----
void Armazenamento::chamarDisco(const QString &caminho, const QString &interface, const QString &metodo, std::function<void(const QString &, const QString &)> pronto)
{
    QDBusMessage m = QDBusMessage::createMethodCall(UDISKS, caminho, interface, metodo);
    m << QVariantMap();
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 60000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, pronto] {
        const QDBusMessage r = w->reply();
        w->deleteLater();
        const bool ruim = r.type() == QDBusMessage::ErrorMessage;
        pronto(ruim ? (r.errorName().isEmpty() ? "erro" : r.errorName()) : QString(), ruim ? r.errorMessage() : r.arguments().value(0).toString());
    });
}

void Armazenamento::montar(const QString &bloco)
{
    if (!m_objetos.contains(bloco)) return;
    chamarDisco(m_objetos[bloco], FS, "Mount", [this](const QString &e, const QString &t) {
        emit avisou(e.isEmpty() ? tr("Disco pronto em %1.").arg(t) : tr("Não consegui abrir o disco: %1").arg(t), !e.isEmpty());
        atualizar();
    });
}

void Armazenamento::ejetar(const QString &bloco)
{
    if (!m_objetos.contains(bloco)) return;
    chamarDisco(m_objetos[bloco], FS, "Unmount", [this, u = m_unidades.value(bloco)](const QString &e, const QString &t) {
        if (!e.isEmpty()) {
            emit avisou(e.contains("Busy") || t.contains("busy") ? tr("O disco está em uso. Feche o que estiver usando os arquivos dele e tente de novo.") : tr("Não consegui remover o disco: %1").arg(t), true);
            return;
        }
        chamarDisco(u, UNIDADE, "PowerOff", [this](const QString &, const QString &) {   // nem todo leitor desliga; desmontado já é seguro
            emit avisou(tr("Pode desconectar o disco."), false);
            atualizar();
        });
    });
}
