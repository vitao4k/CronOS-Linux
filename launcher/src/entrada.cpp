#include "entrada.h"
#include "instalar.h"
#include "loja.h"
#include "segredos.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <QUrl>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <csignal>

Entrada::Entrada(const QProcessEnvironment &ambiente, QObject *pai) : QObject(pai), m_ambiente(ambiente) {}

Entrada::~Entrada()
{
    if (m_processo) { m_processo->disconnect(); m_processo->kill(); m_processo->waitForFinished(2000); }
}

QString Entrada::programa()
{
    const QFileInfo f(QCoreApplication::applicationDirPath() + "/../share/cronos-launcher/abrir-login");
    return f.isExecutable() ? f.canonicalFilePath() : QString();
}

void Entrada::abrir(QObject *o)
{
    auto *loja = qobject_cast<Loja *>(o);
    if (!loja) return;
    if (m_processo) cancelar();
    const QString prog = programa();
    const QString tela = QFileInfo(QCoreApplication::applicationDirPath() + "/../share/cronos-launcher/entrar.qml").canonicalFilePath();
    if (prog.isEmpty() || tela.isEmpty()) { emit falhou(tr("A tela de login não foi encontrada. Reinstale o launcher.")); return; }

    QProcessEnvironment e = m_ambiente;
    e.insert("QT_FORCE_STDERR_LOGGING", "1");
    e.insert("QML_DISABLE_DISK_CACHE", "1");
    if (e.contains("GAMESCOPE_WAYLAND_DISPLAY")) e.insert("QT_QPA_PLATFORM", "xcb");
    m_loja = loja;
    m_nome = loja->nome();
    m_resto.clear();
    m_erros.clear();
    const QString pasta = loja->pastaNavegador();
    if (!pasta.isEmpty()) Segredos::criarPasta(pasta);
    m_processo = new QProcess(this);
    m_processo->setProcessEnvironment(e);
    // Se o launcher cair, a janela com a página de login não pode ficar aberta sozinha.
    m_processo->setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGKILL); ::umask(077); });
    m_processo->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_processo, &QProcess::readyRead, this, &Entrada::ler);
    connect(m_processo, &QProcess::finished, this, [this, p = m_processo] {
        if (p != m_processo) return;
        ler();
        // 127: nem o Qt 6 existe no sistema. 3: o Qt existe, mas sem o navegador.
        const bool faltaModulo = p->exitCode() == 127 || (p->exitCode() == 3 && m_erros.contains("\"QtWebEngine\" is not installed"));
        const bool aberta = m_loja;
        // Desistiu antes de entrar: a sessão pela metade não fica guardada.
        if (m_loja && !m_loja->conectada() && !m_loja->pastaNavegador().isEmpty()) QDir(m_loja->pastaNavegador()).removeRecursively();
        m_processo = nullptr;
        m_loja = nullptr;
        definirTeclado(false);
        emit mudou();
        if (!aberta) { p->deleteLater(); return; }
        if (faltaModulo) emit falhou(tr("Falta o navegador que abre a página de login.") + ' ' + Instalar::aqui("qt6-webengine", "qt6-qtwebengine"));
        else if (p->exitCode() != 0 || p->exitStatus() == QProcess::CrashExit) emit falhou(tr("A janela de login não abriu: %1").arg(QString::fromUtf8(m_erros.trimmed().split('\n').last().right(200))));
        else emit cancelou();
        p->deleteLater();
    });
    m_processo->start(prog, {tela, "--", loja->nome(), loja->enderecoLogin().toString(QUrl::FullyEncoded), loja->id(), pasta.isEmpty() ? QString("-") : pasta});
    emit mudou();
}

void Entrada::ler()
{
    m_resto += m_processo->readAll();
    qsizetype n;
    while ((n = m_resto.indexOf('\n')) >= 0) {
        const QByteArray linha = m_resto.left(n);
        m_resto.remove(0, n + 1);
        if (linha.startsWith("CRONOS-TECLADO ")) { definirTeclado(linha.endsWith('1')); continue; }
        const qsizetype i = linha.indexOf("CRONOS-ENDERECO ");
        if (i < 0) { m_erros = (m_erros + linha + '\n').right(4000); continue; }
        // Só o endereço final da própria loja contém um código; qualquer outro é ignorado.
        const QString codigo = m_loja ? m_loja->codigoDe(QUrl(QString::fromUtf8(linha.mid(i + 16)).trimmed())) : QString();
        if (codigo.isEmpty()) continue;
        Loja *l = m_loja;
        m_loja = nullptr;
        definirTeclado(false);
        m_processo->write("sair\n");
        QTimer::singleShot(6000, m_processo, &QProcess::kill);
        if (!l->pastaNavegador().isEmpty()) l->sessaoAberta();
        l->entrar(codigo);
        emit mudou();
        return;
    }
}

void Entrada::cancelar()
{
    if (!m_processo) return;
    m_loja = nullptr;   // encerrado por nós: não é um erro
    definirTeclado(false);
    emit cancelou();
    emit mudou();
    m_processo->terminate();
    QTimer::singleShot(3000, m_processo, &QProcess::kill);
}
