#include "unidades.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtAlgorithms>

static QByteArray ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

static QString codigo(int fileira, int par) { return QString("%1.%2.%3").arg(fileira / 2).arg(fileira % 2).arg(par); }

Unidades::Unidades(const QString &pasta, const QString &raiz, QObject *pai) : QObject(pai), m_pasta(pasta + "/bc250/cu"), m_raiz(raiz) {}

int Unidades::contar(const Mascaras &m)
{
    int n = 0;
    for (int x : m) n += 2 * int(qPopulationCount(quint32(x)));
    return n;
}

Unidades::Mascaras Unidades::montar(int quantas, const QVariantMap &pares)
{
    Mascaras m{7, 7, 7, 7};
    for (int par : {3, 4})
        for (int f = 0; f < 4; ++f)
            if (contar(m) < quantas && pares.value(codigo(f, par)) != "ruim") m[size_t(f)] |= 1 << par;
    return m;
}

QStringList Unidades::ruins() const
{
    QStringList l;
    for (int f = 0; f < 4; ++f)
        for (int p = 0; p < 5; ++p)
            if (m_pares.value(codigo(f, p)) == "ruim") l << tr("par %1 da fileira %2").arg(p + 1).arg(f + 1);
    return l;
}

bool Unidades::ligaComOPc(const QString &raiz, const QString &servico)
{
    // Ligado = há um link do serviço em alguma pasta "….wants" (qual delas depende da versão da ferramenta).
    const QString unidades = raiz + "/etc/systemd/system/";
    for (const QString &d : QDir(unidades).entryList({"*.wants", "*.requires"}, QDir::Dirs))
        if (const QFileInfo f(unidades + d + "/" + servico); f.isSymLink() || f.exists()) return true;
    return false;
}

// Quatro máscaras separadas por vírgula, uma por fileira. Qualquer outra coisa vale zero.
static int contarTexto(QString t)
{
    const QStringList x = t.remove('"').remove('\'').split(',');
    Unidades::Mascaras m{};
    if (x.size() != 4) return 0;
    for (int i = 0; i < 4; ++i) {
        bool ok;
        m[size_t(i)] = x[i].trimmed().toInt(&ok, 0);
        if (!ok || m[size_t(i)] < 0 || m[size_t(i)] > 31) return 0;
    }
    return Unidades::contar(m);
}

void Unidades::atualizar()
{
    m_ferramenta = false;
    for (const char *f : {"/var/lib/cronos/cu/bc250-cu-live-manager", "/var/lib/bc250-control-center/bc250-cu-live-manager", "/var/lib/bc250-cu-live-manager/umr/bc250-cu-live-manager", "/usr/local/bin/bc250-cu-live-manager", "/var/usrlocal/bin/bc250-cu-live-manager", "/usr/bin/bc250-cu-live-manager"})
        m_ferramenta |= QFileInfo(m_raiz + f).isExecutable();
    m_kernel = ler(m_raiz + "/sys/module/amdgpu/parameters/bc250_cc_write_mode") == "3";

    const QString mascara = m_raiz + "/sys/module/amdgpu/parameters/bc250_cc_wgp_mask";
    m_podeKernel = QFile::exists(m_raiz + "/etc/cronos/instalado") && QFile::exists(mascara);
    m_noKernel = contarTexto(QString::fromUtf8(ler(mascara)));

    m_salvas = m_podeKernel ? m_doKernel : 0;
    if (!m_salvas && ligaComOPc(m_raiz)) {
        static const QRegularExpression linha("^BC250_WGP_MASKS=(.+)$", QRegularExpression::MultilineOption);
        m_salvas = contarTexto(linha.match(QString::fromUtf8(ler(m_raiz + "/etc/bc250-cu-live-manager.conf"))).captured(1));
    }

    // Desde que o serviço de ajustes existe, o que se sabe dos pares fica com ele. Antes, ficava na pasta do usuário.
    const QByteArray novo = ler(m_raiz + "/var/lib/cronos/cu.json");
    const QJsonObject o = QJsonDocument::fromJson(novo.isEmpty() ? ler(m_pasta + "/estado.json") : novo).object();
    const QString boot = QString::fromUtf8(ler(m_raiz + "/proc/sys/kernel/random/boot_id")), fase = o["fase"].toString();
    m_pares = o["pares"].toObject().toVariantMap();
    m_interrompido = QStringList{"tudo", "base", "par", "juntas"}.contains(fase) && o["boot"].toString() != boot;
    m_aprovadas = 0;
    m_ganho = o["ganho"].toDouble();
    if (const QJsonArray a = o["aprovadas"].toArray(); a.size() == 4) m_aprovadas = contar({a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt()});
    // O que foi lido na placa desde que o PC ligou, pelo nosso serviço ou pelo do Control Center: vale o mais recente.
    m_lidas = 0;
    QFileInfo melhor;
    for (const char *f : {"/run/cronos/cu.json", "/run/bc250-control-center/cu-live-state.json"})
        if (const QFileInfo x(m_raiz + f); x.exists() && (!melhor.exists() || x.lastModified() > melhor.lastModified())) melhor = x;
    if (const QJsonObject l = QJsonDocument::fromJson(melhor.exists() ? ler(melhor.filePath()) : QByteArray()).object(); melhor.exists() && l["boot_id"].toString() == boot) m_lidas = l["cu_active_cus"].toInt();
    if (!m_lidas) m_lidas = m_noKernel;

    m_divergencias.clear();
    auto por = [this](int salvo, int real, const QString &motivo) { m_divergencias << QVariantMap{{"chave", "cus"}, {"salvo", salvo}, {"real", real}, {"motivo", motivo}}; };
    if (m_salvas && m_salvas == m_doKernel && !m_lidas) por(m_salvas, 24, tr("O PC ligou por outra opção do menu de início, ou a configuração de início mudou."));
    else if (m_salvas && m_lidas && m_lidas != m_salvas) por(m_salvas, m_lidas, tr("Elas não ligaram junto com o PC, ou outro programa mudou depois."));
    else if (m_nossas && m_nossas != m_salvas) por(m_nossas, m_salvas ? m_salvas : 24, tr("Outro programa trocou o que liga com o PC."));
    avisarControlCenter();
    emit mudou();
}

// Deixa a tabela lida pelo serviço onde o BC250 Control Center guarda a última leitura dele, para ele mostrar o mesmo.
// É o texto da própria ferramenta, sem mudar nada. Só quando ele já foi usado por este usuário.
void Unidades::avisarControlCenter()
{
    const QFileInfo t(m_raiz + "/run/cronos/cu-tabela.txt");
    const QString pasta = (m_raiz.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) : m_raiz + "/dados") + "/bc250-control-center";
    const QFileInfo deles(pasta + "/Data/cu_dashboard_live.txt");
    if (!t.exists() || !QFileInfo(pasta).isDir() || (deles.exists() && deles.lastModified() >= t.lastModified())) return;
    QDir().mkpath(pasta + "/Data");
    QSaveFile f(deles.filePath());
    if (!f.open(QIODevice::WriteOnly)) return;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    f.write(ler(t.filePath()) + '\n');
    f.commit();
}
