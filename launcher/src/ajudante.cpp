#include "ajudante.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <unistd.h>
#include <utility>

static QByteArray ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? f.read(1 << 20) : QByteArray();
}

Ajudante::Ajudante(const QString &pasta, const QProcessEnvironment &ambiente, const QString &raiz, QObject *pai)
    : QObject(pai), m_pasta(pasta + "/servico"), m_raiz(raiz), m_ambiente(ambiente)
{
    connect(&m_conexao, &QLocalSocket::readyRead, this, &Ajudante::ler);
    connect(&m_conexao, &QLocalSocket::connected, this, [this] { m_conexao.write(m_pedido); });
    connect(&m_conexao, &QLocalSocket::disconnected, this, [this] {
        ler();
        if (!ocupado()) return;
        if (m_op == "remover" && !QFile::exists(m_raiz + "/etc/cronos/permitidos")) acabar(true, tr("Autorização removida. Os ajustes já aplicados continuam como estão."));
        else acabar(false, tr("O serviço de ajustes parou no meio. Confira os valores e tente de novo."));
    });
    connect(&m_conexao, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError e) {
        if (e != QLocalSocket::PeerClosedError && ocupado()) acabar(false, tr("O serviço de ajustes não respondeu. Autorize de novo em Configurações > Desempenho."));
    });
    atualizar();
}

void Ajudante::atualizar()
{
    // No CronOS o serviço vem com o sistema. Nos outros, é instalado em /usr/local.
    int versao = 0;
    for (const char *d : {"/usr/local/libexec/cronos/versao", "/usr/lib/cronos/versao"}) versao = std::max(versao, ::ler(m_raiz + d).trimmed().toInt());
    const bool pode = ::ler(m_raiz + "/etc/cronos/permitidos").split('\n').contains(QByteArray::number(::getuid()));
    m_estado = !versao || !pode || !QFileInfo::exists(m_raiz + "/run/cronos/ajudante.sock") ? "ausente" : versao < VERSAO ? "antigo" : "pronto";
    m_salvos = QJsonDocument::fromJson(::ler(m_raiz + "/etc/cronos/desempenho.json")).object().toVariantMap();
    emit mudou();
}

QString Ajudante::pedir(const QVariantMap &pedido, const QString &titulo, bool calado)
{
    if (!m_pergunta.isEmpty()) return tr("Primeiro decida sobre o ajuste que está em teste.");
    if (ocupado() && m_titulo.isEmpty()) { m_proximo = {{"pedido", pedido}, {"titulo", titulo}, {"calado", calado}}; return {}; }    // era só uma leitura
    if (ocupado()) return tr("Espere o ajuste atual terminar.");
    if (!pronto()) return tr("Falta autorizar os ajustes deste PC.");
    m_op = pedido["op"].toString();
    m_titulo = titulo;
    m_calado = calado;
    m_texto.clear();
    m_pct = -1;
    if (!titulo.isEmpty()) m_erro.clear();
    m_pedido = QJsonDocument(QJsonObject::fromVariantMap(pedido)).toJson(QJsonDocument::Compact) + '\n';
    emit mudou();
    emit andou();
    m_conexao.abort();
    m_conexao.connectToServer(m_raiz + "/run/cronos/ajudante.sock");
    return {};
}

void Ajudante::ler()
{
    while (m_conexao.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_conexao.readLine()).object();
        const QString t = o["t"].toString();
        if (t == "andamento") {
            m_pct = o["pct"].toInt(-1);
            m_texto = o["x"].toString();
            emit andou();
        } else if (t == "pergunta") {
            m_pergunta = o.toVariantMap();
            emit mudou();
            emit perguntou();
        } else if (t == "dados") {
            emit dados(m_op, o["d"].toObject().toVariantMap());
        } else if (t == "fim") {
            if (o["codigo"] == "negado") m_estado = "ausente";
            acabar(o["ok"].toBool(), o["x"].toString());
            return;
        }
    }
}

void Ajudante::acabar(bool ok, const QString &texto)
{
    const QString op = std::exchange(m_op, {});
    m_pergunta.clear();
    const bool leitura = m_titulo.isEmpty();       // sem título, ninguém pediu: não há o que avisar
    if (!ok && !leitura) m_erro = {{"op", op}, {"texto", texto}};
    m_conexao.abort();
    atualizar();
    emit terminou(op, ok, leitura ? QString() : texto, m_calado);
    if (const QVariantMap p = std::exchange(m_proximo, {}); !p.isEmpty()) pedir(p["pedido"].toMap(), p["titulo"].toString(), p["calado"].toBool());
}

void Ajudante::responder(bool sim)
{
    if (m_pergunta.isEmpty()) return;
    m_pergunta.clear();
    m_texto = sim ? tr("Salvando...") : tr("Desfazendo...");
    m_pct = -1;
    m_conexao.write(sim ? "{\"responder\":true}\n" : "{\"responder\":false}\n");
    emit mudou();
    emit andou();
}

// A segunda opção de sim: salvar o que a pessoa escolheu, e não o que o teste recomendou.
void Ajudante::manterMinha()
{
    if (m_pergunta.isEmpty() || !m_pergunta["minha"].toBool()) return;
    m_pergunta.clear();
    m_texto = tr("Salvando...");
    m_pct = -1;
    m_conexao.write("{\"responder\":\"minha\"}\n");
    emit mudou();
    emit andou();
}

void Ajudante::cancelar()
{
    if (!ocupado()) return;
    m_pergunta.clear();
    m_texto = tr("Desfazendo...");
    m_pct = -1;
    m_conexao.write("{\"cancelar\":true}\n");
    emit mudou();
    emit andou();
}

QString Ajudante::suspensoAgora()
{
    QStringList partes;
    QByteArray quando;
    for (const auto &[f, nome] : {std::pair{"/var/lib/cronos-cpu/suspenso", tr("da CPU")}, std::pair{"/var/lib/cronos/gpu-suspenso", tr("da GPU")}})
        if (const QFileInfo i(m_raiz + f); i.exists()) { partes << nome; quando += QByteArray::number(i.lastModified().toSecsSinceEpoch()) + '\n'; }
    const QString visto = QFileInfo(m_pasta).path() + "/bc250/suspenso-visto";
    if (partes.isEmpty() || ::ler(visto) == quando) return {};
    QDir().mkpath(QFileInfo(visto).path());
    if (QFile f(visto); f.open(QIODevice::WriteOnly)) f.write(quando);
    return tr("O PC desligou de repente, então o clock %1 que você salvou não foi aplicado. Para voltar a usar: Configurações > Desempenho.").arg(partes.join(tr(" e ")));
}

void Ajudante::limparErro() { m_erro.clear(); emit mudou(); }

// ---- Instalação ----
bool Ajudante::copiar()
{
    // O sudo não enxerga o que está dentro do AppImage: copia para uma pasta comum.
    QDir(m_pasta).removeRecursively();
    if (!QDir().mkpath(m_pasta + "/bc250_smu")) return false;
    const auto todos = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther;
    auto por = [&](const QString &de, const QString &nome) { return QFile::copy(de, m_pasta + '/' + nome) && QFile::setPermissions(m_pasta + '/' + nome, todos); };
    bool ok = por(":/servico/ajudante.py", "ajudante.py") && por(":/servico/jogo.py", "jogo.py") && por(":/servico/papel.jpg", "papel.jpg") && por(":/servico/papel.js", "papel.js") && por(":/servico/temperatura.py", "temperatura.py") && por(":/servico/sistema.py", "sistema.py") && por(":/servico/versoes-bc250.txt", "versoes-bc250.txt") && por(":/servico/abertura.py", "abertura.py") && por(":/servico/abertura-720.xz", "abertura-720.xz") && por(":/servico/abertura-1080.xz", "abertura-1080.xz") && por(":/servico/abertura-1440.xz", "abertura-1440.xz") && por(":/servico/abertura-2160.xz", "abertura-2160.xz") && por(":/servico/instalar.sh", "instalar.sh") && por(":/swap/swap.sh", "swap.sh") && por(":/cu/cu.py", "cu.py") && por(":/cu/registros.py", "registros.py") && por(":/cpu/cpu.py", "cpu.py") && por(":/gpu/tensao.py", "tensao.py");
    for (const QString &a : QDir(":/cpu/bc250_smu").entryList(QDir::Files)) ok = ok && por(":/cpu/bc250_smu/" + a, "bc250_smu/" + a);
    const QString bin = QCoreApplication::applicationDirPath();
    for (const char *c : {"carga-cpu", "carga-gpu"}) {
        QString de;
        for (const QString &x : {bin + "/../share/cronos-launcher/" + c, bin + '/' + c}) if (de.isEmpty() && QFile::exists(x)) de = x;
        ok = ok && !de.isEmpty() && por(de, c);
    }
    return ok;
}

QStringList Ajudante::argumentosInstalar() const
{
    QStringList a{m_pasta + "/instalar.sh", QString::number(::getuid())};
    // O que já se sabia das unidades da GPU, de antes de o serviço existir.
    if (const QString e = QFileInfo(m_pasta).path() + "/bc250/cu/estado.json"; QFile::exists(e)) a << e;
    return a;
}

QString Ajudante::comandoInstalar()
{
    if (!copiar()) return {};
    QString c = "sudo bash";
    for (QString a : argumentosInstalar()) c += " '" + a.replace("'", "'\\''") + '\'';
    return c;
}

QString Ajudante::sudo() const { return QStandardPaths::findExecutable("sudo", m_ambiente.value("PATH", "/usr/bin:/bin").split(':', Qt::SkipEmptyParts)); }

bool Ajudante::dispensaSenha() const
{
    if (sudo().isEmpty()) return false;
    QProcess p;
    p.setProcessEnvironment(m_ambiente);
    p.start(sudo(), {"-n", "-k", "true"});
    return p.waitForFinished(3000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

void Ajudante::instalar(const QString &senha)
{
    if (m_instalador) return;
    if (sudo().isEmpty()) { emit instalou(false, tr("Este sistema não tem o sudo."), false); return; }
    if (!copiar()) { emit instalou(false, tr("Não consegui preparar os arquivos do serviço. Baixe o launcher de novo."), false); return; }
    m_instalador = new QProcess(this);
    QProcessEnvironment e = m_ambiente;
    e.insert("LC_ALL", "C.UTF-8");      // as mensagens do sudo, em inglês, para saber o que houve
    m_instalador->setProcessEnvironment(e);
    m_instalador->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_instalador, &QProcess::finished, this, [this](int codigo, QProcess::ExitStatus s) {
        const QString saida = QString::fromUtf8(m_instalador->readAll()).trimmed();
        m_instalador->deleteLater();
        m_instalador = nullptr;
        QDir(m_pasta).removeRecursively();
        const bool ok = s == QProcess::NormalExit && codigo == 0;
        const bool errada = !ok && (saida.contains("incorrect password") || saida.contains("Sorry, try again") || saida.contains("password is required") || saida.contains("no password was provided"));
        atualizar();
        QString t = saida.section('\n', -1);
        if (errada) t = tr("Senha incorreta.");
        else if (saida.contains("not in the sudoers") || saida.contains("may not run") || saida.contains("not allowed")) t = tr("A sua conta não é de administrador neste PC.");
        else if (t.startsWith("Não deu certo: ")) t = t.mid(15);
        if (ok && m_estado != "pronto") { emit instalou(false, tr("O serviço foi instalado, mas não abriu. Reinicie o PC e tente de novo."), false); return; }
        emit instalou(ok, ok ? tr("Autorizado. Os ajustes agora são aplicados sem senha.") : t.isEmpty() ? tr("A instalação não terminou.") : t, errada);
    });
    connect(m_instalador, &QProcess::errorOccurred, this, [this](QProcess::ProcessError x) {
        if (x != QProcess::FailedToStart) return;
        m_instalador->deleteLater();
        m_instalador = nullptr;
        emit mudou();
        emit instalou(false, tr("Não consegui abrir o sudo."), false);
    });
    // -k: sempre confere a senha digitada. Ela segue pela entrada do programa, e não como argumento, que outros veriam.
    m_instalador->start(sudo(), QStringList{"-S", "-k", "-p", "", "bash"} + argumentosInstalar());
    QByteArray b = senha.toUtf8() + '\n';
    m_instalador->write(b);
    m_instalador->closeWriteChannel();
    b.fill('\0');
    emit mudou();
}
