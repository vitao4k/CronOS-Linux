#include "enxuto.h"
#include "desinstalador.h"
#include <QDateTime>
#include <QFile>
#include <QThread>
#include <QDirIterator>
#include <fcntl.h>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/vfs.h>
#include <unistd.h>

#ifndef MADV_POPULATE_READ
#define MADV_POPULATE_READ 22
#endif
#ifndef MADV_PAGEOUT
#define MADV_PAGEOUT 21
#endif

static QByteArray ler(const QString &f) { QFile a(f); return a.open(QIODevice::ReadOnly) ? a.readAll() : QByteArray(); }
static qint64 campo(const QByteArray &t, const char *nome)
{
    const qsizetype i = t.indexOf(nome);
    return i < 0 ? 0 : t.mid(i + qstrlen(nome), 40).simplified().split(' ').value(0).toLongLong() * 1024;
}

Enxuto::Enxuto(const QString &raiz, QObject *pai) : QObject(pai), m_raiz(raiz)
{
    m_relogio.setSingleShot(true);
    connect(&m_relogio, &QTimer::timeout, this, &Enxuto::guardar);
}

Enxuto::~Enxuto() { for (int i = 0; m_trabalhando && i < 300; ++i) QThread::msleep(10); }

bool Enxuto::pode() const
{
    return ler(m_raiz + "/proc/swaps").contains("/dev/zram") && campo(ler(m_raiz + "/proc/meminfo"), "SwapFree:") > 256ll << 20;
}

QPair<qint64, qint64> Enxuto::uso(const QByteArray &s) { return {campo(s, "RssAnon:"), campo(s, "VmSwap:")}; }

QList<QPair<quintptr, quintptr>> Enxuto::pedacos(const QByteArray &maps)
{
    QList<QPair<quintptr, quintptr>> r;
    for (const QByteArray &l : maps.split('\n')) {
        const QList<QByteArray> c = l.simplified().split(' ');
        if (c.size() < 5 || c[1].size() < 4 || c[1][0] != 'r' || c[1][1] != 'w' || c[1][3] != 'p') continue;
        // Sem arquivo (número 0): a memória comum. Com arquivo, só as variáveis das bibliotecas, que são cópias nossas.
        const QByteArray nome = c.value(5);
        if (nome.startsWith("/dev/") || nome.startsWith("[v")) continue;
        const QList<QByteArray> p = c[0].split('-');
        const quintptr a = p.value(0).toULongLong(nullptr, 16), b = p.value(1).toULongLong(nullptr, 16);
        if (b > a) r << qMakePair(a, b);
    }
    return r;
}

QList<QPair<quintptr, quintptr>> Enxuto::pedacosDe(const QByteArray &maps, const QByteArray &pasta)
{
    QList<QPair<quintptr, quintptr>> r;
    if (pasta.size() < 2) return r;
    for (const QByteArray &l : maps.split('\n')) {
        const QList<QByteArray> c = l.simplified().split(' ');
        if (c.size() < 6 || !c[5].startsWith(pasta + '/') || c[1].startsWith("rw")) continue;
        const QList<QByteArray> p = c[0].split('-');
        const quintptr a = p.value(0).toULongLong(nullptr, 16), b = p.value(1).toULongLong(nullptr, 16);
        if (b > a) r << qMakePair(a, b);
    }
    return r;
}

bool Enxuto::naMemoria(const QString &pasta)
{
    struct statfs s;
    return !pasta.isEmpty() && ::statfs(QFile::encodeName(pasta).constData(), &s) == 0 && s.f_type == 0x01021994;
}

static void mandar(quintptr a, quintptr b)
{
    constexpr quintptr parte = 1 << 20;
    for (quintptr p = a; p < b; p += parte) ::madvise(reinterpret_cast<void *>(p), std::min(parte, b - p), MADV_PAGEOUT);
}

qint64 Enxuto::guardarArquivos(const QString &pasta)
{
    qint64 soma = 0;
    for (QDirIterator i(pasta, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories); i.hasNext();) {
        const QByteArray f = QFile::encodeName(i.next());
        const qint64 n = i.fileInfo().size();
        if (n < 65536) continue;
        const int fd = ::open(f.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) continue;
        // Só vai para a swap o que está ligado a um endereço: liga, manda e desliga.
        if (void *m = ::mmap(nullptr, size_t(n), PROT_READ, MAP_SHARED, fd, 0); m != MAP_FAILED) {
            if (::madvise(m, size_t(n), MADV_POPULATE_READ) == 0) { mandar(quintptr(m), quintptr(m) + quintptr(n)); soma += n; }
            ::munmap(m, size_t(n));
        }
        ::close(fd);
    }
    return soma;
}

QStringList Enxuto::sobras(const QString &tmp, const QString &proc, int minutos)
{
    QStringList l;
    for (const QFileInfo &d : QDir(tmp).entryInfoList({"appimage_extracted_*"}, QDir::Dirs | QDir::NoSymLinks))
        if (d.ownerId() == ::getuid() && d.metadataChangeTime().secsTo(QDateTime::currentDateTime()) >= minutos * 60
            && QFileInfo(d.filePath() + "/usr/bin/cronos-launcher").isFile()) l << d.filePath();
    if (l.isEmpty()) return l;
    for (const QString &p : QDir(proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!p[0].isDigit()) continue;
        const QByteArray usa = ler(proc + '/' + p + "/cmdline") + ler(proc + '/' + p + "/maps");
        l.removeIf([&](const QString &d) { return usa.contains(QFile::encodeName(d)); });
    }
    return l;
}

void Enxuto::limparSobras()
{
    if (!qEnvironmentVariable("APPDIR").contains("/appimage_extracted_")) return;
    QThread *t = QThread::create([] { for (const QString &d : sobras(QFileInfo(qEnvironmentVariable("APPDIR")).path(), "/proc")) Desinstalador::apagarTudo(d); });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowestPriority);
}

void Enxuto::situacao(bool jogo, bool ligado)
{
    const bool quer = jogo && ligado;
    if (quer == m_quer) return;
    m_quer = quer;
    m_vezes = 0;
    if (quer) m_relogio.start(m_espera); else m_relogio.stop();
}

void Enxuto::guardar()
{
    if (!m_quer || m_trabalhando || !pode()) return;
    m_trabalhando = true;
    const auto antes = uso(ler("/proc/self/status"));
    // Em outra linha de execução e com a menor prioridade: o jogo e a leitura do controle não esperam por isto.
    QThread *t = QThread::create([aberto = m_vezes == 0 ? qEnvironmentVariable("APPDIR") : QString()] {
        ::setpriority(PRIO_PROCESS, 0, 19);
        ::malloc_trim(0);
        const QByteArray maps = ler("/proc/self/maps");
        for (const auto &[a, b] : pedacos(maps)) mandar(a, b);
        if (!naMemoria(aberto)) return;
        for (const auto &[a, b] : pedacosDe(maps, QFile::encodeName(aberto))) mandar(a, b);
        guardarArquivos(aberto);
    });
    connect(t, &QThread::finished, this, [this, t, antes] {
        t->deleteLater();
        m_trabalhando = false;
        // Um instante depois, o que está em uso já voltou: aí a medida é a verdadeira.
        QTimer::singleShot(2000, this, [this, antes] {
            const auto agora = uso(ler("/proc/self/status"));
            m_medida = {{"antes", antes.first + antes.second}, {"agora", agora.first}, {"guardado", agora.second}};
            emit mudou();
        });
        // Mais uma vez, para o que só foi usado enquanto o jogo abria.
        if (m_quer && ++m_vezes < 2) m_relogio.start(m_espera * 5);
    });
    t->start(QThread::LowestPriority);
}
