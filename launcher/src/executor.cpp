#include "executor.h"
#include "steamleve.h"
#include "instalar.h"
#include "processos.h"
#include "proton.h"
#include "segredos.h"
#include "steam.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <csignal>
#include <unistd.h>
#include <utility>

Executor::Executor(Steam *steam, const QProcessEnvironment &ambiente, const QString &dados, const QString &estado, QObject *pai)
    : QObject(pai), m_steam(steam), m_ambiente(limpar(ambiente)), m_dados(dados), m_pastaEstado(estado)
{
    QDir().mkpath(m_pastaEstado + "/registros");
    connect(&m_verificacao, &QTimer::timeout, this, &Executor::verificar);
    connect(&m_vigia, &QTimer::timeout, this, [this] {
        if (ativo() || !m_steam->aberta()) return;
        const auto l = Processos::jogosSteam();
        for (quint32 id : l) emit jogoExterno(id);
    });
    m_vigia.start(4000);
}

Executor::~Executor()
{
    // Destruir o QProcess mataria o jogo. Fechar o launcher não pode fazer isso.
    if (m_processo && m_processo->state() != QProcess::NotRunning) {
        m_processo->setParent(nullptr);
        m_processo->disconnect();
        m_processo = nullptr;
    }
}

QProcessEnvironment Executor::limpar(QProcessEnvironment e)
{
    // Coisas do AppImage do launcher que confundiriam os jogos.
    for (const char *v : {"APPDIR", "APPIMAGE", "ARGV0", "OWD", MARCA}) e.remove(v);
    // Sem isto, jogos em SDL se minimizam quando o Painel Rápido abre.
    if (!e.contains("SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS")) e.insert("SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS", "0");
    return e;
}

// Mesmo formato das opções de inicialização da Steam: VAR=valor programa %command% -argumento
void Executor::separarOpcoes(const QString &texto, QList<QPair<QString, QString>> &ambiente, QStringList &antes, QStringList &depois)
{
    const QStringList p = QProcess::splitCommand(texto);
    const qsizetype meio = p.indexOf("%command%");
    if (meio < 0) {
        depois = p;
        return;
    }
    static const QRegularExpression var("^([A-Za-z_][A-Za-z0-9_]*)=(.*)$", QRegularExpression::DotMatchesEverythingOption);
    qsizetype i = 0;
    for (; i < meio; ++i) {
        const auto m = var.match(p[i]);
        if (!m.hasMatch()) break;
        ambiente.append({m.captured(1), m.captured(2)});
    }
    antes = p.mid(i, meio - i);
    depois = p.mid(meio + 1);
}

bool Executor::temUmu() const { return !QStandardPaths::findExecutable("umu-run").isEmpty(); }

QVariantList Executor::versoesProton() const
{
    QVariantList l;
    const auto v = Proton::versoes({m_steam->raiz()}, m_steam->bibliotecas());
    for (const auto &x : v) l.append(QVariantMap{{"id", x.id}, {"nome", x.nome}});
    return l;
}

Executor::Comando Executor::proton(const QString &id, const QString &versao, const QString &loja, const QString &umuId) const
{
    Comando c;
    const Proton::Versao v = Proton::escolher(Proton::versoes({m_steam->raiz()}, m_steam->bibliotecas()), versao);
    const QString umu = QStandardPaths::findExecutable("umu-run");
    // Cada jogo tem o seu "Windows" separado: um não estraga o outro.
    c.prefixo = m_dados + "/prefixos/" + id;
    if (!umu.isEmpty()) {
        c.ambiente = {{"STORE", loja}, {"GAMEID", umuId}, {"WINEPREFIX", c.prefixo}};
        // Sem Proton instalado, o próprio umu baixa um.
        if (!v.caminho.isEmpty()) c.ambiente.prepend({"PROTONPATH", v.caminho});
        c.partes = {umu};
    } else if (!v.caminho.isEmpty()) {
        c.ambiente = {{"SteamGameId", "0"}, {"SteamAppId", "0"},
                      {"STEAM_COMPAT_CLIENT_INSTALL_PATH", m_steam->raiz().isEmpty() ? c.prefixo : m_steam->raiz()},
                      {"STEAM_COMPAT_DATA_PATH", c.prefixo}};
        c.partes = {v.caminho + "/proton", "waitforexitandrun"};
    } else {
        c.erro = tr("Para abrir jogos de Windows falta o Proton.") + ' ' + Instalar::aqui("umu-launcher proton-cachyos-slr", "umu-launcher");
    }
    return c;
}

QString Executor::pastaWindows(const QString &id) const
{
    // O umu usa a própria pasta; o Proton direto cria uma "pfx" dentro.
    const QString p = m_dados + "/prefixos/" + id;
    return QFileInfo::exists(p + "/pfx/drive_c") ? p + "/pfx" : p;
}

Executor::Comando Executor::montar(const QVariantMap &item) const
{
    Comando c;
    const QString id = item["id"].toString();
    if (Loja *l = m_lojas.value(item["origem"].toString()); l && !item["loja"].toMap().isEmpty()) return l->montarJogo(item, *this);
    if (item["origem"] == "steam" && item["appid"].toUInt()) {
        if (!m_steam->instalada()) { c.erro = tr("A Steam não está instalada."); return c; }
        c.steam = true;
        c.partes = m_steam->comando() + QStringList{"-silent", "steam://rungameid/" + item["appid"].toString()};
        return c;
    }
    if (item.contains("comando")) {  // aplicativo do sistema
        c.partes = item["comando"].toStringList();
        c.pasta = QDir::homePath();
        if (c.partes.isEmpty()) c.erro = tr("Este aplicativo não está instalado.");
        return c;
    }

    const QString arq = item["arquivo"].toString();
    const QFileInfo f(arq);
    if (!f.isFile()) { c.erro = tr("O arquivo não foi encontrado: %1").arg(arq); return c; }
    c.pasta = f.absolutePath();
    QStringList antes, depois;
    separarOpcoes(item["argumentos"].toString(), c.ambiente, antes, depois);

    if (item["execucao"] == "proton") {
        const Comando p = proton(id, item["versaoProton"].toString());
        if (!p.erro.isEmpty()) { c.erro = p.erro; return c; }
        c.prefixo = p.prefixo;
        c.ambiente = p.ambiente + c.ambiente;  // o que o usuário definiu vale por último
        c.partes = antes + p.partes + QStringList{arq} + depois;
    } else {
        QStringList base{arq};
        if (!f.isExecutable()) { c.erro = tr("O arquivo não tem permissão para abrir. Use Opções > Editar e ative \"Permitir execução\"."); return c; }
        QFile s(arq);
        if (f.suffix().toLower() == "sh" && s.open(QIODevice::ReadOnly) && s.read(2) != "#!") base.prepend("/bin/sh");
        c.partes = antes + base + depois;
    }
    const QString prog = c.partes.first();
    if (prog.contains('/') ? !QFileInfo(prog).isExecutable() : QStandardPaths::findExecutable(prog).isEmpty())
        c.erro = tr("Programa não encontrado: %1").arg(prog);
    return c;
}

QStringList Executor::comando(const QVariantMap &item) const { return montar(item).partes; }

bool Executor::ehSteam() const { return m_atual["origem"] == "steam" && m_atual["appid"].toUInt(); }

QString Executor::arquivoRegistro(const QString &id) const
{
    QString n = id;
    n.replace(QRegularExpression("[^A-Za-z0-9_-]"), "_");
    return m_pastaEstado + "/registros/" + n + ".log";
}

QString Executor::abrir(const QVariantMap &item)
{
    if (ativo()) return tr("%1 ainda está aberto.").arg(m_atual["nome"].toString());
    if (m_bloqueio) if (const QString m = m_bloqueio(item["id"].toString()); !m.isEmpty()) return m;
    const Comando c = montar(item);
    if (!c.erro.isEmpty()) return c.erro;

    m_atual = item;
    m_marca = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    m_prefixo = c.prefixo;
    m_codigo = 0;
    m_vazio = 0;
    m_forcado = false;
    m_segundosAntes = 0;
    m_inicioMs = QDateTime::currentMSecsSinceEpoch();

    Loja *l = item["loja"].toMap().isEmpty() ? nullptr : m_lojas.value(item["origem"].toString());
    if (c.steam) l = m_antesDaSteam;
    if (l) {
        m_preparando = l;
        m_desdeAbertura.start();
        m_relogio.invalidate();
        definir(Abrindo);
        const QByteArray marca = m_marca;
        l->preparar(item, *this, [this, marca](const QString &t) { if (m_marca == marca) definirPreparo(t); },
                    [this, marca, c](const QString &motivo) {
            if (m_marca != marca || !m_preparando) return;  // o usuário já cancelou
            m_preparando = nullptr;
            definirPreparo({});
            if (motivo.isEmpty()) iniciar(c);
            else finalizar(motivo);
        });
        return {};
    }
    iniciar(c);
    if (m_estado != Parado) return {};
    return m_erroInicio;
}

void Executor::melhorar(Comando &c, const Melhorias &m, bool temGamemode, bool temMangohud)
{
    if (c.steam || c.partes.isEmpty()) return;
    auto falta = [&](const QString &k) { return std::none_of(c.ambiente.cbegin(), c.ambiente.cend(), [&](const auto &p) { return p.first == k; }); };
    // O que o usuário escreveu nos argumentos do jogo vale mais do que a preferência geral.
    auto por = [&](const QString &k, const QString &v) { if (falta(k)) c.ambiente.append({k, v}); };
    if (temMangohud && !m.mangohud.isEmpty() && falta("MANGOHUD")) {
        por("MANGOHUD", "1");
        por("MANGOHUD_CONFIG", m.mangohud == "fps" ? "fps_only,position=top-left" : "gpu_stats,gpu_temp,gpu_core_clock,gpu_power,cpu_stats,cpu_temp,ram,vram,fps,frametime,position=top-left");
        // Jogos nativos em OpenGL só mostram com o programa na frente.
        if (c.prefixo.isEmpty() && !c.partes.contains("mangohud")) c.partes.prepend("mangohud");
    }
    if (m.gamemode && temGamemode && !c.partes.contains("gamemoderun")) c.partes.prepend("gamemoderun");
}

void Executor::iniciar(const Comando &original)
{
    const QVariantMap item = m_atual;
    Comando c = original;
    if (m_melhorias) melhorar(c, m_melhorias(), !QStandardPaths::findExecutable("gamemoderun").isEmpty(), !QStandardPaths::findExecutable("mangohud").isEmpty());
    m_erroInicio.clear();
    // O que a pessoa escreveu nos argumentos do jogo vale mais.
    if (m_extras) for (const auto &x : m_extras(item)) if (std::none_of(c.ambiente.cbegin(), c.ambiente.cend(), [&](const auto &p) { return p.first == x.first; })) c.ambiente.append(x);
    QProcessEnvironment e = m_ambiente;
    for (const auto &[k, v] : c.ambiente) e.insert(k, v);
    // A Steam continua aberta depois do jogo, então ela não recebe a marca.
    if (c.steam) {
        m_steam->verificarAberta();
        if (!m_steam->aberta()) {
            m_steamNossa = true;
            // Aberta só para jogar: sem a lista de amigos, e sem usar a placa de vídeo para desenhar as páginas dela.
            c.partes = SteamLeve::separado(m_steam->comando() + LEVE + c.partes.mid(m_steam->comando().size()), "cronos-steam");
        }
    }
    if (!c.steam) e.insert(MARCA, QString::fromLatin1(m_marca));
    if (!c.prefixo.isEmpty()) QDir().mkpath(c.prefixo);

    const QString reg = arquivoRegistro(item["id"].toString());
    QFile f(reg);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(("# " + QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm:ss") + "\n# " + c.partes.join(' ') + "\n").toUtf8());
        for (const auto &[k, v] : c.ambiente) f.write(("# " + k + "=" + v + "\n").toUtf8());
        f.write("\n");
        f.close();
    }

    m_processo = new QProcess(this);
    m_processo->setProcessEnvironment(c.steam ? ambienteDaSteam(e) : e);
    m_processo->setWorkingDirectory(c.pasta);
    m_processo->setProcessChannelMode(QProcess::MergedChannels);
    m_processo->setStandardOutputFile(reg, QIODevice::Append);
    m_processo->setStandardInputFile(QProcess::nullDevice());
    m_processo->setChildProcessModifier([] { ::setsid(); });
    connect(m_processo, &QProcess::finished, this, [this](int cod, QProcess::ExitStatus s) {
        m_codigo = s == QProcess::CrashExit ? 128 : cod;
        // Não espera o próximo ciclo para perceber que acabou.
        QTimer::singleShot(150, this, &Executor::verificar);
    });
    m_processo->start(c.partes.first(), c.partes.mid(1));
    if (!m_processo->waitForStarted(5000)) {
        m_erroInicio = tr("Não foi possível abrir: %1").arg(m_processo->errorString());
        m_processo->deleteLater();
        m_processo = nullptr;
        if (m_estado == Abrindo) finalizar("erro");
        else m_atual.clear();
        return;
    }
    m_desdeAbertura.start();
    m_relogio.invalidate();
    definir(Abrindo);
    gravarSessao();
    m_verificacao.start(700);
    verificar();
}

QList<qint64> Executor::processos() const
{
    if (ehSteam()) {
        const auto r = Processos::jogoSteam(m_atual["appid"].toUInt());
        return r ? Processos::arvore(r) : QList<qint64>();
    }
    return Processos::comMarca(MARCA, m_marca);
}

void Executor::verificar()
{
    if (m_estado == Parado || m_preparando) return;
    const auto pids = processos();

    if (m_estado == Fechando) {
        if (pids.isEmpty()) { finalizar({}); return; }
        if (!m_forcado && m_fechando.elapsed() > 6000) {
            m_forcado = true;
            Processos::sinal(pids, SIGKILL);
        }
        return;
    }

    if (!pids.isEmpty()) {
        m_vazio = 0;
        if (m_estado == Abrindo) {
            m_relogio.start();
            definir(Rodando);
            gravarSessao();
            m_verificacao.start(2000);
        }
        // Jogo muito falador não pode encher o disco. O arquivo está em modo "acrescentar", então cortar é seguro.
        const QString reg = arquivoRegistro(m_atual["id"].toString());
        if (QFileInfo(reg).size() > 20 * 1024 * 1024) QFile::resize(reg, 0);
        if (!m_prefixo.isEmpty() && m_desdeAbertura.elapsed() < 600000) {
            // Traduz o que o umu e o Proton estão fazendo (a primeira vez pode demorar).
            const QStringList l = registro(m_atual["id"].toString()).right(4000).split('\n', Qt::SkipEmptyParts);
            QString t = m_preparo;
            for (const QString &x : l) {
                if (x.startsWith('#')) continue;
                if (x.contains("Downloading", Qt::CaseInsensitive)) t = tr("Baixando componentes do Proton...");
                else if (x.contains("Extracting")) t = tr("Extraindo componentes do Proton...");
                else if (x.contains("Setting up Unified Launcher") || x.contains("Upgrading prefix")) t = tr("Preparando o ambiente do Windows...");
                else if (x.contains("Verifying integrity") || x.contains("Updating ")) t = tr("Conferindo atualizações do Proton...");
            }
            definirPreparo(t);
        }
        return;
    }

    if (m_estado == Abrindo && ehSteam()) {
        // A Steam pode levar minutos: abrir, atualizar o jogo, compilar shaders, sincronizar saves.
        m_steam->verificarAberta();
        const qint64 t = m_desdeAbertura.elapsed();
        const bool chamando = m_processo && m_processo->state() != QProcess::NotRunning;
        definirPreparo(t < 6000 ? tr("Falando com a Steam...")
                                : m_steam->aberta() ? tr("A Steam está preparando o jogo. Se houver atualização, pode demorar.")
                                                    : tr("Abrindo a Steam..."));
        if (t > 30000 && !chamando && !m_steam->aberta()) finalizar("erro");
        return;
    }

    // Exige duas verificações seguidas: há jogos que trocam de processo no meio da abertura.
    const bool vivo = !ehSteam() && m_processo && m_processo->state() != QProcess::NotRunning;
    if (vivo || ++m_vazio < 2) {
        if (!vivo) QTimer::singleShot(ehSteam() ? 1800 : 500, this, &Executor::verificar);
        return;
    }
    const bool cedo = !m_relogio.isValid() || m_relogio.elapsed() < 20000;
    // As ferramentas das lojas terminam bem mesmo quando o jogo fecha na abertura.
    const bool sumiu = !m_atual["loja"].toMap().isEmpty() && m_desdeAbertura.elapsed() < 12000;
    finalizar(!ehSteam() && ((m_codigo != 0 && cedo) || sumiu) ? "erro" : "");
}

QVariantList Executor::pids() const
{
    QVariantList l;
    if (ativo() && !m_preparando)
        for (qint64 p : processos()) l << p;
    return l;
}

int Executor::segundos() const { return int(m_segundosAntes + (m_relogio.isValid() ? m_relogio.elapsed() / 1000 : 0)); }

void Executor::fechar()
{
    if (m_estado == Parado) return;
    if (m_preparando) {
        Loja *l = std::exchange(m_preparando, nullptr);
        l->cancelarPreparo();
        finalizar("cancelado");
        return;
    }
    const auto pids = processos();
    if (pids.isEmpty()) {
        // Steam ainda preparando: basta parar de esperar.
        if (m_processo && !ehSteam()) m_processo->terminate();
        finalizar({});
        return;
    }
    m_fechando.start();
    m_forcado = false;
    definir(Fechando);
    Processos::sinal(pids, SIGTERM);
    Processos::sinal(pids, SIGCONT);
    m_verificacao.start(300);
}

void Executor::adotar(const QVariantMap &item)
{
    if (ativo() || item.isEmpty()) return;
    m_atual = item;
    m_marca = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    m_inicioMs = QDateTime::currentMSecsSinceEpoch();
    m_segundosAntes = 0;
    m_codigo = m_vazio = 0;
    m_relogio.start();
    m_desdeAbertura.start();
    m_verificacao.start(2000);
    m_estado = Rodando;
    gravarSessao();
    emit mudou();
    emit retomado();
}

void Executor::finalizar(const QString &motivo)
{
    m_verificacao.stop();
    QVariantMap item = m_atual;
    m_marca.clear();
    if (!item["loja"].toMap().isEmpty()) {
        // Um jogo falador pode escrever o próprio código de acesso no registro.
        QFile f(arquivoRegistro(item["id"].toString()));
        if (f.open(QIODevice::ReadWrite)) {
            const QString t = QString::fromUtf8(f.readAll()), limpo = Segredos::ocultar(t);
            if (limpo != t) { f.seek(0); f.write(limpo.toUtf8()); f.resize(f.pos()); }
        }
    }
    // Vai junto no aviso: quem recebe pode abrir outro jogo na mesma hora e mudar inicioMs().
    item["inicioMs"] = m_inicioMs;
    const int s = segundos();
    if (m_processo) {
        m_processo->disconnect(this);
        if (m_processo->state() == QProcess::NotRunning) {
            m_processo->deleteLater();
        } else {
            // Ex.: a própria Steam, que segue aberta. Solta sem matar.
            m_processo->setParent(nullptr);
            connect(m_processo, &QProcess::finished, m_processo, &QObject::deleteLater);
        }
        m_processo = nullptr;
    }
    m_relogio.invalidate();
    m_segundosAntes = 0;
    m_atual.clear();
    m_prefixo.clear();
    definirPreparo({});
    QFile::remove(m_pastaEstado + "/sessao.json");
    m_estado = Parado;
    emit terminou(item, s, motivo);
    emit mudou();
}

void Executor::definir(Estado e)
{
    if (m_estado == e) return;
    m_estado = e;
    emit mudou();
}

QString Executor::estado() const
{
    switch (m_estado) {
    case Abrindo: return "abrindo";
    case Rodando: return "rodando";
    case Fechando: return "fechando";
    default: return "parado";
    }
}

void Executor::definirPreparo(const QString &t)
{
    if (m_preparo == t) return;
    m_preparo = t;
    emit preparoMudou();
}

void Executor::gravarSessao() const
{
    QSaveFile f(m_pastaEstado + "/sessao.json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{"marca", QString::fromLatin1(m_marca)}, {"inicio", m_inicioMs},
                                      {"item", QJsonObject::fromVariantMap(m_atual)}}).toJson());
    f.commit();
}

void Executor::retomar()
{
    QFile f(m_pastaEstado + "/sessao.json");
    if (ativo() || !f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_atual = o["item"].toObject().toVariantMap();
    m_marca = o["marca"].toString().toLatin1();
    m_inicioMs = o["inicio"].toInteger();
    if (m_marca.isEmpty() || m_atual.isEmpty() || processos().isEmpty()) {
        m_atual.clear();
        f.remove();
        return;
    }
    m_segundosAntes = qMax<qint64>(0, (QDateTime::currentMSecsSinceEpoch() - m_inicioMs) / 1000);
    m_relogio.start();
    m_desdeAbertura.start();
    m_codigo = 0;
    m_vazio = 0;
    m_estado = Rodando;
    m_verificacao.start(2000);
    emit mudou();
    emit retomado();
}

bool Executor::temRegistro(const QString &id) const { return QFileInfo(arquivoRegistro(id)).size() > 0; }

QString Executor::registro(const QString &id) const
{
    QFile f(arquivoRegistro(id));
    if (!f.open(QIODevice::ReadOnly)) return {};
    if (f.size() > 48 * 1024) f.seek(f.size() - 48 * 1024);
    QString t = QString::fromUtf8(f.readAll());
    static const QRegularExpression cores("\x1b\\[[0-9;?]*[A-Za-z]|\r");
    return Segredos::ocultar(t.remove(cores));
}

static void solto(const QStringList &comando, const QProcessEnvironment &e)
{
    QProcess p;
    p.setProgram(comando.first());
    p.setArguments(comando.mid(1));
    p.setProcessEnvironment(e);
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.startDetached();
}

void Executor::abrirSteam(const QString &url)
{
    m_steamNossa = false;    // agora é a pessoa que está usando
    if (!m_steam->instalada()) return;
    m_steam->verificarAberta();
    const QStringList c = m_steam->comando() + QStringList{url.isEmpty() ? QString("steam://open/main") : url};
    solto(m_steam->aberta() ? c : SteamLeve::separado(c, "cronos-steam"), ambienteDaSteam(m_ambiente));
}

void Executor::sairDoBigPicture()
{
    if (!m_steam->instalada()) return;
    m_steam->verificarAberta();
    if (m_steam->aberta()) solto(m_steam->comando() + QStringList{"steam://close/bigpicture"}, ambienteDaSteam(m_ambiente));
}

QProcessEnvironment Executor::ambienteDaSteam(QProcessEnvironment e)
{
    if (e.value("XDG_CURRENT_DESKTOP").compare("gamescope", Qt::CaseInsensitive) == 0) { e.insert("XDG_CURRENT_DESKTOP", "KDE"); e.insert("XDG_SESSION_DESKTOP", "KDE"); }
    return e;
}

void Executor::fecharSteam()
{
    m_steamNossa = false;
    if (m_steam->instalada()) solto(m_steam->comando() + QStringList{"-shutdown"}, m_ambiente);
}
