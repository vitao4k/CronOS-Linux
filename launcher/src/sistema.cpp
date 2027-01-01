#include "sistema.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QFileInfo>
#include <QSysInfo>
#include <pwd.h>
#include <unistd.h>
#include <sys/statvfs.h>

Sistema::Sistema(QObject *pai) : QObject(pai)
{
    connect(&m_timer, &QTimer::timeout, this, &Sistema::atualizar);
    m_timer.start(10000);
    m_relogio.setSingleShot(true);
    connect(&m_relogio, &QTimer::timeout, this, &Sistema::atualizarHora);
    atualizar();
    atualizarHora();
}

void Sistema::atualizarHora()
{
    const QTime t = QTime::currentTime();
    m_hora = t.toString("HH:mm");
    emit horaMudou();
    // Acorda só na virada do minuto.
    m_relogio.start(60000 - (t.second() * 1000 + t.msec()) + 20);
}

QString Sistema::kernel() const
{
    // "7.3.11-2-cachyos" -> "7.3.11"
    return QSysInfo::kernelVersion().section('-', 0, 0);
}

QString Sistema::usuario() const
{
    if (const passwd *p = getpwuid(getuid())) {
        const QString nome = QString::fromLocal8Bit(p->pw_gecos).section(',', 0, 0).trimmed();
        return nome.isEmpty() ? QString::fromLocal8Bit(p->pw_name) : nome;
    }
    return tr("Jogador");
}

QString Sistema::foto() const
{
    const passwd *p = getpwuid(getuid());
    for (const QString &f : {m_dados + "/perfil.png", QDir::homePath() + "/.face.icon", QDir::homePath() + "/.face", p ? "/var/lib/AccountsService/icons/" + QString::fromLocal8Bit(p->pw_name) : QString()})
        if (!f.isEmpty() && QFileInfo(f).isFile() && QFileInfo(f).isReadable()) return f;
    return {};
}

bool Sistema::guardarFoto(const QString &arquivo)
{
    const QString para = m_dados + "/perfil.png";
    bool ok = true;
    if (arquivo.isEmpty()) ok = !QFile::exists(para) || QFile::remove(para);
    else {
        QImageReader l(arquivo);
        l.setAutoTransform(true);
        const QImage i = l.read();
        // Guarda uma cópia pequena: a original pode ser apagada ou estar em um pendrive.
        ok = !i.isNull() && i.scaled(512, 512, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).save(para, "PNG");
    }
    ++m_revisaoFoto;
    emit fotoMudou();
    return ok;
}

static QString ler(const QString &arq)
{
    QFile f(arq);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

static QString tamanho(double b)
{
    const double gb = b / 1e9;
    if (gb >= 1000) return QString::number(gb / 1000, 'f', 1).replace('.', ',').replace(",0", "") + " TB";
    return QString::number(qRound(gb)) + " GB";
}

void Sistema::atualizar()
{
    // direto do sistema: o QStorageInfo depende da lista de montagens, que nem sempre inclui a raiz
    struct statvfs s {};
    const bool lido = statvfs(QFile::encodeName(QDir::homePath()).constData(), &s) == 0 && s.f_blocks > 0;
    const qint64 bloco = qint64(s.f_frsize);
    const QString disco = !lido ? QString() : tr("%1 livres de %2").arg(tamanho(bloco * qint64(s.f_bavail)), tamanho(bloco * qint64(s.f_blocks)));
    QString rede;
    const QDir redes("/sys/class/net");
    for (const QString &n : redes.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = redes.filePath(n);
        // Só placas físicas; ignora lo, docker, VPN etc.
        if (!QFile::exists(base + "/device") || ler(base + "/operstate") != "up") continue;
        if (!QFile::exists(base + "/wireless")) { rede = "cabo"; break; }
        rede = "wifi";
    }
    const bool bt = !QDir("/sys/class/bluetooth").entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
    if (disco == m_disco && rede == m_rede && bt == m_bluetooth) return;
    m_disco = disco;
    m_rede = rede;
    m_bluetooth = bt;
    emit mudou();
}

QString Sistema::tempoRelativo(qint64 ms) const
{
    if (ms <= 0) return tr("Nunca jogado");
    const qint64 min = (QDateTime::currentMSecsSinceEpoch() - ms) / 60000;
    if (min < 1) return tr("agora mesmo");
    if (min < 60) return min == 1 ? tr("há 1 minuto") : tr("há %1 minutos").arg(min);
    if (min < 60 * 24) return min < 120 ? tr("há 1 hora") : tr("há %1 horas").arg(min / 60);
    const qint64 dias = QDateTime::fromMSecsSinceEpoch(ms).date().daysTo(QDate::currentDate());
    if (dias <= 1) return tr("ontem");
    if (dias < 30) return tr("há %1 dias").arg(dias);
    return tr("em %1").arg(QDateTime::fromMSecsSinceEpoch(ms).toString("dd/MM/yyyy"));
}

QString Sistema::duracao(int s) const
{
    if (s <= 0) return tr("Nenhum tempo registrado");
    const int m = s / 60;
    if (m < 1) return tr("menos de 1 min");
    if (m < 60) return tr("%1 min").arg(m);
    return m % 60 ? tr("%1 h %2 min").arg(m / 60).arg(m % 60) : tr("%1 h").arg(m / 60);
}

QString Sistema::juntarComando(const QStringList &c) const
{
    QStringList s;
    for (const QString &p : c) s << (p.contains(' ') || p.isEmpty() ? '"' + p + '"' : p);
    return s.join(' ');
}

void Sistema::marcarAbertura(const QString &pasta, const QString &boot)
{
    QFile b(boot), f(pasta + "/cronos-abriu");
    const QByteArray agora = b.open(QIODevice::ReadOnly) ? b.readAll().trimmed() : QByteArray();
    if (pasta.isEmpty() || agora.isEmpty()) return;
    m_primeiraVez = !(f.open(QIODevice::ReadOnly) && f.readAll() == agora);
    f.close();
    if (m_primeiraVez && f.open(QIODevice::WriteOnly)) f.write(agora);
}
