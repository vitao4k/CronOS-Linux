#include "site.h"
#include "entrada.h"
#include "loja.h"
#include "segredos.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTimer>
#include <QUrl>
#include <csignal>
#include <sys/prctl.h>
#include <sys/stat.h>

Site::Site(const QProcessEnvironment &ambiente, const QString &dados, QObject *pai) : QObject(pai), m_ambiente(ambiente), m_pasta(dados + "/sites") {}

Site::~Site()
{
    if (m_processo) { m_processo->disconnect(); m_processo->kill(); m_processo->waitForFinished(2000); }
}

void Site::abrir(const QString &url, bool lembrar)
{
    const QUrl u(url);
    if (u.scheme() != "https" || u.host().isEmpty()) { emit falhou(tr("Endereço inválido.")); return; }
    if (m_processo) fechar();
    const QString prog = Entrada::programa();
    const QString tela = QFileInfo(QCoreApplication::applicationDirPath() + "/../share/cronos-launcher/site.qml").canonicalFilePath();
    if (prog.isEmpty() || tela.isEmpty()) { emit semNavegador(url); return; }
    QProcessEnvironment e = m_ambiente;
    e.insert("QT_FORCE_STDERR_LOGGING", "1");
    e.insert("QML_DISABLE_DISK_CACHE", "1");
    // Pelo X11 o controle consegue mover o ponteiro e digitar nela.
    if (QGuiApplication::platformName() == "xcb") e.insert("QT_QPA_PLATFORM", "xcb");
    QString pasta = lembrar ? m_pasta : QString("-"), modo = "sites";
    Loja *loja = nullptr;
    for (Loja *l : std::as_const(m_lojas)) if (l->conectada() && l->ehPagina(u.host())) loja = l;
    const bool conectar = loja && loja->temBilhete() && loja->sessaoVencida();
    if (loja) { pasta = loja->pastaNavegador(); modo = conectar ? "loja-espera" : "loja"; }
    if (pasta != "-") Segredos::criarPasta(pasta);
    auto *p = new QProcess(this);
    m_processo = p;
    p->setProcessEnvironment(e);
    // Se o launcher cair, a janela vai junto.
    p->setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGKILL); ::umask(077); });
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p, url](int codigo, QProcess::ExitStatus fim) {
        const QByteArray saida = m_fim + p->readAll();
        p->deleteLater();
        if (p != m_processo) return;
        m_processo = nullptr;
        definirTeclado(false);
        emit mudou();
        if (codigo == 127 || (codigo == 3 && saida.contains("QtWebEngine"))) emit semNavegador(url);
        else {
            if (codigo != 0 && fim == QProcess::NormalExit) emit falhou(tr("A janela do site não abriu: %1").arg(QString::fromUtf8(saida.trimmed().split('\n').last().right(200))));
            emit fechou();
        }
    });
    // Mensagens das páginas não interessam e podem ter dados pessoais: só o fim fica, na memória, para explicar um erro.
    m_fim.clear();
    connect(p, &QProcess::readyRead, this, [this, p] { 
        const QByteArray t = p->readAll();
        if (p != m_processo) return;
        m_fim = (m_fim + t).right(3000);
        // A última palavra do teclado. Uma linha cortada no meio chega inteira na próxima leitura.
        const qsizetype i = m_fim.lastIndexOf("\nCRONOS-TECLADO "), n = i + 16;
        if (i >= 0 && n < m_fim.size()) definirTeclado(m_fim[n] == '1');
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, url](QProcess::ProcessError erro) {
        if (erro != QProcess::FailedToStart || p != m_processo) return;
        m_processo = nullptr;
        p->deleteLater();
        emit mudou();
        emit semNavegador(url);
    });
    p->start(prog, {tela, "--", url, pasta, modo});
    if (conectar) loja->bilhete(url, [this, p = QPointer(p), loja, url](const QString &ir) {
        if (!p || p != m_processo) return;
        if (!ir.isEmpty()) loja->sessaoAberta();
        p->write("ir " + (ir.isEmpty() ? url : ir).toUtf8() + '\n');
    });
    emit mudou();
}

void Site::fechar()
{
    QProcess *p = m_processo;
    if (!p) return;
    m_processo = nullptr;
    definirTeclado(false);
    p->write("sair\n");
    QTimer::singleShot(4000, p, &QProcess::kill);
    emit mudou();
    emit fechou();
}

bool Site::temDados() const { return QDir(m_pasta).exists(); }
bool Site::apagarDados() { fechar(); return !temDados() || QDir(m_pasta).removeRecursively(); }
