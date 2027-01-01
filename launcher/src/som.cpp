#include "som.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

void Som::rodar(const QStringList &args, std::function<void(int, const QByteArray &)> pronto)
{
    auto *p = new QProcess(this);
    auto e = QProcessEnvironment::systemEnvironment();
    e.insert("LC_ALL", "C.UTF-8");
    // No AppImage, as bibliotecas empacotadas não servem para os programas do sistema.
    e.remove("LD_LIBRARY_PATH");
    p->setProcessEnvironment(e);
    connect(p, &QProcess::finished, this, [p, pronto](int c) { if (pronto) pronto(c, p->readAllStandardOutput()); p->deleteLater(); });
    connect(p, &QProcess::errorOccurred, this, [p, pronto](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { if (pronto) pronto(127, {}); p->deleteLater(); } });
    p->start("pactl", args);
}

bool Som::ler(const QByteArray &json, const QByteArray &padrao)
{
    const QJsonArray l = QJsonDocument::fromJson(json).array();
    m_saidas.clear();
    m_saida = QString::fromUtf8(padrao).trimmed();
    for (const QJsonValue &v : l) {
        const QString id = v["name"].toString();
        m_saidas << QVariantMap{{"id", id}, {"nome", v["description"].toString(id)}};
        if (id != m_saida) continue;
        m_mudo = v["mute"].toBool();
        int maior = 0;
        for (const QJsonValue &c : v["volume"].toObject()) maior = std::max(maior, c["value_percent"].toString().remove('%').trimmed().toInt());
        m_volume = std::min(maior, 100);
    }
    m_disponivel = !m_saidas.isEmpty();
    emit mudou();
    return m_disponivel;
}

void Som::atualizar()
{
    rodar({"get-default-sink"}, [this](int c, const QByteArray &padrao) {
        if (c) { m_disponivel = false; emit mudou(); return; }
        rodar({"--format=json", "list", "sinks"}, [this, padrao](int, const QByteArray &j) { ler(j, padrao); });
    });
}

void Som::definirVolume(int v)
{
    m_volume = std::clamp(v, 0, 100);
    if (m_mudo) { m_mudo = false; rodar({"set-sink-mute", "@DEFAULT_SINK@", "0"}); }
    rodar({"set-sink-volume", "@DEFAULT_SINK@", QString::number(m_volume) + "%"});
    emit mudou();
}

void Som::alternarMudo()
{
    m_mudo = !m_mudo;
    rodar({"set-sink-mute", "@DEFAULT_SINK@", m_mudo ? "1" : "0"});
    emit mudou();
}

void Som::definirSaida(const QString &id)
{
    rodar({"set-default-sink", id}, [this](int, const QByteArray &) { atualizar(); });
}
