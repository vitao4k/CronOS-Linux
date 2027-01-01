#include "processos.h"
#include <QDir>
#include <QFile>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

static QString g_proc = QStringLiteral("/proc");

void Processos::definirProc(const QString &p) { g_proc = p; }

static QByteArray ler(Processos::Pid pid, const char *arq)
{
    QFile f(g_proc + '/' + QString::number(pid) + '/' + arq);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Devolve { estado, pai }. O nome pode ter espaços e parênteses, por isso corta no último ")".
static bool estado(Processos::Pid pid, char &letra, Processos::Pid &pai)
{
    const QByteArray s = ler(pid, "stat");
    const qsizetype f = s.lastIndexOf(')');
    if (f < 0) return false;
    const QList<QByteArray> c = s.mid(f + 2).split(' ');
    if (c.size() < 2) return false;
    letra = c[0].isEmpty() ? '?' : c[0][0];
    pai = c[1].toLongLong();
    return true;
}

static QList<Processos::Pid> todos()
{
    QList<Processos::Pid> l;
    const QStringList nomes = QDir(g_proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::NoSort);
    for (const QString &n : nomes) {
        bool ok = false;
        const Processos::Pid p = n.toLongLong(&ok);
        if (ok) l.append(p);
    }
    return l;
}

static bool meu(Processos::Pid pid)
{
    struct stat st{};
    return ::stat(QFile::encodeName(g_proc + '/' + QString::number(pid)).constData(), &st) == 0 && st.st_uid == ::getuid();
}

bool Processos::vivo(Pid pid)
{
    char l = 0;
    Pid pai = 0;
    return pid > 0 && estado(pid, l, pai) && l != 'Z' && l != 'X';
}

QByteArray Processos::nome(Pid pid) { return ler(pid, "comm").trimmed(); }

QList<Processos::Pid> Processos::comMarca(const QByteArray &variavel, const QByteArray &valor)
{
    const QByteArray alvo = variavel + '=' + valor;
    QList<Pid> l;
    for (Pid p : todos()) {
        if (p == ::getpid() || !meu(p)) continue;
        const QByteArray env = ler(p, "environ");
        for (qsizetype i = env.indexOf(alvo); i >= 0; i = env.indexOf(alvo, i + 1)) {
            const qsizetype fim = i + alvo.size();
            if ((i == 0 || env[i - 1] == '\0') && (fim >= env.size() || env[fim] == '\0')) {
                if (vivo(p)) l.append(p);
                break;
            }
        }
    }
    return l;
}

QHash<QByteArray, QList<Processos::Pid>> Processos::porMarca(const QByteArray &variavel)
{
    const QByteArray alvo = '\0' + variavel + '=';
    QHash<QByteArray, QList<Pid>> m;
    for (Pid p : todos()) {
        if (p == ::getpid() || !meu(p)) continue;
        const QByteArray env = '\0' + ler(p, "environ") + '\0';
        const qsizetype i = env.indexOf(alvo);
        if (i < 0 || !vivo(p)) continue;
        const qsizetype ini = i + alvo.size();
        m[env.mid(ini, env.indexOf('\0', ini) - ini)].append(p);
    }
    return m;
}

bool Processos::rodando(const QByteArray &n)
{
    for (Pid p : todos()) if (nome(p) == n) return true;
    return false;
}

QList<Processos::Pid> Processos::arvore(Pid raiz)
{
    QMultiHash<Pid, Pid> filhos;
    for (Pid p : todos()) {
        char l = 0;
        Pid pai = 0;
        if (estado(p, l, pai) && l != 'Z') filhos.insert(pai, p);
    }
    QList<Pid> saida;
    if (vivo(raiz)) saida.append(raiz);
    for (qsizetype i = 0; i < saida.size(); ++i)
        for (Pid f : filhos.values(saida[i]))
            if (!saida.contains(f)) saida.append(f);
    return saida;
}

// AppID do processo, se ele for o "reaper" de um jogo. Os instaladores que a Steam roda
// antes do jogo (iscriptevaluator) usam o mesmo AppID e não contam.
static quint32 appidDe(Processos::Pid p)
{
    const QByteArray linha = ler(p, "cmdline");
    if (!linha.contains("SteamLaunch") || linha.contains("iscriptevaluator")) return 0;
    const QList<QByteArray> args = linha.split('\0');
    bool launch = false;
    for (const QByteArray &a : args) {
        if (a == "--") break;  // dali em diante é o comando do jogo
        if (a == "SteamLaunch") launch = true;
        if (launch && a.startsWith("AppId=")) return Processos::vivo(p) ? a.mid(6).toUInt() : 0;
    }
    return 0;
}

Processos::Pid Processos::jogoSteam(quint32 appid)
{
    for (Pid p : todos())
        if (appid && appidDe(p) == appid) return p;
    return 0;
}

QList<quint32> Processos::jogosSteam()
{
    QList<quint32> l;
    for (Pid p : todos())
        if (const quint32 a = appidDe(p); a && !l.contains(a)) l.append(a);
    return l;
}

void Processos::sinal(const QList<Pid> &pids, int s)
{
    for (Pid p : pids)
        if (p > 1 && p != ::getpid()) ::kill(pid_t(p), s);
}
