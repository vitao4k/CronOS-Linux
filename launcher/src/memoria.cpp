#include "memoria.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

static QString ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

Memoria::Memoria(const QString &raiz, QObject *pai) : QObject(pai), m_raiz(raiz) {}

void Memoria::atualizar()
{
    static const QRegularExpression total("^MemTotal:\\s+(\\d+)", QRegularExpression::MultilineOption);
    m_ram = total.match(ler(m_raiz + "/proc/meminfo")).captured(1).toDouble() * 1024;
    m_uso = ler(m_raiz + "/proc/sys/vm/swappiness").trimmed().toInt();
    m_swaps.clear();
    m_arquivo = m_zram = 0;
    m_compressao.clear();
    m_compressoes.clear();
    for (const QString &linha : ler(m_raiz + "/proc/swaps").split('\n').mid(1)) {
        const QStringList c = linha.simplified().split(' ');
        if (c.size() < 5) continue;
        const bool zram = c[0].startsWith("/dev/zram"), nosso = c[0] == "/var/swap/cronos";
        const double bytes = c[2].toDouble() * 1024;
        m_swaps << QVariantMap{{"tipo", zram ? "zram" : c[1] == "file" ? "arquivo" : "particao"}, {"nome", c[0]}, {"total", bytes}, {"usado", c[3].toDouble() * 1024}, {"nosso", nosso}};
        if (nosso) m_arquivo = qRound(bytes / 1073741824);
        if (zram && m_compressao.isEmpty()) {
            static const QRegularExpression usada("\\[([^\\]]+)\\]");
            const QString l = ler(m_raiz + "/sys/block/" + c[0].mid(5) + "/comp_algorithm").trimmed();
            m_compressao = usada.match(l).captured(1);
            for (const QString &x : {QString("lz4"), QString("zstd")}) if (QString(l).remove('[').remove(']').split(' ').contains(x)) m_compressoes << x;
        }
        if (zram && m_ram > 0) m_zram += qRound(100 * bytes / m_ram);
    }
    m_gerador = false;
    for (const char *d : {"/usr/lib", "/etc", "/usr/local/lib"}) m_gerador |= QFileInfo(m_raiz + d + "/systemd/system-generators/zram-generator").isExecutable();
    for (const char *d : {"/usr/bin", "/usr/sbin", "/sbin"}) m_gerador |= QFileInfo(m_raiz + d + "/zramctl").isExecutable();
    m_zswap = ler(m_raiz + "/sys/module/zswap/parameters/enabled").trimmed() == "Y";
    conferir();
    emit mudou();
}

// O que está gravado no sistema pelo CronOS, comparado com o que está valendo agora.
void Memoria::conferir()
{
    m_divergencias.clear();
    auto numero = [](const QString &texto, const char *r) {
        const auto m = QRegularExpression(r, QRegularExpression::MultilineOption).match(texto);
        return m.hasMatch() ? m.captured(1).toInt() : -1;
    };
    auto por = [this](const char *chave, int salvo, int real, const QString &motivo) {
        m_divergencias << QVariantMap{{"chave", chave}, {"salvo", salvo}, {"real", real}, {"motivo", motivo}};
    };
    // Memória compactada
    const QString servico = ler(m_raiz + "/etc/systemd/system/cronos-zram.service"), conf = ler(m_raiz + "/etc/systemd/zram-generator.conf");
    const int zram = !servico.isEmpty() ? numero(servico, "^# porcento (\\d+)") : conf.startsWith("# Criado pelo CronOS") ? numero(conf, "^zram-size = ram \\* (\\d+) / 100") : -1;
    static const QRegularExpression semZram("\\bsystemd\\.zram=(0|no|false|off)\\b");
    if (zram > 0 && qAbs(zram - m_zram) > 3)
        por("zram", zram, m_zram, servico.isEmpty() && semZram.match(ler(m_raiz + "/proc/cmdline")).hasMatch()
            ? tr("Este sistema foi configurado para nunca ligar a memória compactada (opção systemd.zram=0, comum nos guias da BC-250).") : tr("Ela não ligou junto com o PC."));
    // Quando usar a swap
    QString nosso = "zz-cronos-memoria.conf", texto = ler(m_raiz + "/etc/sysctl.d/" + nosso);
    if (texto.isEmpty()) texto = ler(m_raiz + "/etc/sysctl.d/" + (nosso = "99-cronos-memoria.conf"));
    if (const int uso = numero(texto, "^vm\\.swappiness = (\\d+)"); uso >= 0 && uso != m_uso) {
        QString culpado;
        static const QRegularExpression chave("^\\s*-?vm[./]swappiness\\s*=", QRegularExpression::MultilineOption);
        for (const char *d : {"/usr/lib/sysctl.d/", "/run/sysctl.d/", "/etc/sysctl.d/"})
            for (const QString &a : QDir(m_raiz + d).entryList({"*.conf"}, QDir::Files))
                if (a > nosso && chave.match(ler(m_raiz + d + a)).hasMatch()) culpado = d + a;
        por("uso", uso, m_uso, culpado.isEmpty() ? tr("Outro programa mudou o valor depois que o PC ligou.") : tr("O arquivo %1, de outro programa ou guia, escolhe outro valor e é lido por último.").arg(culpado));
    }
    // Arquivo no disco
    const QString unidade = ler(m_raiz + "/etc/systemd/system/var-swap-cronos.swap");
    if (!unidade.isEmpty() && !m_arquivo) por("arquivo", numero(unidade, "^# gb (\\d+)"), 0, tr("O arquivo existe, mas não foi ligado junto com o PC."));
}
