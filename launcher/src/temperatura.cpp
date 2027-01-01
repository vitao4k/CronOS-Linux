#include "temperatura.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

static QVariantMap json(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.read(4096)).object().toVariantMap() : QVariantMap();
}

Temperatura::Temperatura(const QString &estado, const QString &raiz, QObject *pai) : QObject(pai), m_marca(estado + "/desligou-visto"), m_raiz(raiz)
{
    // O arquivo é trocado inteiro a cada mudança: vigia a pasta. Sem nada acontecendo, isto não gasta nada.
    m_logo.setSingleShot(true);
    m_logo.setInterval(50);
    connect(&m_logo, &QTimer::timeout, this, &Temperatura::ler);
    connect(&m_vigia, &QFileSystemWatcher::directoryChanged, this, [this] { m_logo.start(); });
    connect(&m_vigia, &QFileSystemWatcher::fileChanged, this, [this] { m_logo.start(); });
    atualizar();
}

void Temperatura::atualizar()
{
    if (m_vigia.directories().isEmpty() && QDir(m_raiz + "/run/cronos").exists()) m_vigia.addPath(m_raiz + "/run/cronos");
    const QVariantMap c = json(m_raiz + "/etc/cronos/temperatura.json");
    m_ligada = c["ligada"].toBool();
    m_limite = c.contains("limite") ? c["limite"].toInt() : 85;
    m_e.clear();
    ler();
    emit mudou();
}

void Temperatura::ler()
{
    const QVariantMap e = json(m_raiz + "/run/cronos/temperatura.json");
    if (e == m_e) return;
    m_e = e;
    emit mudou();
}

QString Temperatura::desligou() const
{
    const QString &marca = m_marca;
    const QString f = m_raiz + "/var/lib/cronos/desligou-por-calor";
    const QVariantMap d = json(f);
    if (d.isEmpty()) return {};
    const QByteArray quando = QByteArray::number(QFileInfo(f).lastModified().toSecsSinceEpoch());
    QFile m(marca);
    if (m.open(QIODevice::ReadOnly) && m.readAll() == quando) return {};
    m.close();
    QDir().mkpath(QFileInfo(marca).path());
    if (m.open(QIODevice::WriteOnly)) m.write(quando);
    return tr("O PC foi desligado para se proteger: %1 em %2 graus por mais de 4 minutos. Confira as ventoinhas e a poeira antes de jogar.").arg(d["quem"].toString()).arg(d["graus"].toInt());
}
