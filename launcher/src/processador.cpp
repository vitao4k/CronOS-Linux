#include "processador.h"
#include "unidades.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

static QString ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

Processador::Processador(const QString &pasta, const QString &raiz, QObject *pai) : QObject(pai), m_pasta(pasta + "/bc250/cpu"), m_raiz(raiz) {}

int Processador::estimarTensao(int mhz, int escala)
{
    return qRound(0.0003 * mhz * mhz + (-1.519 + escala * 0.004325) * mhz + 2800.0 - escala * 10.0);
}

QVariantMap Processador::lerAjuste(const QString &conf)
{
    auto numero = [&](const char *nome, bool &ok) {
        const auto m = QRegularExpression(QString("^\\s*%1\\s*[=:]\\s*(-?\\d+)\\s*$").arg(nome), QRegularExpression::MultilineOption).match(conf);
        ok = ok && m.hasMatch();
        return m.captured(1).toInt();
    };
    bool ok = true;
    const int mhz = numero("frequency", ok), escala = numero("scale", ok), graus = numero("max_temperature", ok);
    if (!ok || mhz < 3000 || mhz > 4500 || escala < -50 || escala > 0) return {};
    return {{"mhz", mhz}, {"mv", estimarTensao(mhz, escala)}, {"graus", graus}};
}

QVariantMap Processador::lerDiario(const QString &texto, const QString &bootAtual)
{
    QVariantMap r;
    bool fim = false;
    QString boot;
    for (const QString &linha : texto.split('\n')) {
        const QStringList p = linha.split(' ', Qt::SkipEmptyParts);
        if (p.isEmpty()) continue;
        if (p[0] == "INICIO") { r = {{"inicio", true}}; boot = p.value(1); fim = false; }
        else if (p[0] == "TESTANDO") { r["mhz"] = p.value(1).toInt(); r["mv"] = p.value(2).toInt(); }
        else if (p[0] == "PASSOU") { r["passou"] = p.value(1).toInt(); r["passouMv"] = p.value(2).toInt(); }
        else if (p[0] == "FIM" || p[0] == "ERRO") fim = true;
    }
    // Sem o "fim" e com o PC religado: caiu durante o teste, ou enquanto o resultado era experimentado em um jogo.
    r["travou"] = !r.isEmpty() && !fim && !boot.isEmpty() && boot != bootAtual;
    return r;
}

// O teste anota onde está; se o PC travar, dá para dizer em que ponto. Antes de o serviço existir, a anotação ficava na pasta do usuário.
QString Processador::diario() const
{
    const QString novo = m_raiz + "/var/lib/cronos/cpu-diario.txt";
    return QFile::exists(novo) ? novo : m_pasta + "/diario.txt";
}

// Os avisos são arquivos do administrador: o launcher não os apaga, só anota quais já foram vistos.
QString Processador::quando(const QString &arquivo)
{
    const QFileInfo f(arquivo);
    return f.exists() ? f.fileName() + ' ' + QString::number(f.lastModified().toMSecsSinceEpoch()) : QString();     // com o nome: dois avisos podem nascer no mesmo instante
}

void Processador::atualizar()
{
    m_ajuste = Unidades::ligaComOPc(m_raiz, "bc250-smu-oc.service") ? lerAjuste(ler(m_raiz + "/etc/bc250-smu-oc.conf")) : QVariantMap();
    m_aviso.clear();
    const QString boot = ler((m_raiz.isEmpty() ? QString() : m_raiz) + "/proc/sys/kernel/random/boot_id").trimmed();
    const QStringList vistos = ler(m_pasta + "/aviso-visto").split('\n');
    const QString aviso = m_raiz + "/var/lib/cronos-cpu/aviso";
    if (const int mhz = ler(aviso).trimmed().toInt(); mhz && m_ajuste.isEmpty() && !vistos.contains(quando(aviso)))
        m_aviso = tr("O PC desligou de repente com a CPU em %1 MHz, então ela ficou no padrão de fábrica. Se foi só falta de luz, repita o teste.").arg(mhz);
    const QVariantMap d = lerDiario(ler(diario()), boot);
    if (d["travou"].toBool() && !vistos.contains(quando(diario()))) {
        const int mhz = d["mhz"].toInt(), bom = d["passou"].toInt();
        if (bom && bom >= mhz) m_aviso = tr("O PC desligou enquanto você experimentava a CPU em %1 MHz. Teste um clock menor, ou uma tensão máxima maior.").arg(bom);
        else if (bom) m_aviso = tr("O PC travou no teste da CPU em %1 MHz. O último que passou foi %2 MHz com %3 mV: fique nele, ou abaixo.").arg(mhz).arg(bom).arg(d["passouMv"].toInt());
        else m_aviso = tr("O PC desligou durante o teste da CPU. Nada foi salvo.");
    }

    // O que está salvo, comparado com o que está valendo agora.
    m_divergencias.clear();
    auto por = [this](int salvo, int real, const QString &motivo) { m_divergencias << QVariantMap{{"chave", "cpu"}, {"salvo", salvo}, {"real", real}, {"motivo", motivo}}; };
    const int salvo = m_ajuste.value("mhz").toInt(), nosso = m_salvo.value("mhz").toInt();
    const QJsonObject agora = QJsonDocument::fromJson(ler(m_raiz + "/run/cronos/cpu.json").toUtf8()).object();
    m_valendo = agora["boot"].toString() == boot ? agora["mhz"].toInt() : 0;
    if (salvo && QFile::exists(m_raiz + "/var/lib/cronos-cpu/suspenso"))
        por(salvo, FABRICA, tr("O PC desligou de repente com este clock, então não o apliquei sozinho. Se foi só falta de luz, aplique de novo."));
    else if (salvo && m_valendo && m_valendo != salvo) por(salvo, m_valendo, tr("Outro programa mudou o clock depois que o PC ligou."));
    else if (salvo && !m_valendo && falhou("bc250-smu-oc.service")) por(salvo, FABRICA, tr("O serviço que aplica o clock falhou ao ligar o PC."));
    else if (nosso && nosso != salvo) por(nosso, salvo ? salvo : FABRICA, tr("Outro programa, como o Control Center, trocou o clock que liga com o PC."));
    emit mudou();
}

bool Processador::falhou(const QString &servico) const
{
    if (!m_raiz.isEmpty()) return QFile::exists(m_raiz + "/run/falhou-" + servico);
    QProcess p;
    p.start("systemctl", {"is-failed", "--quiet", servico});
    return p.waitForFinished(1500) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

void Processador::limparAviso()
{
    QDir().mkpath(m_pasta);
    if (QFile f(m_pasta + "/aviso-visto"); f.open(QIODevice::WriteOnly)) f.write((quando(m_raiz + "/var/lib/cronos-cpu/aviso") + '\n' + quando(diario())).toUtf8());
    m_aviso.clear();
    emit mudou();
}
