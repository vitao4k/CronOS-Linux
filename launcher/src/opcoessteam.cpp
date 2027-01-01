#include "opcoessteam.h"
#include "steam.h"
#include "vdf.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <utility>

OpcoesSteam::OpcoesSteam(Steam *steam, const QString &dados, QObject *pai)
    : QObject(pai), m_steam(steam), m_pasta(dados + "/steam"), m_anotacoes(m_pasta + "/feitos.json")
{
    m_relogio.setInterval(500);
    connect(&m_relogio, &QTimer::timeout, this, &OpcoesSteam::passo);
    if (QFile f(m_anotacoes); f.open(QIODevice::ReadOnly)) {
        const QVariantMap o = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
        m_postos = o["postos"].toMap();
        m_desligado = o["desligado"].toBool();
    }
}

void OpcoesSteam::guardar()
{
    QDir().mkpath(m_pasta);
    QSaveFile f(m_anotacoes);
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject::fromVariantMap({{"postos", m_postos}, {"desligado", m_desligado}})).toJson()); f.commit(); }
}

QString OpcoesSteam::arquivo() const
{
    return m_steam->raiz().isEmpty() || m_steam->conta().isEmpty() ? QString() : m_steam->raiz() + "/userdata/" + m_steam->conta() + "/config/localconfig.vdf";
}

// As opções são de cada conta da Steam.
QString OpcoesSteam::chave(quint32 appid) const { return m_steam->conta() + '/' + QString::number(appid); }

// ---- Os ajustes, lidos por dados/steam/jogo ----
OpcoesSteam::Linhas OpcoesSteam::linhas(bool gamemode, const QString &mangohud)
{
    Linhas l;
    if (gamemode) l << "+gamemode";
    if (!mangohud.isEmpty())
        l << "+mangohud" << "MANGOHUD=1"
          << (mangohud == "fps" ? "MANGOHUD_CONFIG=fps_only,position=top-left" : "MANGOHUD_CONFIG=gpu_stats,gpu_temp,gpu_core_clock,gpu_power,cpu_stats,cpu_temp,ram,vram,fps,frametime,position=top-left");
    return l;
}

bool OpcoesSteam::gravarTexto(const QString &nome, const Linhas &l)
{
    const QString arq = m_pasta + '/' + nome;
    const QByteArray novo = l.isEmpty() ? QByteArray() : l.join('\n').toUtf8() + '\n';
    QFile a(arq);
    if (a.open(QIODevice::ReadOnly)) { if (a.readAll() == novo) return true; a.close(); }
    else if (novo.isEmpty()) return true;
    if (novo.isEmpty()) return QFile::remove(arq);
    QDir().mkpath(QFileInfo(arq).path());
    QSaveFile f(arq);
    return f.open(QIODevice::WriteOnly) && f.write(novo) == novo.size() && f.commit();
}

void OpcoesSteam::ajustar(const Linhas &todos) { gravarTexto("todos", todos); }

void OpcoesSteam::instalar()
{
    QFile o(":/steam/jogo");
    if (!o.open(QIODevice::ReadOnly)) return;
    const QByteArray novo = o.readAll();
    const QString arq = m_pasta + "/jogo";
    const auto permissoes = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther;
    if (QFile a(arq); a.open(QIODevice::ReadOnly) && a.readAll() == novo) { a.setPermissions(permissoes); return; }
    QDir().mkpath(m_pasta);
    QSaveFile f(arq);
    if (f.open(QIODevice::WriteOnly) && f.write(novo) == novo.size() && f.commit()) QFile::setPermissions(arq, permissoes);
}

// ---- A chamada nas opções de inicialização ----
QString OpcoesSteam::juntar(const QString &atual, quint32 appid) const
{
    // A pasta pessoal vai como $HOME, para continuar certa se ela mudar de lugar.
    QString onde = m_pasta + "/jogo";
    onde = onde.startsWith(QDir::homePath() + '/') ? "$HOME" + onde.mid(QDir::homePath().size()) : onde;
    // Um caminho com estes sinais quebraria a linha: melhor não escrever nada.
    static const QRegularExpression ruins("['\"`\\\\%]|\\$(?!HOME/)");
    if (onde.contains(ruins)) return atual;
    // Se o arquivo não existir mais, o jogo abre direto.
    const QString chamada = QString("sh -c 'j=\"%1\"; [ -x \"$j\" ] && exec \"$j\" \"$@\"; shift; exec \"$@\"' %2 %3 ").arg(onde, SINAL).arg(appid);
    const QString t = separar(atual);
    const qsizetype i = t.indexOf("%command%");
    if (i >= 0) return t.left(i) + chamada + t.mid(i);
    return chamada + "%command%" + (t.trimmed().isEmpty() ? QString() : ' ' + t.trimmed());
}

QString OpcoesSteam::separar(const QString &atual)
{
    static const QRegularExpression nossa(QString("sh -c '[^']*' %1 \\d+ ").arg(SINAL));
    QString t = atual;
    if (!tem(t)) return t;
    t.remove(nossa);
    // Só sobrou o que nós pusemos: volta a ficar vazio.
    if (t.trimmed() == "%command%") return {};
    return t.startsWith("%command% ") && !t.mid(10).contains("%command%") ? t.mid(10) : t;
}

QHash<quint32, QString> OpcoesSteam::lerOpcoes() const
{
    QHash<quint32, QString> r;
    const QVariantMap apps = Vdf::ler(arquivo())["userlocalconfigstore"].toMap()["software"].toMap()["valve"].toMap()["steam"].toMap()["apps"].toMap();
    for (auto it = apps.cbegin(); it != apps.cend(); ++it) if (const QString o = it->toMap()["launchoptions"].toString(); !o.isEmpty()) r[it.key().toUInt()] = o;
    return r;
}

bool OpcoesSteam::gravar(const QHash<quint32, QString> &novas)
{
    if (novas.isEmpty()) return true;
    const QString arq = arquivo();
    QFile f(arq);
    if (arq.isEmpty() || !f.open(QIODevice::ReadOnly) || f.size() > 64 << 20) return false;
    const QByteArray antes = f.readAll();
    QByteArray t = antes;
    for (auto it = novas.cbegin(); it != novas.cend(); ++it) {
        t = Vdf::definir(t, {"UserLocalConfigStore", "Software", "Valve", "Steam", "apps", QString::number(it.key()), "LaunchOptions"}, *it);
        if (t.isEmpty()) return false;       // formato que não conheço: não toco no arquivo
    }
    // A primeira cópia é a de antes de nós; não é trocada depois.
    const QString copia = arq + ".antes-do-cronos";
    if (!QFile::exists(copia) && !QFile::copy(arq, copia)) return false;
    // A Steam abriu enquanto isso, ou o arquivo mudou: deixa para a próxima.
    m_steam->verificarAberta();
    if (m_steam->aberta()) return false;
    f.seek(0);
    if (f.readAll() != antes) return false;
    f.close();
    QSaveFile s(arq);
    return s.open(QIODevice::WriteOnly) && s.write(t) == t.size() && s.commit();
}

bool OpcoesSteam::pronto(quint32 appid) const { return tem(lerOpcoes().value(appid)); }
bool OpcoesSteam::retirado(quint32 appid) const { return m_postos.value(chave(appid)).toInt() < 0; }

int OpcoesSteam::escrever()
{
    m_steam->verificarAberta();
    if (m_desligado || m_steam->aberta() || arquivo().isEmpty()) return 0;
    instalar();
    const auto atuais = lerOpcoes();
    QHash<quint32, QString> novas;
    bool anotou = false;
    for (const JogoSteam &j : m_steam->jogos()) {
        const QString id = chave(j.appid);
        const int visto = m_postos.value(id, 0).toInt();
        if (tem(atuais.value(j.appid))) {
            // A chamada voltou do uso com a Steam: ela foi aceita. Se sumir daqui para a frente, foi a pessoa que apagou.
            if (visto != 2) { m_postos[id] = 2; anotou = true; }
            const QString certa = juntar(atuais[j.appid], j.appid);
            if (certa != atuais[j.appid]) novas[j.appid] = certa;
            continue;
        }
        if (visto < 0) continue;
        if (visto == 2) { m_postos[id] = -1; anotou = true; continue; }
        const QString nova = juntar(atuais.value(j.appid), j.appid);
        if (tem(nova)) novas[j.appid] = nova;
    }
    const bool ok = gravar(novas);
    if (ok) for (auto it = novas.cbegin(); it != novas.cend(); ++it) if (m_postos.value(chave(it.key())).toInt() != 2) { m_postos[chave(it.key())] = 1; anotou = true; }
    if (anotou) guardar();
    return ok ? int(novas.size()) : 0;
}

void OpcoesSteam::devolver(const QString &appid) { m_postos.remove(chave(appid.toUInt())); guardar(); escrever(); }

QString OpcoesSteam::retirarDeTodos()
{
    m_steam->verificarAberta();
    if (m_steam->aberta()) return tr("Feche a Steam primeiro: com ela aberta, a mudança seria desfeita.");
    QHash<quint32, QString> novas;
    const auto atuais = lerOpcoes();
    for (auto it = atuais.cbegin(); it != atuais.cend(); ++it) if (tem(*it)) novas[it.key()] = separar(*it);
    if (!gravar(novas)) return tr("Não consegui mudar o arquivo da Steam. Nada foi alterado.");
    m_desligado = true;
    m_postos.clear();
    guardar();
    return tr("Pronto. As opções dos seus jogos na Steam voltaram ao que você tinha escrito.");
}

void OpcoesSteam::religar() { m_desligado = false; guardar(); escrever(); }

// ---- Antes de abrir ----
void OpcoesSteam::preparar(quint32 appid, Texto texto, Pronto pronto)
{
    cancelar();
    m_steam->verificarAberta();
    if (m_desligado || retirado(appid) || arquivo().isEmpty()) { pronto(); return; }
    if (!m_steam->aberta()) { escrever(); pronto(); return; }
    const bool jaTem = this->pronto(appid);
    // Só vale fechar a Steam se houver algo a aplicar neste jogo.
    const bool ha = QFileInfo::exists(m_pasta + "/todos") || QFileInfo::exists(m_pasta + "/jogos/" + QString::number(appid));
    if (jaTem || !ha) { pronto(); return; }
    if (!m_fechar || (m_livre && !m_livre())) {
        emit avisou(tr("A Steam está ocupada, então desta vez o jogo abre sem os ajustes do launcher. Na próxima eles valem."));
        pronto();
        return;
    }
    m_texto = std::move(texto);
    m_pronto = std::move(pronto);
    if (m_texto) m_texto(tr("Reiniciando a Steam para aplicar seus ajustes. É só na primeira vez."));
    m_desde.start();
    m_fora = 0;
    m_fechar();
    m_relogio.start();
}

void OpcoesSteam::cancelar() { m_relogio.stop(); m_texto = {}; m_pronto = {}; }

void OpcoesSteam::passo()
{
    m_steam->verificarAberta();
    const bool aberta = m_steam->aberta();
    if (aberta && m_desde.elapsed() < m_prazo) return;
    // O processo sumiu, mas os roteiros que a abriram ainda estão terminando: um pedido agora se perderia.
    if (!aberta && ++m_fora < 4) return;
    m_relogio.stop();
    if (!aberta) escrever();
    else emit avisou(tr("A Steam não fechou a tempo, então desta vez o jogo abre sem os ajustes do launcher."));
    m_texto = {};
    if (const Pronto p = std::exchange(m_pronto, {})) p();
}
