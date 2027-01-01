#include "otimizacao.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <utility>

Otimizacao::Otimizacao(const QString &pastaEstado, const QString &raiz, QObject *pai)
    : QObject(pai), m_raiz(raiz), m_arquivo(pastaEstado + "/otimizacao.json")
{
    if (QFile f(m_arquivo); f.open(QIODevice::ReadOnly)) m_ultima = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    m_firmar.setSingleShot(true);
    m_denovo.setSingleShot(true);
    connect(&m_firmar, &QTimer::timeout, this, [this] { mandar(true); });
    connect(&m_denovo, &QTimer::timeout, this, &Otimizacao::conferir);
    connect(&m_conexao, &QLocalSocket::connected, this, [this] { m_conexao.write("{\"op\":\"jogo\",\"manter\":" + lista() + "}\n"); });
    connect(&m_conexao, &QLocalSocket::readyRead, this, &Otimizacao::ler);
    connect(&m_conexao, &QLocalSocket::disconnected, this, [this] {
        ler();
        m_atende = m_pedido = false;
        m_firmar.stop();
        if (m_estado == "ausente" || m_estado == "antiga") return;
        definir("parada");
        if (std::exchange(m_saindo, false)) { conferir(); return; }      // fomos nós; e outro jogo pode já ter aberto
        // Caiu no meio do jogo. O serviço já devolveu tudo; tenta de novo, sem insistir para sempre.
        if (m_jogo && m_ligada) { if (++m_tentativas <= 3) m_denovo.start(m_espera * 4); else definir("falhou"); }
    });
    connect(&m_conexao, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError e) {
        if (e == QLocalSocket::PeerClosedError || m_atende) return;
        definir(e == QLocalSocket::ServerNotFoundError || e == QLocalSocket::ConnectionRefusedError ? "ausente" : "falhou");
    });
}

Otimizacao::~Otimizacao() { m_conexao.disconnect(this); m_conexao.abort(); }

void Otimizacao::definir(const QString &e)
{
    if (m_estado == e) return;
    m_estado = e;
    emit mudou();
}

void Otimizacao::definirLigada(bool sim)
{
    if (m_ligada == sim) return;
    m_ligada = sim;
    m_tentativas = 0;
    conferir();
}

void Otimizacao::situacao(bool jogo, bool frente)
{
    if (jogo != m_jogo) m_tentativas = 0;
    m_jogo = jogo;
    m_frente = jogo && frente;
    conferir();
}

void Otimizacao::conferir()
{
    if (!m_jogo || !m_ligada) { desligar(); return; }
    if (m_conexao.state() == QLocalSocket::UnconnectedState) {
        if (!m_denovo.isActive()) ligar();
        return;
    }
    if (!m_atende || m_saindo) return;
    if (!m_frente) { m_firmar.stop(); if (m_pedido) mandar(false); }
    else if (!m_pedido && !m_firmar.isActive()) m_firmar.start(m_espera);
}

void Otimizacao::ligar()
{
    m_saindo = false;
    definir("preparando");
    m_conexao.connectToServer(m_raiz + "/run/cronos/ajudante.sock");
}

void Otimizacao::desligar()
{
    m_firmar.stop();
    m_denovo.stop();
    if (m_conexao.state() == QLocalSocket::UnconnectedState) { if (m_estado != "ausente" && m_estado != "antiga") definir("parada"); return; }
    if (m_saindo) return;
    if (m_atende) { m_conexao.write("{\"cancelar\":true}\n"); m_conexao.flush(); }
    m_pedido = false;
    m_saindo = true;
    m_conexao.disconnectFromServer();       // fechar a conexão, por si só, já faz tudo voltar
}

QByteArray Otimizacao::lista() const
{
    QJsonArray a;
    if (m_manter) for (qint64 p : m_manter()) if (p > 0 && a.size() < 4000) a.append(p);
    return QJsonDocument(a).toJson(QJsonDocument::Compact);
}

void Otimizacao::mandar(bool frente)
{
    if (!m_atende || m_pedido == frente) return;
    m_pedido = frente;
    m_conexao.write(frente ? "{\"frente\":true,\"manter\":" + lista() + "}\n" : QByteArray("{\"frente\":false}\n"));
    m_conexao.flush();
}

void Otimizacao::ler()
{
    while (m_conexao.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_conexao.readLine()).object();
        if (o["t"] == "jogo") {
            const bool novo = !m_atende;
            m_atende = true;
            const bool ativo = o["ativo"].toBool();
            // Enquanto nada está pausado, a lista vem vazia: o que vale guardar é o que chegou a ser pausado.
            if (novo) m_ultima = {{"pausados", QVariantList()}, {"parados", o["parados"].toArray().toVariantList()}, {"liberado", 0}, {"quando", QDateTime::currentMSecsSinceEpoch()}};
            if (ativo) {
                QVariantList l = m_ultima["pausados"].toList();
                for (const QJsonValue &v : o["pausados"].toArray()) if (!l.contains(v.toVariant())) l << v.toVariant();
                m_ultima["pausados"] = l;
            }
            m_ultima["liberado"] = std::max(m_ultima["liberado"].toDouble(), o["liberado"].toDouble());
            guardar();
            m_estado = ativo ? "ativa" : "espera";
            emit mudou();
            if (novo) conferir();
        } else if (o["t"] == "fim" && !o["ok"].toBool() && !m_atende) {
            definir(o["codigo"] == "negado" ? "ausente" : o["x"].toString().startsWith("Pedido desconhecido") ? "antiga" : "falhou");
        }
    }
}

void Otimizacao::guardar()
{
    QDir().mkpath(QFileInfo(m_arquivo).path());
    QSaveFile f(m_arquivo);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject::fromVariantMap(m_ultima)).toJson()); f.commit(); }
}
