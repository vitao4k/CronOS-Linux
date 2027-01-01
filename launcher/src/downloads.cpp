#include "downloads.h"
#include "arquivos.h"
#include "segredos.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <csignal>
#include <sys/statvfs.h>
#include <unistd.h>

Downloads::Downloads(const QString &estado, QObject *pai) : QObject(pai), m_estado(estado)
{
    // O progresso chega muitas vezes por segundo; a tela só precisa de duas.
    m_aviso.setSingleShot(true);
    m_aviso.setInterval(500);
    connect(&m_aviso, &QTimer::timeout, this, &Downloads::mudou);
    QFile f(m_estado + "/downloads.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_base = o["base"].toString();
    for (const QJsonValue &v : o["fila"].toArray()) {
        Tarefa t;
        t.loja = v["loja"].toString(); t.id = v["id"].toString(); t.nome = v["nome"].toString(); t.tipo = v["tipo"].toString();
        t.base = v["base"].toString(); t.plataforma = v["plataforma"].toString(); t.erro = v["erro"].toString();
        t.estado = v["estado"].toString("fila"); t.pct = v["pct"].toDouble(); t.tamanho = v["tamanho"].toDouble();
        t.pasta = v["pasta"].toString();
        if (t.estado == "baixando") t.estado = "fila";
        for (const QJsonValue &a : v["antes"].toArray()) t.antes << a.toString();
        m_fila << t;
    }
}

Downloads::~Downloads()
{
    if (!m_processo) return;
    m_processo->disconnect();
    if (m_processo->processId() <= 0) return;         // já terminou: o sinal iria para o próprio launcher
    ::kill(-pid_t(m_processo->processId()), SIGINT);  // o que já baixou fica guardado
    if (!m_processo->waitForFinished(5000) && m_processo->processId() > 0) ::kill(-pid_t(m_processo->processId()), SIGKILL);
}

void Downloads::iniciar() { proximo(); }

void Downloads::gravar()
{
    QJsonArray a;
    for (const Tarefa &t : std::as_const(m_fila))
        a.append(QJsonObject{{"loja", t.loja}, {"id", t.id}, {"nome", t.nome}, {"tipo", t.tipo}, {"base", t.base}, {"plataforma", t.plataforma}, {"estado", t.estado},
                             {"erro", t.erro}, {"pct", t.pct}, {"tamanho", t.tamanho}, {"pasta", t.pasta}, {"antes", QJsonArray::fromStringList(t.antes)}});
    QSaveFile f(m_estado + "/downloads.json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{"base", m_base}, {"fila", a}}).toJson());
    f.commit();
}

int Downloads::indice(const QString &chave) const
{
    for (int n = 0; n < m_fila.size(); ++n)
        if (m_fila[n].chave() == chave) return n;
    return -1;
}

QVariantList Downloads::fila() const
{
    QVariantList l;
    for (const Tarefa &t : m_fila)
        l << QVariantMap{{"chave", t.chave()}, {"loja", t.loja}, {"id", t.id}, {"nome", t.nome}, {"tipo", t.tipo}, {"estado", m_jogo && t.estado == "fila" ? QString("jogo") : t.estado},
                         {"pct", t.pct}, {"velocidade", t.velocidade}, {"baixado", t.baixado}, {"falta", t.falta}, {"tamanho", t.tamanho}, {"erro", t.erro},
                         {"capaUrl", m_lojas.contains(t.loja) ? m_lojas[t.loja]->jogo(t.id)["capaUrl"] : QVariant()}};
    if (m_externos) l += m_externos();
    return l;
}

static bool baixando(const QVariant &v) { return v.toMap()["estado"] == "baixando"; }

bool Downloads::ativo() const
{
    if (m_processo) return true;
    const QVariantList l = m_externos ? m_externos() : QVariantList();
    return std::any_of(l.cbegin(), l.cend(), baixando);
}

int Downloads::quantos() const { return int(m_fila.size()) + (m_externos ? int(m_externos().size()) : 0); }

double Downloads::pct() const
{
    if (m_processo && !m_fila.isEmpty()) return m_fila.first().pct;
    if (m_externos) for (const QVariant &v : m_externos()) if (baixando(v)) return v.toMap()["pct"].toDouble();
    return m_fila.isEmpty() ? 0 : m_fila.first().pct;
}

QVariantMap Downloads::item(const QString &loja, const QString &id) const
{
    const int n = indice(loja + '-' + id);
    if (n < 0 && m_externos) for (const QVariant &v : m_externos()) if (v.toMap()["chave"] == loja + '-' + id) return v.toMap();
    return n < 0 ? QVariantMap() : fila()[n].toMap();
}

QString Downloads::pastaPadrao() const { return m_base.isEmpty() ? QDir::homePath() + "/Jogos" : m_base; }

void Downloads::definirPasta(const QString &pasta) { m_base = pasta; gravar(); emit mudou(); }

QVariantList Downloads::lugares() const
{
    QVariantList l;
    QStringList vistos;
    auto por = [&](const QString &nome, const QString &pasta) {
        if (vistos.contains(pasta)) return;
        vistos << pasta;
        l << QVariantMap{{"nome", nome}, {"pasta", pasta}, {"livre", livre(pasta)}};
    };
    por(tr("Pasta pessoal"), QDir::homePath() + "/Jogos");
    for (const QVariant &v : Arquivos().lugares()) {
        const QVariantMap m = v.toMap();
        const QString c = m["caminho"].toString();
        if (m["icone"] == "disco" && c != "/" && QFileInfo(c).isWritable()) por(m["nome"].toString(), c + "/Jogos");
    }
    if (!m_base.isEmpty()) por(tr("Última usada"), m_base);
    return l;
}

double Downloads::livre(const QString &pasta) const
{
    // A pasta pode ainda não existir: mede no primeiro diretório acima que existe.
    QString p = QDir::cleanPath(pasta);
    while (!QFileInfo::exists(p) && p.count('/') > 1) p = QFileInfo(p).path();
    struct statvfs s {};
    if (statvfs(QFile::encodeName(QFileInfo::exists(p) ? p : "/").constData(), &s) != 0) return -1;
    return double(s.f_frsize) * double(s.f_bavail);
}

QString Downloads::adicionar(const QString &loja, const QString &id, const QString &tipo, const QString &base, const QString &plataforma, double tamanho)
{
    Loja *l = m_lojas.value(loja);
    if (!l) return tr("Loja desconhecida.");
    if (indice(loja + '-' + id) >= 0) return tr("Este jogo já está na fila.");
    if (m_bloqueio) if (const QString m = m_bloqueio(loja + '-' + id); !m.isEmpty()) return m;
    Tarefa t;
    t.loja = loja; t.id = id; t.tipo = tipo; t.plataforma = plataforma; t.tamanho = tamanho;
    t.nome = l->jogo(id)["nome"].toString();
    if (tipo == "instalar") {
        t.base = QDir::cleanPath(base);
        if (!QDir().mkpath(t.base) || !QFileInfo(t.base).isWritable()) return tr("Não é possível gravar em %1.").arg(t.base);
        t.antes = QDir(t.base).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
        m_base = t.base;
    }
    m_fila << t;
    gravar();
    emit mudou();
    proximo();
    return {};
}

void Downloads::proximo()
{
    if (m_processo || m_jogo || m_parando) return;
    int n = 0;
    while (n < m_fila.size() && m_fila[n].estado != "fila") ++n;
    if (n >= m_fila.size()) { emit mudou(); return; }
    m_fila.move(n, 0);
    Tarefa &t = m_fila.first();
    Loja *l = m_lojas.value(t.loja);
    const Loja::Comando c = l ? l->comandoDownload(t.tipo, t.id, t.base, t.plataforma) : Loja::Comando{{}, {}, tr("Loja desconhecida.")};
    if (!c.erro.isEmpty()) {
        t.estado = "erro";
        t.erro = c.erro;
        gravar();
        emit mudou();
        return;
    }
    t.estado = "baixando";
    t.erro.clear();
    t.velocidade = 0;
    t.falta = -1;
    m_fim.clear();
    QFile::remove(m_estado + "/registros/download-" + t.chave() + ".log");
    m_processo = new QProcess(this);
    m_processo->setProcessEnvironment(c.ambiente);
    m_processo->setProcessChannelMode(QProcess::MergedChannels);
    m_processo->setStandardInputFile(QProcess::nullDevice());
    m_processo->setWorkingDirectory(QDir::homePath());
    m_processo->setChildProcessModifier([] {
        ::setsid();
        if (::nice(10) == -1) { /* sem problema: só não terá prioridade baixa */ }
    });
    connect(m_processo, &QProcess::readyRead, this, &Downloads::ler);
    connect(m_processo, &QProcess::finished, this, [this](int cod, QProcess::ExitStatus s) { acabou(s == QProcess::CrashExit ? 128 : cod); });
    connect(m_processo, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) acabou(127); });
    m_processo->start(c.partes.first(), c.partes.mid(1));
    gravar();
    emit mudou();
}

Downloads::Progresso Downloads::lerProgresso(const QString &t)
{
    // Mesmo formato no legendary e no gogdl. Vale a última ocorrência.
    static const QRegularExpression rp("Progress: ([\\d.]+)"), re("ETA: (\\d+):(\\d+):(\\d+)"), rv("\\+ Download\\s*- ([\\d.]+) MiB/s"), rb("Downloaded: ([\\d.]+) MiB");
    auto ultima = [&](const QRegularExpression &r) {
        QRegularExpressionMatch m;
        for (auto it = r.globalMatch(t); it.hasNext();) m = it.next();
        return m;
    };
    Progresso p;
    if (const auto m = ultima(rp); m.hasMatch()) p.pct = qBound(0.0, m.captured(1).toDouble(), 100.0);
    if (const auto m = ultima(re); m.hasMatch()) p.falta = m.captured(1).toInt() * 3600 + m.captured(2).toInt() * 60 + m.captured(3).toInt();
    if (const auto m = ultima(rv); m.hasMatch()) p.velocidade = m.captured(1).toDouble() * 1024 * 1024;
    if (const auto m = ultima(rb); m.hasMatch()) p.baixado = m.captured(1).toDouble() * 1024 * 1024;
    return p;
}

QString Downloads::traduzirErro(const QString &s)
{
    if (s.contains("disk space", Qt::CaseInsensitive) || s.contains("No space left")) return tr("Não há espaço suficiente no disco.");
    // Vem antes: sem internet, as ferramentas também dizem que o login falhou.
    if (s.contains("ConnectionError") || s.contains("Max retries") || s.contains("Name or service not known") || s.contains("Temporary failure")) return tr("A conexão com a internet caiu.");
    if (s.contains("Login failed") || s.contains("Log in failed") || s.contains("401")) return tr("O acesso à conta expirou. Entre de novo na loja.");
    if (s.contains("Permission denied")) return tr("Sem permissão para gravar na pasta escolhida.");
    if (s.contains("env: ") && s.contains("python3")) return tr("Falta o Python 3 neste computador.");
    return tr("O download parou com um erro.");
}

void Downloads::registrar(const QString &texto)
{
    if (m_fila.isEmpty()) return;
    QDir().mkpath(m_estado + "/registros");
    QFile f(m_estado + "/registros/download-" + m_fila.first().chave() + ".log");
    if (f.size() < 4 * 1024 * 1024 && f.open(QIODevice::Append)) f.write(Segredos::ocultar(texto).toUtf8());
}

void Downloads::ler()
{
    if (!m_processo || m_fila.isEmpty()) return;
    const QString t = QString::fromUtf8(m_processo->readAll());
    registrar(t);
    m_fim = (m_fim + t).right(6000);
    const Progresso p = lerProgresso(t);
    Tarefa &x = m_fila.first();
    if (p.pct >= 0) x.pct = p.pct;
    if (p.velocidade >= 0) x.velocidade = p.velocidade;
    if (p.falta >= 0) x.falta = p.falta;
    if (p.baixado >= 0) x.baixado = p.baixado;
    static const QRegularExpression onde("Install path: ([^\\n]+)");
    if (const auto m = onde.match(t); m.hasMatch() && x.pasta.isEmpty()) { x.pasta = QDir::cleanPath(m.captured(1).trimmed()); gravar(); }
    if (!m_aviso.isActive()) m_aviso.start();
}

void Downloads::parar()
{
    if (!m_processo) return;
    m_parando = true;
    const pid_t grupo = pid_t(m_processo->processId());
    if (grupo <= 0) return;
    ::kill(-grupo, SIGINT);
    // O gogdl leva alguns segundos para guardar o ponto em que parou.
    QTimer::singleShot(20000, m_processo, [grupo] { ::kill(-grupo, SIGKILL); });
}

void Downloads::acabou(int codigo)
{
    if (!m_processo) return;
    ler();
    m_processo->deleteLater();
    m_processo = nullptr;
    if (m_fila.isEmpty()) return;
    const Tarefa t = m_fila.first();
    const bool parado = m_parando;
    m_parando = false;
    if (parado) {
        if (const auto f = std::exchange(m_depois, nullptr)) f();
        gravar();
        emit mudou();
        proximo();
        return;
    }
    if (codigo != 0) {
        Tarefa &x = m_fila.first();
        // Uma queda de rede no meio da noite não pode parar a fila: tenta mais três vezes.
        const QString erro = codigo == 127 ? tr("Falta o Python 3 neste computador.") : traduzirErro(m_fim);
        if (codigo != 127 && x.tentativas < 3 && !m_fim.contains("disk space", Qt::CaseInsensitive)) {
            ++x.tentativas;
            x.estado = "fila";
            m_jogo ? void() : QTimer::singleShot(5000 * x.tentativas, this, &Downloads::proximo);
        } else {
            x.estado = "erro";
            x.erro = erro;
            emit terminou(x.nome, x.tipo, erro);
            QTimer::singleShot(0, this, &Downloads::proximo);
        }
        gravar();
        emit mudou();
        return;
    }
    m_parando = true;  // segura a fila até a loja registrar o jogo
    m_lojas[t.loja]->concluirDownload(t.tipo, t.id, t.base, t.plataforma, [this, t](const QString &erro) {
        m_parando = false;
        const int n = indice(t.chave());
        if (n >= 0) {
            if (erro.isEmpty()) m_fila.removeAt(n);
            else { m_fila[n].estado = "erro"; m_fila[n].erro = erro; }
        }
        gravar();
        emit mudou();
        emit terminou(t.nome, t.tipo, erro);
        proximo();
    });
}

void Downloads::pausar(const QString &chave)
{
    const int n = indice(chave);
    if (n < 0) return;
    const bool rodando = m_fila[n].estado == "baixando";
    m_fila[n].estado = "pausado";
    m_fila[n].velocidade = 0;
    if (rodando) parar();
    gravar();
    emit mudou();
}

void Downloads::retomar(const QString &chave)
{
    const int n = indice(chave);
    if (n < 0 || m_fila[n].estado == "baixando") return;
    m_fila[n].estado = "fila";
    m_fila[n].erro.clear();
    m_fila[n].tentativas = 0;
    gravar();
    emit mudou();
    proximo();
}

void Downloads::subir(const QString &chave)
{
    const int n = indice(chave);
    if (n <= 0) return;
    const bool rodando = m_processo && m_fila.first().estado == "baixando";
    if (rodando) {
        m_fila.first().estado = "fila";
        m_depois = [this, chave] { if (const int i = indice(chave); i > 0) m_fila.move(i, 0); };
        m_fila[n].estado = "fila";
        parar();
    } else {
        m_fila[n].estado = "fila";
        m_fila.move(n, 0);
    }
    gravar();
    emit mudou();
    proximo();
}

void Downloads::cancelar(const QString &chave)
{
    const int n = indice(chave);
    if (n < 0) return;
    auto tirar = [this, chave] {
        const int i = indice(chave);
        if (i < 0) return;
        const Tarefa t = m_fila.takeAt(i);
        if (t.tipo != "instalar" || t.base.isEmpty()) return;
        // Só apaga a pasta que o próprio download criou: é a que ele informou (ou tem o arquivo de controle dele) e não existia antes.
        for (const QFileInfo &d : QDir(t.base).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            if (t.antes.contains(d.fileName())) continue;
            const QString p = d.filePath();
            const bool gog = QFile::exists(p + "/.gogdl-resume") || QFile::exists(p + "/goggame-" + t.id + ".info") || QFile::exists(p + "/.gogdl-linux-manifest");
            if ((t.loja == "epic" && p == t.pasta) || (t.loja == "gog" && gog)) QDir(p).removeRecursively();
        }
    };
    if (m_fila[n].estado == "baixando" && m_processo) {
        m_depois = tirar;
        parar();
    } else {
        tirar();
        gravar();
        emit mudou();
        proximo();
    }
}

void Downloads::jogoAberto(bool sim)
{
    if (sim && !m_pausaNoJogo) return;
    if (m_jogo == sim) return;
    m_jogo = sim;
    if (sim && m_processo && !m_parando) {
        m_fila.first().estado = "fila";
        m_fila.first().velocidade = 0;
        parar();
    }
    emit mudou();
    if (!sim) proximo();
}
