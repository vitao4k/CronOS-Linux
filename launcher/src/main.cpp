#include "ajudante.h"
#include "atualizador.h"
#include "temperatura.h"
#include "ajustes.h"
#include "opcoessteam.h"
#include "processos.h"
#include "steamleve.h"
#include "visualc.h"
#include "volta.h"
#include "ampliador.h"
#include "anticheat.h"
#include "aplicativos.h"
#include "armazenamento.h"
#include "conexoes.h"
#include "consumo.h"
#include "quadros.h"
#include <sys/prctl.h>
#include "desinstalador.h"
#include "enxuto.h"
#include "contasteam.h"
#include "despedida.h"
#include "efeitos.h"
#include "hardware.h"
#include "overclock.h"
#include "processador.h"
#include "site.h"
#include "som.h"
#include "telas.h"
#include "terminal.h"
#include "arquivos.h"
#include "arte.h"
#include "biblioteca.h"
#include "capas.h"
#include "controle.h"
#include "cursor.h"
#include "downloads.h"
#include "entrada.h"
#include "instalar.h"
#include "epic.h"
#include "executor.h"
#include "glifos.h"
#include "gog.h"
#include "janelas.h"
#include "lojarecomp.h"
#include "memoria.h"
#include "otimizacao.h"
#include "proton.h"
#include "protons.h"
#include "recomp.h"
#include "unidades.h"
#include "rede.h"
#include "sistema.h"
#include "steam.h"
#include "vitrine.h"
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>
#include <QSocketNotifier>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

// Reabre este mesmo programa dentro do Gamescope, do tamanho da tela.
static int abrirNoGamescope(const QGuiApplication &app, const QStringList &args)
{
    const QString gs = QStandardPaths::findExecutable("gamescope");
    if (gs.isEmpty()) {
        qCritical("O gamescope não está instalado. %s", qPrintable(Instalar::aqui("gamescope", "gamescope")));
        return 1;
    }
    const QScreen *t = app.primaryScreen();
    const QSize px = t ? (QSizeF(t->size()) * t->devicePixelRatio()).toSize() : QSize(1920, 1080);
    const QString w = QString::number(px.width()), h = QString::number(px.height());
    QStringList c{gs, "-f", "-W", w, "-H", h, "-w", w, "-h", h, "-r", QString::number(t ? qRound(t->refreshRate()) : 60),
                  "--hide-cursor-delay", "3000"};
    c += qEnvironmentVariable("CRONOS_GAMESCOPE").split(' ', Qt::SkipEmptyParts);
    c << "--" << app.applicationFilePath();
    for (const QString &a : args.mid(1))
        if (a != "--gamescope") c << a;
    QList<QByteArray> bytes;
    for (const QString &x : std::as_const(c)) bytes << x.toLocal8Bit();
    QList<char *> argv;
    for (QByteArray &b : bytes) argv << b.data();
    argv << nullptr;
    execv(argv[0], argv.data());
    qCritical("Não foi possível abrir o gamescope.");
    return 1;
}

// Fora do KDE o Qt não sabe qual é o tema de ícones: lê o escolhido, ou usa um que exista.
static QString temaDeIcones()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kdeglobals");
    bool secao = false;
    QStringList nomes;
    while (f.isOpen() || f.open(QIODevice::ReadOnly)) {
        if (f.atEnd()) break;
        const QString l = QString::fromUtf8(f.readLine()).trimmed();
        if (l.startsWith('[')) secao = l == "[Icons]";
        else if (secao && l.startsWith("Theme=")) nomes << l.mid(6);
    }
    nomes << "breeze-dark" << "breeze" << "Papirus-Dark" << "Papirus" << "Adwaita";
    for (const QString &n : std::as_const(nomes))
        for (const QString &p : QIcon::themeSearchPaths())
            if (QFile::exists(p + '/' + n + "/index.theme")) return n;
    return "hicolor";
}

int main(int argc, char **argv)
{
    ::prctl(PR_SET_NAME, "cronos-launcher");      // no AppImage, o nome seria "AppRun", e a troca de modo não o acharia
    // Antes de tudo, sem depender de tela: é assim que o launcher em uso confere um AppImage novo.
    if (argc == 2 && !qstrcmp(argv[1], "--version")) { puts("cronos-launcher " VERSAO_SISTEMA); return 0; }
    // Ambiente original, antes dos nossos ajustes: é o que os jogos recebem.
    const QProcessEnvironment ambiente = QProcessEnvironment::systemEnvironment();
    // O AppImage leva só o suporte a X11, que também funciona no Wayland e no Gamescope (XWayland).
    // O controle das janelas dentro do Gamescope também depende do X11.
    if (qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY") || qEnvironmentVariableIsSet("CRONOS_CONSOLE")
        || (qEnvironmentVariableIsSet("APPDIR") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM")))
        qputenv("QT_QPA_PLATFORM", "xcb");

    QGuiApplication app(argc, argv);
    app.setApplicationName("cronos-launcher");
    app.setApplicationDisplayName(NOME_SISTEMA);
    app.setApplicationVersion(VERSAO_SISTEMA);
    app.setDesktopFileName("cronos-launcher");
    app.setQuitOnLastWindowClosed(false);  // a janela some durante o jogo
    // Usa a fonte que vem junto; assim o visual não depende do que está instalado.
    const QDir fontes(app.applicationDirPath() + "/../share/cronos-launcher/fontes");
    for (const QString &f : fontes.entryList({"*.otf"})) QFontDatabase::addApplicationFont(fontes.filePath(f));
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == "hicolor") QIcon::setThemeName(temaDeIcones());
    QIcon::setFallbackThemeName("hicolor");
    QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));

    QCommandLineParser cli;
    cli.setApplicationDescription(NOME_SISTEMA " Launcher");
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addOptions({{"janela", "Abre em janela em vez de tela cheia."},
                    {"gamescope", "Abre dentro do Gamescope, como no modo console."},
                    {"tamanho", "Tamanho da janela, ex.: 1280x720.", "LxA", "1600x900"},
                    {"dados", "Pasta onde a biblioteca é salva.", "pasta"},
                    {"idioma", "Idioma da interface (padrão: pt_BR).", "codigo", "pt_BR"}});
    cli.process(app);
    if (cli.isSet("gamescope") && !qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY"))
        return abrirNoGamescope(app, app.arguments());

    // Os textos do código são em português. Outros idiomas entram como arquivos .qm;
    // o instalador só precisará definir o idioma aqui.
    QTranslator trad;
    if (cli.value("idioma") != "pt_BR"
        && trad.load("cronos_" + cli.value("idioma"), "/usr/share/cronos-launcher/idiomas"))
        app.installTranslator(&trad);

    const QString dados = cli.isSet("dados")
        ? QDir(cli.value("dados")).absolutePath()
        : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/cronos";
    const QString estado = cli.isSet("dados")
        ? dados + "/estado"
        : qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/cronos";

    const QString cache = cli.isSet("dados") ? dados + "/cache"
        : QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/cronos";

    Sistema sistema;
    sistema.definirDados(dados);
    sistema.marcarAbertura(qEnvironmentVariable("XDG_RUNTIME_DIR"), "/proc/sys/kernel/random/boot_id");
    Arquivos arquivos;
    Rede rede;
    Imagens imagens(&rede, cache + "/imagens");
    Steam steam(QDir::homePath());
    Biblioteca biblioteca(dados, &steam);
    Executor executor(&steam, ambiente, dados, estado);
    Epic epic(&rede, executor.ambiente(), dados);
    Gog gog(&rede, executor.ambiente(), dados);
    Recomp recomp(QDir::homePath());
    recomp.definirRede(&rede, dados + "/recomplauncher.json");
    LojaRecomp lojaRecomp(&rede, &recomp, executor.ambiente(), dados);
    ContaSteam contaSteam(&rede, &steam, executor.ambiente(), dados);
    Downloads downloads(estado);
    Capas capas(&rede, &imagens, &biblioteca, dados);
    Vitrine vitrine(&rede, &biblioteca, &epic, &gog, &contaSteam, &lojaRecomp);
    Aplicativos aplicativos(&biblioteca, &executor, &steam, estado);
    Entrada entrada(executor.ambiente());
    Site site(executor.ambiente(), dados);
    Despedida despedida(&steam, &executor);
    Consumo consumo;
    Quadros quadros;
    Enxuto enxuto;
    QTimer::singleShot(8000, &enxuto, &Enxuto::limparSobras);
    Janelas janelas;
    Controle controle;
    app.installEventFilter(&controle);
    Ajustes ajustes(dados);
    Hardware hardware(qEnvironmentVariable("CRONOS_RAIZ_TESTE"));   // vazio fora dos testes
    Ajudante ajudante(estado, ambiente, qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    Temperatura temperatura(estado, qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    Atualizador atualizador(dados, QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    atualizador.definirRede(&rede);
    // Uma vez ao abrir e uma vez por dia, nunca durante um jogo.
    QTimer novaVersao;
    QObject::connect(&novaVersao, &QTimer::timeout, &atualizador, [&] { novaVersao.setInterval(executor.ativo() ? 10 * 60 * 1000 : 24 * 3600 * 1000); if (!executor.ativo()) atualizador.procurarNaInternet(); });
    novaVersao.start(12000);
    QObject::connect(&ajudante, &Ajudante::terminou, &temperatura, [&](const QString &op) { if (op == "temperatura") temperatura.atualizar(); });
    Overclock overclock(&hardware, estado, qEnvironmentVariable("CRONOS_RAIZ_TESTE"), ajudante.pronto());
    Unidades unidades(estado, qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    Memoria memoria(qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    Processador processador(estado, qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    Armazenamento armazenamento(QDir::homePath(), estado);
    Som som;
    Efeitos efeitos;
    app.installEventFilter(&efeitos);
    RedeLocal redeLocal;
    Bluetooth bluetooth;
    Energia energia;
    Terminal terminal(executor.ambiente());

    // ---- Preferências ----
    // Aos jogos que a Steam abre, os mesmos ajustes chegam pelas opções de inicialização deles.
    OpcoesSteam opcoesSteam(&steam, dados);
    struct AntesDaSteam : Executor::Loja {
        OpcoesSteam &o;
        explicit AntesDaSteam(OpcoesSteam &x) : o(x) {}
        Executor::Comando montarJogo(const QVariantMap &, const Executor &) override { return {}; }
        void preparar(const QVariantMap &i, const Executor &, Texto t, Pronto p) override { o.preparar(i["appid"].toUInt(), t, [p] { p({}); }); }
        void cancelarPreparo() override { o.cancelar(); }
    } antesDaSteam(opcoesSteam);
    executor.definirAntesDaSteam(&antesDaSteam);
    opcoesSteam.definirFechar([&] { executor.fecharSteam(); });
    opcoesSteam.definirLivre([&] { steam.atualizar(); return !steam.baixandoAgora() && Processos::jogosSteam().isEmpty(); });
    executor.definirMelhorias([&] {
        return Executor::Melhorias{ajustes.valor("gamemode", true).toBool(), ajustes.valor("mangohud", "").toString()};
    });
    Ampliador ampliador(dados);
    auto preferir = [&] {
        controle.definirTrocarAB(ajustes.valor("trocarAB", false).toBool());
        downloads.definirPausaNoJogo(ajustes.valor("pausarDownloads", true).toBool());
        for (Loja *l : {static_cast<Loja *>(&epic), static_cast<Loja *>(&gog)}) l->definirSaves(ajustes.valor("saves", true).toBool());
        efeitos.definirTema(ajustes.valor("sonsDoTema", true).toBool() ? ajustes.valor("tema", "").toString() : QString());
        efeitos.definir(ajustes.valor("sons", true).toBool(), ajustes.valor("volumeSons", 40).toInt());
        janelas.ajustarImagem("fps", ajustes.valor("fps", 0).toInt());
        janelas.ajustarImagem("filtro", ajustes.valor("filtro", 0).toInt());
        janelas.ajustarImagem("nitidez", ajustes.valor("nitidez", 5).toInt());
    };
    preferir();
    QObject::connect(&ajustes, &Ajustes::mudou, &app, preferir);

    auto ajustarSteam = [&] { opcoesSteam.ajustar(OpcoesSteam::linhas(ajustes.valor("gamemode", true).toBool(), ajustes.valor("mangohud", "").toString())); };
    ajustarSteam();
    QObject::connect(&ajustes, &Ajustes::mudou, &opcoesSteam, ajustarSteam);
    // Com a Steam fechada, os jogos já ficam prontos: assim ela quase nunca precisa ser reiniciada para isso.
    auto prontos = [&] { if (!steam.aberta() && !executor.ativo()) opcoesSteam.escrever(); };
    QTimer::singleShot(3000, &opcoesSteam, prontos);
    QObject::connect(&steam, &Steam::abertaMudou, &opcoesSteam, [&, prontos] { QTimer::singleShot(4000, &opcoesSteam, prontos); });
    QObject::connect(&steam, &Steam::mudou, &opcoesSteam, prontos);

    // ---- Memória da Steam ----
    SteamLeve steamLeve(estado, qEnvironmentVariable("CRONOS_RAIZ_TESTE_STEAM"));
    auto olharSteam = [&] { steamLeve.situacao(steam.aberta() ? steam.pid() : 0, executor.ativo() || app.applicationState() == Qt::ApplicationActive); };
    QObject::connect(&steam, &Steam::abertaMudou, &steamLeve, olharSteam);
    QObject::connect(&executor, &Executor::mudou, &steamLeve, olharSteam);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &steamLeve, olharSteam);
    olharSteam();

    // ---- Durante o jogo ----
    Otimizacao otimizacao(estado, qEnvironmentVariable("CRONOS_RAIZ_TESTE"));
    otimizacao.definirManter([&] {
        QList<qint64> l;
        for (const QVariant &p : executor.pids()) l << p.toLongLong();
        QStringList classes;
        for (const QVariant &v : ajustes.valor("manterNoJogo").toList()) {
            for (const QVariant &p : aplicativos.pids(v.toMap()["id"].toString())) l << p.toLongLong();
            classes << v.toMap()["classes"].toStringList();
        }
        return l + janelas.donosDe(classes);
    });
    auto otimizar = [&] { otimizacao.definirLigada(ajustes.valor("otimizar", true).toBool()); };
    otimizar();
    QObject::connect(&ajustes, &Ajustes::mudou, &otimizacao, otimizar);

    // ---- Proton ----
    Protons protons(&rede, cache, [&] { return steam.raiz(); }, [&] { return steam.bibliotecas(); });
    protons.definirSteam([&] { steam.verificarAberta(); return steam.aberta(); }, [&](const QString &u) { executor.abrirSteam(u); });
    auto padraoDoProton = [&] { Proton::definirPadrao(ajustes.valor("protonPadrao").toString()); };
    padraoDoProton();
    QObject::connect(&ajustes, &Ajustes::trocou, &protons, [&, padraoDoProton](const QString &k) { if (k == "protonPadrao") { padraoDoProton(); protons.atualizar(); } });
    protons.atualizar();
    auto pausarProton = [&] { protons.pausar(executor.ativo() && ajustes.valor("pausarDownloads", true).toBool()); };
    QObject::connect(&executor, &Executor::mudou, &protons, pausarProton);

    // ---- FSR 4 ----
    auto localDe = [&](const QVariantMap &i) {
        LocalDoJogo l;
        const QString id = i["id"].toString();
        l.nome = i["nomeOriginal"].toString();
        l.nativo = i["execucao"] == "nativo";
        if (const quint32 app = i["appid"].toUInt()) {
            l.appid = app;
            for (const JogoSteam &j : steam.jogos()) if (j.appid == app) l.pasta = j.pasta;
            // .../steamapps/common/Jogo -> .../steamapps/compatdata/<número>
            if (!l.pasta.isEmpty()) l.windows = QFileInfo(QFileInfo(l.pasta).path()).path() + "/compatdata/" + QString::number(app);
        } else {
            l.pasta = i["loja"].toMap()["pasta"].toString();
            if (l.pasta.isEmpty() && i["origem"] == "executavel" && !i["arquivo"].toString().isEmpty()) {
                l.pasta = QFileInfo(i["arquivo"].toString()).path();
                // O programa da Unreal fica em Projeto/Binaries/Win64: a pasta do jogo é a de cima.
                if (l.pasta.contains("/Binaries/")) l.pasta = QFileInfo(l.pasta.section("/Binaries/", 0, 0)).path();
            }
            l.windows = executor.pastaWindows(id);
        }
        return l;
    };
    ampliador.definirPlaca([&] { return hardware.gpu()["nome"].toString(); });
    ampliador.definirJogos([&] {
        QList<Ampliador::Local> r;
        for (const QVariant &v : biblioteca.jogos("todos", {})) {
            const QVariantMap i = v.toMap();
            if (i["execucao"] == "nativo" || i["origem"] == "recomp") continue;
            const LocalDoJogo l = localDe(i);
            r << Ampliador::Local{i["id"].toString(), i["nome"].toString(), l.pasta, l.windows};
        }
        return r;
    });
    // ---- EasyAntiCheat ----
    AntiCheat antiCheat(&rede, dados, [&] { return steam.bibliotecas(); });
    antiCheat.definirJogos([&] {
        QList<Ampliador::Local> r;
        for (const QVariant &v : biblioteca.jogos("todos", {})) {
            const QVariantMap i = v.toMap();
            if (i["execucao"] != "nativo" && i["origem"] != "recomp") r << Ampliador::Local{i["id"].toString(), i["nome"].toString(), localDe(i).pasta, {}};
        }
        return r;
    });
    QObject::connect(&executor, &Executor::mudou, &antiCheat, [&] { antiCheat.pausar(executor.ativo()); });
    QTimer::singleShot(60000, &antiCheat, [&] { if (!executor.ativo()) antiCheat.procurar(); });
    // Jogo novo na biblioteca: confere antes de a pessoa abrir.
    QTimer jogoNovo;
    jogoNovo.setSingleShot(true);
    jogoNovo.setInterval(8000);
    QObject::connect(&jogoNovo, &QTimer::timeout, &antiCheat, [&] { if (!executor.ativo()) antiCheat.procurar(); });
    QObject::connect(&biblioteca, &Biblioteca::mudou, &jogoNovo, [&] { if (!jogoNovo.isActive()) jogoNovo.start(); });
    executor.definirExtras([&](const QVariantMap &i) {
        QList<QPair<QString, QString>> l;
        const QString id = i["id"].toString();
        if (i["origem"] == "steam") return l;       // os da Steam recebem o ambiente dela
        if (i["execucao"] != "nativo" && i["origem"] != "recomp") if (const QString e = antiCheat.runtime(); !e.isEmpty()) l << qMakePair(QString("PROTON_EAC_RUNTIME"), e);
        QStringList dlls;
        if (const QString d = ampliador.dll(id); !d.isEmpty()) dlls << d + "=n,b";
        if (i["execucao"] == "proton") if (const QString d = VisualC::preferencia(localDe(i).windows); !d.isEmpty()) dlls << d;
        if (!dlls.isEmpty()) l << qMakePair(QString("WINEDLLOVERRIDES"), dlls.join(';'));
        return l;
    });
    QObject::connect(&executor, &Executor::mudou, &janelas, [&, antes = false]() mutable {
        if (std::exchange(antes, executor.ativo()) == executor.ativo()) return;
        if (executor.ativo()) ampliador.antesDeAbrir(executor.atualId());
    });

    // ---- O que as versões antigas mudaram nos jogos ----
    if (!ajustes.valor("semRecomendadas", false).toBool()) {
        Volta::limpar(dados, QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
        ajustes.definir("semRecomendadas", true);
    }
    // Com um jogo de Windows aberto, o registro dele seria regravado ao fechar: espera acabar.
    auto voltar = [&] { if (!executor.ativo() && !Processos::rodando("wineserver")) Volta::desfazer(dados, [&](const QString &id) { return localDe(biblioteca.item(id)); }); };
    voltar();
    QObject::connect(&executor, &Executor::terminou, &app, [&, voltar] { QTimer::singleShot(8000, &app, voltar); });

    // ---- Resolução de saída ----
    Telas telas(executor.ambiente(), janelas.gamescope(), QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    telas.definirSaida([&] { const auto j = app.topLevelWindows(); return j.isEmpty() || !j.first()->screen() ? QString() : j.first()->screen()->name(); });

    // ---- Visual C++ ----
    VisualC visualC(cache, dados, executor.ambiente());
    visualC.definirLocal([&](const QString &id) {
        const QVariantMap i = biblioteca.item(id);
        if (i["execucao"] != "proton" || i["appid"].toUInt()) return VisualC::Local{};      // a Steam instala os dos jogos dela
        const LocalDoJogo l = localDe(i);
        return VisualC::Local{i["nome"].toString(), l.pasta, i["origem"] == "executavel" ? i["arquivo"].toString() : QString(), l.windows};
    });
    visualC.definirProton([&](const QString &id) {
        const Executor::Comando c = executor.proton(id, biblioteca.item(id)["versaoProton"].toString());
        return VisualC::Comando{c.partes, c.ambiente, c.prefixo, c.erro};
    });

    // Deixa o Visual C++ mais usado pronto, quando não há jogo aberto. Se não der, tudo bem: na hora ele é baixado.
    QTimer::singleShot(45000, &visualC, [&] { if (!executor.ativo()) visualC.adiantar(); });
    QObject::connect(&executor, &Executor::mudou, &visualC, [&] { if (executor.ativo() && !visualC.instalando()) visualC.cancelar(); });

    // ---- BC-250 e serviço de ajustes ----
    // O que o serviço guardou é a referência: cada parte compara com o que está valendo e diz se algo voltou atrás.
    auto repassar = [&] {
        const QVariantMap s = ajudante.salvos();
        processador.definirSalvo(s["cpu"].toMap());
        int doKernel = 0;
        for (const QVariant &x : s["cusKernel"].toList()) doKernel += 2 * int(qPopulationCount(quint32(x.toInt())));
        unidades.definirSalvas(s["cus"].toInt(), doKernel);
        overclock.definirSalvo(ajudante.pronto(), s["gpu"].toMap(), s["tensao"].toMap());
    };
    repassar();
    QObject::connect(&ajudante, &Ajudante::mudou, &app, repassar);
    QObject::connect(&ajudante, &Ajudante::terminou, &app, [&](const QString &op) {
        if (op.startsWith("cpu")) processador.atualizar();
        else if (op.startsWith("cu")) unidades.atualizar();
        else if (op == "swap") memoria.atualizar();
        else overclock.atualizar();
    });
    // Ajuste em experiência: já está valendo, então as páginas mostram os valores novos.
    QObject::connect(&ajudante, &Ajudante::perguntou, &app, [&] { processador.atualizar(); unidades.atualizar(); overclock.atualizar(); });
    // O perfil da GPU, depois de confirmado na tela, passa a valer também ao ligar o PC.
    QVariantMap gpuNaFila;
    auto guardarGpu = [&](const QVariantMap &g) {
        if (!ajudante.pronto()) return;
        if (ajudante.ocupado()) { gpuNaFila = g; return; }       // outro ajuste em andamento: logo depois dele
        QVariantMap p = g;
        p["op"] = "gpu-perfil";
        ajudante.pedir(p, QObject::tr("Salvando o clock da GPU"), true);
    };
    QObject::connect(&overclock, &Overclock::confirmou, &app, guardarGpu);
    QObject::connect(&ajudante, &Ajudante::terminou, &app, [&] { if (const QVariantMap g = std::exchange(gpuNaFila, {}); !g.isEmpty()) guardarGpu(g); });
    QObject::connect(&ajudante, &Ajudante::instalou, &app, [&](bool ok) {
        if (ok && overclock.estado() == "pronto" && overclock.perfil() != "padrao" && ajudante.salvos()["gpu"].toMap().isEmpty())
            guardarGpu({{"perfil", overclock.perfil()}, {"min", overclock.minimo()}, {"max", overclock.maximo()}, {"temp", overclock.limiteTemp()}});
    });
    QTimer::singleShot(1500, &overclock, [&] { overclock.iniciar(); });
    QObject::connect(&energia, &Energia::saindo, &overclock, &Overclock::encerrarLimpo);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &overclock, &Overclock::encerrarLimpo);
    // Desligar o PC ou sair da sessão manda SIGTERM: é um fim normal, e não uma queda.
    static int sinais[2];
    int pedido = 0;
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sinais) == 0) {
        auto *n = new QSocketNotifier(sinais[1], QSocketNotifier::Read, &app);
        QObject::connect(n, &QSocketNotifier::activated, &app, [&] { char c = 0; if (::read(sinais[1], &c, 1) == 1) pedido = c; app.quit(); });
        for (int s : {SIGTERM, SIGINT, SIGHUP}) ::signal(s, [](int x) { const char c = char(x); if (::write(sinais[0], &c, 1) != 1) {} });
    }

    // O tempo de jogo é salvo aqui, e não na interface, que pode estar descarregada.
    QObject::connect(&executor, &Executor::mudou, &biblioteca, [&, ultimo = QString()]() mutable {
        const QString id = executor.estado() == "rodando" ? executor.atualId() : executor.ativo() ? ultimo : QString();
        if (!id.isEmpty() && id != ultimo) biblioteca.registrarUso(id, executor.inicioMs(), 0);
        ultimo = id;
    });
    QObject::connect(&executor, &Executor::terminou, &biblioteca, [&](const QVariantMap &item, int s) {
        const QString id = item["id"].toString();
        if (s > 0) biblioteca.registrarUso(id, item["inicioMs"].toLongLong(), s);
        if (id.startsWith("steam-")) steam.atualizar();
    });
    // ---- Epic e GOG ----
    bool faltamCapas = false;
    biblioteca.definirLojas([&] {
        QList<Item> l = epic.instalados() + gog.instalados();
        for (Item i : recomp.itens()) {
            const QString c = i.capa, h = i.heroi;
            auto pronta = [&](const QString &u) { return u.isEmpty() || u.startsWith('/') ? u : imagens.pedir(u); };    // um arquivo é a capa que a pessoa escolheu lá
            i.capa = pronta(c);
            i.heroi = pronta(h);
            faltamCapas |= (i.capa.isEmpty() && !c.isEmpty()) || (i.heroi.isEmpty() && !h.isEmpty());
            l << i;
        }
        for (Item &i : l) {
            if (i.origem == "recomp") continue;
            i.capa = imagens.pedir(i.loja["capaUrl"].toString());
            i.heroi = imagens.pedir(i.loja["heroiUrl"].toString());
            faltamCapas |= i.capa.isEmpty() || i.heroi.isEmpty();
        }
        return l;
    });
    QObject::connect(&recomp, &Recomp::mudou, &biblioteca, [&] { biblioteca.alterado(); });
    QObject::connect(&imagens, &Imagens::mudou, &biblioteca, [&] { if (std::exchange(faltamCapas, false)) biblioteca.alterado(); });
    for (Loja *l : {static_cast<Loja *>(&epic), static_cast<Loja *>(&gog)}) {
        executor.definirLoja(l->id(), l);
        site.adicionarLoja(l);
        downloads.adicionarLoja(l);
        QObject::connect(l, &Loja::mudou, &biblioteca, [&biblioteca, l, vista = -1]() mutable {
            if (std::exchange(vista, l->revisao()) != l->revisao()) biblioteca.alterado();
        });
        QObject::connect(&executor, &Executor::terminou, l, [&executor, l](const QVariantMap &item, int s) {
            if (s > 0 && item["origem"].toString() == l->id() && !item["loja"].toMap().isEmpty()) l->depoisDeJogar(item, executor);
        });
        // A lista guardada aparece na hora; a internet é consultada depois que a tela já abriu.
        QTimer::singleShot(4000, l, [l] { l->atualizar(); });
    }
    QObject::connect(&executor, &Executor::mudou, &downloads, [&] { downloads.jogoAberto(executor.ativo()); });
    QTimer::singleShot(5000, &downloads, &Downloads::iniciar);

    QTimer::singleShot(6000, &lojaRecomp, [&] { lojaRecomp.atualizar(); });
    // Versões novas dos jogos: confere a cada 3 horas, nunca durante um jogo. Se ele demorou mais que isso, confere ao fechar.
    QElapsedTimer conferido;
    conferido.start();
    auto conferirJogos = [&] {
        if (executor.ativo() || conferido.elapsed() < 3 * 3600 * 1000) return;
        conferido.restart();
        for (Loja *l : {static_cast<Loja *>(&epic), static_cast<Loja *>(&gog), static_cast<Loja *>(&lojaRecomp)}) l->atualizar();
    };
    QTimer relogioJogos;
    QObject::connect(&relogioJogos, &QTimer::timeout, &app, conferirJogos);
    relogioJogos.start(10 * 60 * 1000);

    // ---- Steam ----
    QTimer::singleShot(4000, &contaSteam, [&] { contaSteam.atualizar(); });
    // Os downloads dela aparecem junto com os outros.
    downloads.definirExternos([&] {
        QVariantList l;
        for (const Steam::Baixa &b : steam.downloads()) {
            const QString id = QString::number(b.appid);
            l << QVariantMap{{"chave", "steam-" + id}, {"loja", "steam"}, {"id", id}, {"nome", b.nome}, {"tipo", b.novo ? "instalar" : "atualizar"}, {"estado", b.estado}, {"externo", true},
                             {"pct", b.pct}, {"velocidade", b.velocidade}, {"falta", b.falta}, {"tamanho", b.total}, {"erro", QString()}, {"capaUrl", contaSteam.jogo(id)["capaUrl"]}};
        }
        return l;
    });
    for (auto s : {&Steam::medidasMudaram, &Steam::baixandoMudou, &Steam::mudou, &Steam::abertaMudou}) QObject::connect(&steam, s, &downloads, &Downloads::externosMudaram);
    QObject::connect(&steam, &Steam::baixou, &downloads, [&](const QString &nome, bool novo) { emit downloads.terminou(nome, novo ? "instalar" : "atualizar", {}); });
    QObject::connect(&executor, &Executor::mudou, &efeitos, [&] { efeitos.definirJogo(executor.ativo()); });
    // Fechar a Steam depois do jogo: só se foi o launcher que a abriu, e só quando ela terminou de guardar os saves.
    QObject::connect(&executor, &Executor::terminou, &despedida, [&](const QVariantMap &item, int s) {
        if (s <= 0 || item["origem"] != "steam" || !executor.steamNossa() || !ajustes.valor("fecharSteam", false).toBool()) return;
        despedida.depoisDoJogo();
    });

    // ---- Armazenamento ----
    armazenamento.definirFontes([&] {
        Armazenamento::Fontes f;
        for (const JogoSteam &j : steam.jogos()) f.jogos << Armazenamento::Jogo{"steam-" + QString::number(j.appid), j.nome, j.pasta, "steam"};
        for (const Item &i : epic.instalados() + gog.instalados()) f.jogos << Armazenamento::Jogo{i.id, i.nome, i.loja["pasta"].toString(), i.origem};
        for (const QString &c : steam.bibliotecas()) {
            const QString apps = QFileInfo(c).path();
            f.steamapps << apps;
            f.proton << apps + "/compatdata";
            for (const QFileInfo &d : QDir(c).entryInfoList({"Proton*", "SteamLinuxRuntime*"}, QDir::Dirs | QDir::NoDotAndDotDot)) f.proton << d.filePath();
        }
        if (!steam.raiz().isEmpty()) f.proton << steam.raiz() + "/compatibilitytools.d";
        f.proton << dados + "/prefixos" << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/umu";
        f.imagens = cache + "/imagens";
        return f;
    });
    armazenamento.definirRegistro([&](const Armazenamento::Jogo &j, const QString &nova, std::function<void(const QString &)> pronto) {
        Loja *l = j.origem == "epic" ? static_cast<Loja *>(&epic) : &gog;
        l->mudarPasta(j.id.mid(j.origem.size() + 1), nova, pronto);
    });
    armazenamento.definirImpedimento([&](const QString &id) {
        if (executor.atualId() == id && executor.ativo()) return QObject::tr("Feche o jogo antes de mover.");
        if (!downloads.item(id.section('-', 0, 0), id.section('-', 1)).isEmpty()) return QObject::tr("Este jogo está na fila de downloads. Espere terminar.");
        return QString();
    });
    // ---- Desinstalar jogos adicionados pelo executável ----
    Desinstalador desinstalador;
    desinstalador.definirPedido([&](const QString &id) { const QVariantMap i = biblioteca.item(id); return Desinstalador::Pedido{id, i["nome"].toString(), i["arquivo"].toString(), i["argumentos"].toString()}; });
    desinstalador.definirImpedimento([&](const QString &id) { return executor.ativo() && executor.atualId() == id ? QObject::tr("O jogo está aberto. Feche antes.") : biblioteca.item(id).isEmpty() ? QObject::tr("O jogo não está mais na biblioteca.") : QString(); });
    desinstalador.definirLugar([&] {
        Desinstalador::Lugar l;
        l.casa = QDir::homePath();
        for (auto p : {QStandardPaths::DownloadLocation, QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation,
                       QStandardPaths::PublicShareLocation, QStandardPaths::TemplatesLocation}) l.comuns << QStandardPaths::writableLocation(p);
        QFile m("/proc/self/mountinfo");
        if (m.open(QIODevice::ReadOnly)) l.montagens = Desinstalador::montagensDe(m.readAll());
        l.proibidas << dados << estado << cache << QCoreApplication::applicationDirPath();
        if (!steam.raiz().isEmpty()) l.proibidas << steam.raiz();
        for (const QString &c : steam.bibliotecas()) l.proibidas << QFileInfo(c).path();
        for (const Item &i : epic.instalados() + gog.instalados()) l.proibidas << i.loja["pasta"].toString();
        l.proibidas.removeAll(QString());
        return l;
    });
    auto bloqueio = [&](const QString &id) { return armazenamento.movendo() == id ? QObject::tr("O jogo está mudando de disco. Espere terminar.") : QString(); };
    executor.definirBloqueio([&, bloqueio](const QString &id) { return ajudante.mudandoSistema() ? QObject::tr("O sistema está sendo atualizado. Espere terminar para jogar.") : ajudante.testando() ? QObject::tr("Há um teste de desempenho em andamento. Espere terminar para jogar.") : bloqueio(id); });
    downloads.definirBloqueio(bloqueio);
    QTimer espaco;
    auto conferirEspaco = [&] { if (ajustes.valor("limpezaAutomatica", false).toBool() && !executor.ativo()) armazenamento.conferir(ajustes.valor("limpezaGb", 50).toInt() * 1e9); };
    QObject::connect(&espaco, &QTimer::timeout, &armazenamento, conferirEspaco);
    QObject::connect(&downloads, &Downloads::terminou, &armazenamento, conferirEspaco);
    espaco.start(15 * 60 * 1000);

    // ---- Capas dos jogos adicionados ----
    QTimer capasDepois;
    QObject::connect(&capasDepois, &QTimer::timeout, &capas, [&] { capasDepois.setInterval(3600 * 1000); capas.completar(); });
    capasDepois.start(3000);
    QObject::connect(&biblioteca, &Biblioteca::salvou, &capas, &Capas::completar);

    // ---- Cursor: some com o controle, volta com o mouse ----
    Cursor cursor;
    app.installEventFilter(&cursor);
    QObject::connect(&controle, &Controle::usado, &cursor, &Cursor::esconder);
    QObject::connect(&controle, &Controle::exclusivoMudou, &cursor, [&, antes = false]() mutable {
        if (controle.mouse() == antes) return;
        antes = controle.mouse();
        cursor.definirMouse(antes);
        if (!antes && controle.conectado()) cursor.esconder();     // acabou de fechar um programa usado pelo controle
    });

    // ---- Controle como mouse ----
    QObject::connect(&controle, &Controle::moverMouse, &janelas, &Janelas::moverMouse);
    QObject::connect(&controle, &Controle::botaoMouse, &janelas, &Janelas::botaoMouse);
    QObject::connect(&controle, &Controle::teclaMouse, &janelas, [&](quint32 tecla) {
        // Login e sites: B fecha e LB volta a página. Vai direto ao programa da janela, sem depender do ponteiro nem do foco.
        const bool b = tecla == 0xff1b, lb = tecla == 0x1008ff26;
        if ((b || lb) && !entrada.loja().isEmpty()) { if (b) entrada.voltar(); }
        else if ((b || lb) && site.aberto()) site.mandar(b ? "voltar" : "anterior");
        else janelas.teclaFalsa(tecla);
    });
    // O teclado na tela do login e dos sites fica dentro da janela deles. Um clique do controle em um campo o abre; daí em diante
    // os botões vão para ele, até B fechar.
    auto naWeb = [&](const QByteArray &x) { if (!entrada.loja().isEmpty()) entrada.mandar(x); else if (site.aberto()) site.mandar(x); };
    QObject::connect(&controle, &Controle::botaoMouse, &janelas, [naWeb](int b, bool apertado) { if (b == 1 && !apertado) naWeb("clique"); });
    QObject::connect(&controle, &Controle::tecladoPedido, &janelas, [naWeb] { naWeb("teclado"); });
    QObject::connect(&controle, &Controle::acao, &janelas, [&, naWeb](int t) { if (controle.property("desviar").toBool()) naWeb("tecla " + QByteArray::number(t)); });

    QObject::connect(&executor, &Executor::jogoExterno, &biblioteca, [&](quint32 appid) {
        executor.adotar(biblioteca.item("steam-" + QString::number(appid)));
    });

    const char *uri = "CronOS.Nucleo";
    qmlRegisterSingletonInstance(uri, 1, 0, "Sistema", &sistema);
    qmlRegisterSingletonInstance(uri, 1, 0, "Arquivos", &arquivos);
    qmlRegisterSingletonInstance(uri, 1, 0, "Ajustes", &ajustes);
    qmlRegisterSingletonInstance(uri, 1, 0, "Hardware", &hardware);
    qmlRegisterSingletonInstance(uri, 1, 0, "Telas", &telas);
    qmlRegisterSingletonInstance(uri, 1, 0, "Ampliador", &ampliador);
    qmlRegisterSingletonInstance(uri, 1, 0, "AntiCheat", &antiCheat);
    qmlRegisterSingletonInstance(uri, 1, 0, "OpcoesSteam", &opcoesSteam);
    qmlRegisterSingletonInstance(uri, 1, 0, "SteamLeve", &steamLeve);
    qmlRegisterSingletonInstance(uri, 1, 0, "VisualC", &visualC);
    qmlRegisterSingletonInstance(uri, 1, 0, "Overclock", &overclock);
    qmlRegisterSingletonInstance(uri, 1, 0, "Ajudante", &ajudante);
    qmlRegisterSingletonInstance(uri, 1, 0, "Temperatura", &temperatura);
    qmlRegisterSingletonInstance(uri, 1, 0, "Atualizador", &atualizador);
    qmlRegisterSingletonInstance(uri, 1, 0, "Processador", &processador);
    qmlRegisterSingletonInstance(uri, 1, 0, "Armazenamento", &armazenamento);
    qmlRegisterSingletonInstance(uri, 1, 0, "Som", &som);
    qmlRegisterSingletonInstance(uri, 1, 0, "RedeLocal", &redeLocal);
    qmlRegisterSingletonInstance(uri, 1, 0, "Bluetooth", &bluetooth);
    qmlRegisterSingletonInstance(uri, 1, 0, "Energia", &energia);
    qmlRegisterSingletonInstance(uri, 1, 0, "Terminal", &terminal);
    qmlRegisterType<TelaTerminal>(uri, 1, 0, "TelaTerminal");
    qmlRegisterSingletonInstance(uri, 1, 0, "Biblioteca", &biblioteca);
    qmlRegisterSingletonInstance(uri, 1, 0, "Controle", &controle);
    qmlRegisterSingletonInstance(uri, 1, 0, "Executor", &executor);
    qmlRegisterSingletonInstance(uri, 1, 0, "Steam", &steam);
    qmlRegisterSingletonInstance(uri, 1, 0, "Janelas", &janelas);
    qmlRegisterSingletonInstance(uri, 1, 0, "Imagens", &imagens);
    qmlRegisterSingletonInstance(uri, 1, 0, "Capas", &capas);
    qmlRegisterSingletonInstance(uri, 1, 0, "Epic", &epic);
    qmlRegisterSingletonInstance(uri, 1, 0, "Gog", &gog);
    qmlRegisterSingletonInstance(uri, 1, 0, "ContaSteam", &contaSteam);
    qmlRegisterSingletonInstance(uri, 1, 0, "LojaRecomp", &lojaRecomp);
    qmlRegisterSingletonInstance(uri, 1, 0, "Efeitos", &efeitos);
    qmlRegisterSingletonInstance(uri, 1, 0, "Downloads", &downloads);
    qmlRegisterSingletonInstance(uri, 1, 0, "Vitrine", &vitrine);
    qmlRegisterSingletonInstance(uri, 1, 0, "Aplicativos", &aplicativos);
    qmlRegisterSingletonInstance(uri, 1, 0, "Entrada", &entrada);
    qmlRegisterSingletonInstance(uri, 1, 0, "Site", &site);
    qmlRegisterSingletonInstance(uri, 1, 0, "Unidades", &unidades);
    qmlRegisterSingletonInstance(uri, 1, 0, "Memoria", &memoria);
    qmlRegisterSingletonInstance(uri, 1, 0, "Otimizacao", &otimizacao);
    qmlRegisterSingletonInstance(uri, 1, 0, "Protons", &protons);
    qmlRegisterSingletonInstance(uri, 1, 0, "Recomp", &recomp);
    qmlRegisterSingletonInstance(uri, 1, 0, "Despedida", &despedida);
    qmlRegisterSingletonInstance(uri, 1, 0, "Consumo", &consumo);
    quadros.definirDisponivel(janelas.gamescope());
    qmlRegisterSingletonInstance(uri, 1, 0, "Quadros", &quadros);
    qmlRegisterSingletonInstance(uri, 1, 0, "Enxuto", &enxuto);
    qmlRegisterSingletonInstance(uri, 1, 0, "Desinstalador", &desinstalador);

    QQmlApplicationEngine motor;
    motor.addImageProvider("glifo", new ProvedorGlifos);
    motor.addImageProvider("icone", new ProvedorIcones);
    motor.addImageProvider("arte", new ProvedorArte);

    const QStringList t = cli.value("tamanho").split('x');
    motor.setInitialProperties({{"emJanela", cli.isSet("janela")},
                                {"larguraInicial", t.value(0).toInt() > 0 ? t.value(0).toInt() : 1600},
                                {"alturaInicial", t.value(1).toInt() > 0 ? t.value(1).toInt() : 900}});
    motor.load(QUrl("qrc:/qt/qml/CronOS/Main.qml"));
    if (motor.rootObjects().isEmpty()) return 1;
    janelas.definirPrincipal(qobject_cast<QQuickWindow *>(motor.rootObjects().first()));
    executor.retomar();
    const int fim = app.exec();
    return pedido ? 128 + pedido : fim;
}
