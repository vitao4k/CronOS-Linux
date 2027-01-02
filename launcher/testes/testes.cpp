#include "ampliador.h"
#include "anticheat.h"
#include "kwin.h"
#include "lojarecomp.h"
#include "teclas.h"
#include "aplicativos.h"
#include "armazenamento.h"
#include "arquivos.h"
#include "arte.h"
#include "atalhos.h"
#include "biblioteca.h"
#include "capas.h"
#include "controle.h"
#include "atualizador.h"
#include "cursor.h"
#include "temperatura.h"
#include "fundos.h"
#include "downloads.h"
#include "epic.h"
#include "executor.h"
#include "glifos.h"
#include "ajudante.h"
#include "opcoessteam.h"
#include "steamleve.h"
#include "vdf.h"
#include "telas.h"
#include "visualc.h"
#include "volta.h"
#include "ajustes.h"
#include "conexoes.h"
#include "consumo.h"
#include "quadros.h"
#include "janelas.h"
#include "desinstalador.h"
#include "enxuto.h"
#include <sys/ipc.h>
#include <sys/msg.h>
#include "despedida.h"
#include "site.h"
#include "contasteam.h"
#include "efeitos.h"
#include "memoria.h"
#include "otimizacao.h"
#include "protons.h"
#include "nvidia.h"
#include "recomp.h"
#include "unidades.h"
#include "hardware.h"
#include "overclock.h"
#include "processador.h"
#include "som.h"
#include "terminal.h"
#include "gog.h"
#include "instalar.h"
#include "processos.h"
#include "proton.h"
#include "rede.h"
#include "segredos.h"
#include "steam.h"
#include "vdf.h"
#include "vitrine.h"
#include <QDir>
#include <QKeyEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QTest>
#include <QWindow>
#include <QtEndian>
#include <SDL.h>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

class Testes : public QObject {
    Q_OBJECT
    static void criar(const QString &arq, const QByteArray &dados)
    {
        QDir().mkpath(QFileInfo(arq).path());
        QFile f(arq);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(dados);
    }

    // JSON com aspas simples: o moc não lê textos crus (R"...") neste arquivo. ` vira aspas simples.
    static QByteArray js(const char *t) { return QByteArray(t).replace('\'', '"').replace('`', '\''); }

private slots:
    void salvaERecarrega()
    {
        QTemporaryDir d;
        QString id;
        {
            Biblioteca b(d.path());
            QCOMPARE(b.recentes(99).size(), 0);
            id = b.salvar({{"categoria", "jogo"}, {"nome", "  Ação   Total "}, {"arquivo", "/x/jogo.exe"}, {"argumentos", "-a \"meu perfil\" $(rm)"}, {"execucao", "proton"}});
            QVERIFY(!id.isEmpty());
            QVERIFY(b.alternarFavorito(id));
        }
        Biblioteca b(d.path());
        QCOMPARE(b.item(id)["nome"].toString(), "Ação Total");
        QCOMPARE(b.recentes(1)[0].toMap()["id"].toString(), id);
        QCOMPARE(b.jogos("favoritos", "").size(), 1);
        QCOMPARE(b.jogos("todos", "acao").size(), 1);       // busca sem acento
        QCOMPARE(b.recentes(99).size(), 1);
        QVERIFY(b.registrarUso(id, 5000, 90) && b.registrarUso(id, 9000, 30));
        QCOMPARE(b.item(id)["segundos"].toInt(), 120);
        // Editar mantém o mesmo item e o favorito
        QCOMPARE(b.salvar({{"id", id}, {"nome", "Outro"}, {"arquivo", "/x/jogo.exe"}, {"execucao", "nativo"}}), id);
        QVERIFY(b.item(id)["favorito"].toBool());
        QVERIFY(b.remover(id));
        QCOMPARE(b.recentes(99).size(), 0);
        QVERIFY(b.salvar({{"nome", "   "}}).isEmpty());
        // Uma biblioteca das primeiras versões, com os jogos de exemplo: eles somem, e os da pessoa ficam.
        QTemporaryDir v;
        QFile f(v.path() + "/biblioteca.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"versao":1,"exemplos":"sim","itens":[{"id":"exemplo-nebula","nome":"Nebula Drift","exemplo":true},{"id":"meu","nome":"Meu","exemplo":false,"arquivo":"/x"}]})");
        f.close();
        Biblioteca w(v.path());
        QCOMPARE(w.recentes(99).size(), 1);
        QVERIFY(w.alternarFavorito("meu") && f.open(QIODevice::ReadOnly) && !f.readAll().contains("Nebula"));
    }

    void bibliotecaDanificadaGuardaCopia()
    {
        QTemporaryDir d;
        criar(d.path() + "/biblioteca.json", "{ quebrado");
        Biblioteca b(d.path());
        QVERIFY(!b.erro().isEmpty());
        QCOMPARE(QDir(d.path()).entryList({"*.corrompido-*"}).size(), 1);
    }

    void identificaExecutaveis()
    {
        QTemporaryDir d;
        const QString p = d.path();
        criar(p + "/Super Jogo/Binaries/Win64/Super-Win64-Shipping.exe", "MZ");
        criar(p + "/Pixel_Quest-1.2-x86_64.AppImage", "\x7f" "ELF....");
        criar(p + "/programa", "\x7f" "ELF....");
        criar(p + "/libx.so.1", "\x7f" "ELF....");
        criar(p + "/nota.txt", "oi");
        Arquivos a;
        auto r = a.analisar(p + "/Super Jogo/Binaries/Win64/Super-Win64-Shipping.exe");
        QCOMPARE(r["execucao"].toString(), "proton");
        QCOMPARE(r["nome"].toString(), "Super Jogo");
        r = a.analisar(p + "/Pixel_Quest-1.2-x86_64.AppImage");
        QCOMPARE(r["execucao"].toString(), "nativo");
        QVERIFY(r["semPermissao"].toBool());
        QVERIFY(a.permitirExecucao(p + "/Pixel_Quest-1.2-x86_64.AppImage"));
        QVERIFY(!a.analisar(p + "/Pixel_Quest-1.2-x86_64.AppImage")["semPermissao"].toBool());
        QVERIFY(r["nome"].toString().startsWith("Pixel Quest"));
        QVERIFY(!a.analisar(p + "/nota.txt")["valido"].toBool());
        QVERIFY(!a.analisar(p)["valido"].toBool());
        QVERIFY(!a.analisar("")["valido"].toBool());
        QCOMPARE(a.listar(p, "executavel", false).size(), 3);  // pasta, AppImage e programa
        QCOMPARE(a.listar(p, "executavel", true).size(), 5);
    }

    void capaInvalidaUsaArteAutomatica()
    {
        ProvedorArte p;
        QSize t;
        const QString id = "capa/" + Arte::codificar("", "Jogo", "/nao/existe.png") + "/60";
        const QImage i = p.requestImage(id, &t, {100, 150});
        QCOMPARE(i.size(), QSize(100, 150));
        QCOMPARE(qAlpha(i.pixel(0, 0)), 0);       // canto arredondado
        QCOMPARE(qAlpha(i.pixel(50, 75)), 255);
    }

    void leVdf()
    {
        const auto m = Vdf::analisar(
            "\"AppState\" // comentario\n"
            "{\n"
            "    \"appid\" \"220\"  \"Name\"\t\"Meia \\\"Vida\\\" 2\"\n"
            "    \"UserConfig\" { \"language\" \"brazilian\" \"BetaKey\" \"\" }\n"
            "    \"cond\" \"x\" [$WIN32]\n"
            "}\n");
        const auto a = m["appstate"].toMap();
        QCOMPARE(a["appid"].toString(), "220");
        QCOMPARE(a["name"].toString(), "Meia \"Vida\" 2");
        QCOMPARE(a["userconfig"].toMap()["language"].toString(), "brazilian");
        // Arquivos quebrados não podem travar nem derrubar o launcher
        for (const QByteArray &t : {QByteArray("\"a\" {"), QByteArray("\"a"), QByteArray("}}}{{{"), QByteArray("\"a\" \"b"), QByteArray(5000, '{'), QByteArray()})
            Vdf::analisar(t);
        QByteArray fundo;
        for (int i = 0; i < 5000; ++i) fundo += "\"a\" {";
        Vdf::analisar(fundo);
    }

    void leBibliotecaDaSteam()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/.local/share/Steam", disco = d.path() + "/disco2";
        criar(r + "/steamapps/libraryfolders.vdf", ("\"libraryfolders\" { \"0\" { \"path\" \"" + r + "\" } \"1\" { \"path\" \"" + disco + "\" } \"2\" { \"path\" \"/nao/montado\" } }").toUtf8());
        auto jogo = [](const QString &base, int id, const char *nome, int estado) {
            criar(base + "/steamapps/appmanifest_" + QString::number(id) + ".acf",
                  QByteArray("\"AppState\" { \"appid\" \"") + QByteArray::number(id) + "\" \"name\" \"" + nome + "\" \"StateFlags\" \"" + QByteArray::number(estado) + "\" }");
        };
        jogo(r, 100, "Jogo Nativo", 4);
        jogo(disco, 200, "Jogo Windows", 6);        // instalado e com atualização pendente
        jogo(r, 300, "Baixando Ainda", 1026);
        jogo(r, 1493710, "Proton Experimental", 4);
        jogo(r, 1628350, "Steam Linux Runtime 3.0 (sniper)", 4);
        jogo(r, 400, "Proton Pulse", 4);            // é um jogo, apesar do nome
        QDir().mkpath(disco + "/steamapps/compatdata/200");
        criar(r + "/config/loginusers.vdf", "\"users\" { \"76561197960265999\" { \"MostRecent\" \"0\" } \"76561197960266728\" { \"MostRecent\" \"1\" } }");
        criar(r + "/userdata/1000/config/localconfig.vdf", "\"UserLocalConfigStore\" { \"Software\" { \"Valve\" { \"Steam\" { \"apps\" { \"200\" { \"LastPlayed\" \"1700000000\" \"Playtime\" \"125\" } } } } } }");
        criar(r + "/appcache/librarycache/100_library_600x900.jpg", "x");
        criar(r + "/appcache/librarycache/200/abcdef/library_600x900.jpg", "x");
        criar(r + "/appcache/librarycache/200/123456/library_hero.jpg", "x");
        criar(r + "/userdata/1000/config/grid/100p.png", "x");

        Steam s(d.path());
        QCOMPARE(s.jogos().size(), 3);
        QHash<quint32, JogoSteam> j;
        for (const auto &x : s.jogos()) j.insert(x.appid, x);
        QVERIFY(j.contains(400) && !j.contains(300));
        QVERIFY(!j[100].proton && j[200].proton);
        QCOMPARE(j[200].minutos, 125);
        QCOMPARE(j[200].ultimoUso, 1700000000000LL);
        QVERIFY(j[100].capa.endsWith("grid/100p.png"));       // arte personalizada vence
        QVERIFY(j[200].capa.endsWith("abcdef/library_600x900.jpg"));
        QVERIFY(j[200].heroi.endsWith("library_hero.jpg"));

        QTemporaryDir dados;
        {
            Biblioteca b(dados.path(), &s);
            QCOMPARE(b.recentes(99).size(), 3);
            QCOMPARE(b.recentes(1)[0].toMap()["id"].toString(), "steam-200");
            QVERIFY(b.alternarFavorito("steam-100"));
            QVERIFY(b.registrarUso("steam-100", 1900000000000LL, 60));
            QCOMPARE(b.item("steam-200")["segundos"].toInt(), 125 * 60);
        }
        Biblioteca b(dados.path(), &s);
        QCOMPARE(b.jogos("favoritos", "")[0].toMap()["id"].toString(), "steam-100");
        QCOMPARE(b.recentes(1)[0].toMap()["id"].toString(), "steam-100");
    }

    void escolheProton()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/steam", c = d.path() + "/common", s = d.path() + "/sistema";
        for (const QString &p : {r + "/compatibilitytools.d/GE-Proton10-9", r + "/compatibilitytools.d/GE-Proton10-28", c + "/Proton - Experimental", c + "/Proton 9.0", s + "/proton-cachyos-slr"}) {
            criar(p + "/proton", "#!");
            criar(p + "/toolmanifest.vdf", "");
        }
        criar(r + "/compatibilitytools.d/Boxtron/toolmanifest.vdf", "");  // não é Proton
        criar(s + "/proton-cachyos-slr/compatibilitytool.vdf", "\"compatibilitytools\" { \"compat_tools\" { \"proton-cachyos-slr\" { \"display_name\" \"Proton CachyOS\" } } }");
        auto v = Proton::versoes({r}, {c}, {s});
        QCOMPARE(v.size(), 5);
        QCOMPARE(v[0].nome, "Proton CachyOS");
        QCOMPARE(v[1].id, "GE-Proton10-28");
        QCOMPARE(v[3].id, "Proton - Experimental");
        QCOMPARE(Proton::escolher(v, "Proton 9.0").id, "Proton 9.0");
        QCOMPARE(Proton::escolher(v, "removido").id, "proton-cachyos-slr");  // versão apagada: usa a automática
        QVERIFY(Proton::escolher({}, "x").caminho.isEmpty());
    }

    void separaOpcoesDeInicializacao()
    {
        QList<QPair<QString, QString>> amb;
        QStringList antes, depois;
        Executor::separarOpcoes("-windowed \"meu perfil\" $(rm)", amb, antes, depois);
        QCOMPARE(depois, QStringList({"-windowed", "meu perfil", "$(rm)"}));  // nunca passa por um shell
        QVERIFY(amb.isEmpty() && antes.isEmpty());
        depois.clear();
        Executor::separarOpcoes("RADV_DEBUG=nocompute DXVK_CONFIG=\"a = 1; b = 2\" mangohud --x=1 %command% -dx11", amb, antes, depois);
        QCOMPARE(amb.size(), 2);
        QCOMPARE(amb[1].second, "a = 1; b = 2");
        QCOMPARE(antes, QStringList({"mangohud", "--x=1"}));
        QCOMPARE(depois, QStringList({"-dx11"}));
    }

    void leAtalhos()
    {
        QTemporaryDir d;
        criar(d.path() + "/a.desktop", "[Desktop Entry]\nName=A\nExec=/bin/sh -c \"um dois\" %U\nIcon=icone\n[Desktop Action x]\nExec=/bin/false\n");
        criar(d.path() + "/b.desktop", "[Desktop Entry]\nExec=/opt/removido/app\n");
        const auto a = Atalhos::achar({"b", "a"}, {}, {d.path()});
        QCOMPARE(a.comando, QStringList({"/bin/sh", "-c", "um dois"}));
        QCOMPARE(a.icone, "icone");
        QVERIFY(!Atalhos::achar({"b"}, {}, {d.path()}).valido());
        QVERIFY(Atalhos::achar({"nada"}, {"sh"}, {d.path()}).valido());
    }

    void abreAcompanhaEFecha()
    {
        QTemporaryDir d;
        Steam s(d.path());
        QProcessEnvironment amb = QProcessEnvironment::systemEnvironment();
        amb.insert("APPDIR", "/x");
        Executor e(&s, amb, d.path() + "/dados", d.path() + "/estado");
        QSignalSpy fim(&e, &Executor::terminou);
        auto script = [&](const QString &nome, const QByteArray &corpo) {
            const QString a = d.path() + "/" + nome + ".sh";
            criar(a, "#!/bin/sh\n" + corpo);
            QFile::setPermissions(a, QFile::permissions(a) | QFile::ExeOwner);
            return QVariantMap{{"id", nome}, {"nome", nome}, {"arquivo", a}, {"execucao", "nativo"}, {"origem", "executavel"}};
        };

        // Termina sozinho, com ambiente limpo e na pasta certa
        auto j = script("normal", "echo \"$1|$TESTE|$APPDIR|$(basename \"$PWD\")\"; sleep 1\n");
        j["argumentos"] = "TESTE=\"a b\" %command% \"um dois\"";
        QCOMPARE(e.abrir(j), QString());
        QVERIFY(e.ativo());
        QVERIFY(!e.abrir(j).isEmpty());                          // um de cada vez
        QTRY_COMPARE_WITH_TIMEOUT(fim.size(), 1, 8000);
        QCOMPARE(fim[0][2].toString(), "");
        QVERIFY(fim[0][0].toMap()["inicioMs"].toLongLong() > 0);
        QVERIFY2(e.registro("normal").contains("um dois|a b||" + QFileInfo(d.path()).fileName()), qPrintable(e.registro("normal")));

        // Falha cedo
        fim.clear();
        QCOMPARE(e.abrir(script("quebrado", "echo faltou a libfoo >&2; exit 3\n")), QString());
        QTRY_COMPARE_WITH_TIMEOUT(fim.size(), 1, 8000);
        QCOMPARE(fim[0][2].toString(), "erro");
        QVERIFY(e.registro("quebrado").contains("libfoo"));

        // O processo principal sai, mas o jogo continua em outro processo
        fim.clear();
        QCOMPARE(e.abrir(script("solto", "(setsid sleep 3 &)\nexit 0\n")), QString());
        QTest::qWait(1800);
        QCOMPARE(e.estado(), "rodando");
        QTRY_COMPARE_WITH_TIMEOUT(fim.size(), 1, 9000);
        QCOMPARE(fim[0][2].toString(), "");

        // Ignora o pedido educado de fechar: é encerrado à força, com os filhos
        fim.clear();
        QCOMPARE(e.abrir(script("teimoso", "trap '' TERM\n(trap '' TERM; exec sleep 61.5) &\nsleep 61.5\nsleep 61.5\n")), QString());
        QTRY_COMPARE_WITH_TIMEOUT(e.estado(), "rodando", 5000);
        QTest::qWait(500);
        e.fechar();
        QCOMPARE(e.estado(), "fechando");
        QTRY_COMPARE_WITH_TIMEOUT(fim.size(), 1, 12000);
        QVERIFY(QProcess::execute("pgrep", {"-f", "sleep 61.5"}) != 0);

        // Erros antes de abrir
        QVERIFY(!e.abrir({{"id", "x"}, {"arquivo", "/nao/existe"}, {"execucao", "nativo"}}).isEmpty());
        QVERIFY(!e.ativo());
    }

    void retomaJogoDepoisDeReiniciar()
    {
        QTemporaryDir d;
        Steam s(d.path());
        const auto amb = QProcessEnvironment::systemEnvironment();
        criar(d.path() + "/j.sh", "#!/bin/sh\nsleep 62.5\n");
        QFile::setPermissions(d.path() + "/j.sh", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        {
            Executor e(&s, amb, d.path(), d.path() + "/estado");
            QCOMPARE(e.abrir({{"id", "j"}, {"nome", "J"}, {"arquivo", d.path() + "/j.sh"}, {"execucao", "nativo"}}), QString());
            QTRY_COMPARE_WITH_TIMEOUT(e.estado(), "rodando", 5000);
        }   // o launcher fechou: o jogo tem que continuar
        Executor e(&s, amb, d.path(), d.path() + "/estado");
        e.retomar();
        QCOMPARE(e.estado(), "rodando");
        QCOMPARE(e.atualId(), "j");
        QSignalSpy fim(&e, &Executor::terminou);
        e.fechar();
        QTRY_COMPARE_WITH_TIMEOUT(fim.size(), 1, 9000);
        Executor vazio(&s, amb, d.path(), d.path() + "/estado");
        vazio.retomar();
        QVERIFY(!vazio.ativo());
    }

    void montaComandoDoProton()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/.local/share/Steam";
        criar(r + "/compatibilitytools.d/GE-Proton10-28/proton", "#!/bin/sh\n");
        QFile::setPermissions(r + "/compatibilitytools.d/GE-Proton10-28/proton", QFile::ReadOwner | QFile::ExeOwner);
        criar(r + "/compatibilitytools.d/GE-Proton10-28/toolmanifest.vdf", "");
        QDir().mkpath(r + "/steamapps");
        criar(d.path() + "/bin/umu-run", "#!/bin/sh\n");
        QFile::setPermissions(d.path() + "/bin/umu-run", QFile::ReadOwner | QFile::ExeOwner);
        criar(d.path() + "/jogo/Jogo.exe", "MZ");
        Steam s(d.path());
        Executor e(&s, QProcessEnvironment::systemEnvironment(), d.path() + "/dados", d.path() + "/estado");
        const QVariantMap j{{"id", "w"}, {"arquivo", d.path() + "/jogo/Jogo.exe"}, {"execucao", "proton"}, {"argumentos", "-dx11"}};

        auto c = e.montar(j);  // sem umu: chama o Proton direto
        QVERIFY2(c.erro.isEmpty(), qPrintable(c.erro));
        QCOMPARE(c.partes, QStringList({r + "/compatibilitytools.d/GE-Proton10-28/proton", "waitforexitandrun", d.path() + "/jogo/Jogo.exe", "-dx11"}));

        const QByteArray caminho = qgetenv("PATH");
        qputenv("PATH", (d.path() + "/bin:").toUtf8() + caminho);
        c = e.montar(j);
        qputenv("PATH", caminho);
        QCOMPARE(c.partes, QStringList({d.path() + "/bin/umu-run", d.path() + "/jogo/Jogo.exe", "-dx11"}));
        const QHash<QString, QString> a(c.ambiente.begin(), c.ambiente.end());
        QCOMPARE(a["PROTONPATH"], r + "/compatibilitytools.d/GE-Proton10-28");
        QCOMPARE(a["WINEPREFIX"], d.path() + "/dados/prefixos/w");
        QCOMPARE(c.pasta, d.path() + "/jogo");
    }

    void reconheceJogoAbertoPelaSteam()
    {
        // Processo real com a mesma linha de comando que a Steam usa
        QProcess instalador, jogo;
        instalador.start("bash", {"-c", "exec -a reaper sleep 20 SteamLaunch 2>/dev/null; sleep 20", "SteamLaunch", "AppId=987654", "--", "iscriptevaluator.exe"});
        QVERIFY(instalador.waitForStarted());
        QTest::qWait(200);
        QCOMPARE(Processos::jogoSteam(987654), 0);
        jogo.start("bash", {"-c", "sleep 30 & sleep 30", "SteamLaunch", "AppId=987654", "--", "jogo", "AppId=1"});
        QVERIFY(jogo.waitForStarted());
        QTest::qWait(200);
        QCOMPARE(Processos::jogoSteam(987654), jogo.processId());
        QVERIFY(Processos::jogosSteam().contains(987654));
        QCOMPARE(Processos::jogoSteam(1), 0);
        const auto t = Processos::arvore(jogo.processId());
        QVERIFY(t.size() >= 2);
        Processos::sinal(t, SIGKILL);
        QVERIFY(jogo.waitForFinished());
        instalador.kill();
        instalador.waitForFinished();
    }

    void bateriaEReservaDoControle()
    {
        QTemporaryDir d;
        criar(d.path() + "/class/input/event7/device/device/power_supply/ps-controller/capacity", "63\n");
        QCOMPARE(Controle::bateriaDoSistema("/dev/input/event7", d.path()), 63);
        QCOMPARE(Controle::bateriaDoSistema("/dev/input/event8", d.path()), -1);
        QCOMPARE(Controle::reservar("/dev/null", true), 0);  // só mexe em /dev/input
    }

    void controleVirtual()
    {
        Controle c;
        SDL_VirtualJoystickDesc v{};
        v.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        v.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        v.naxes = SDL_CONTROLLER_AXIS_MAX;
        v.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        v.name = "Controle de teste";
        const int n = SDL_JoystickAttachVirtualEx(&v);
        QVERIFY2(n >= 0, SDL_GetError());
        QTRY_VERIFY(c.conectado());
        QSignalSpy s(&c, &Controle::acao);
        SDL_Joystick *j = SDL_JoystickOpen(n);

        auto botao = [&](int b, int ms) {
            SDL_JoystickSetVirtualButton(j, b, 1);
            QTest::qWait(ms);
            SDL_JoystickSetVirtualButton(j, b, 0);
            QTest::qWait(60);
        };
        botao(SDL_CONTROLLER_BUTTON_A, 60);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0][0].toInt(), int(Qt::Key_Select));
        s.clear();
        botao(SDL_CONTROLLER_BUTTON_A, 700);      // confirmar nunca repete
        QCOMPARE(s.size(), 1);
        s.clear();
        botao(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 800);  // direcional repete ao segurar
        QVERIFY(s.size() >= 3);
        QCOMPARE(s[0][0].toInt(), int(Qt::Key_Right));
        const int total = s.size();
        QTest::qWait(300);
        QCOMPARE(int(s.size()), total);           // e para ao soltar
        s.clear();
        SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_LEFTY, 9000);   // folga do analógico
        QTest::qWait(60);
        QCOMPARE(s.size(), 0);
        SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_LEFTY, 30000);
        QTest::qWait(60);
        SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_LEFTY, 0);
        QTest::qWait(60);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0][0].toInt(), int(Qt::Key_Down));
        // Botão central: toque, segurar, e Select+Start
        QSignalSpy g(&c, &Controle::guia);
        botao(SDL_CONTROLLER_BUTTON_GUIDE, 80);
        QTRY_COMPARE(g.size(), 1);   // a SDL segura este botão por pelo menos 250 ms
        QCOMPARE(g[0][0].toBool(), false);
        botao(SDL_CONTROLLER_BUTTON_GUIDE, 750);
        QCOMPARE(g.size(), 2);
        QCOMPARE(g[1][0].toBool(), true);
        botao(SDL_CONTROLLER_BUTTON_START, 750);   // sozinho não conta
        QCOMPARE(g.size(), 2);
        SDL_JoystickSetVirtualButton(j, SDL_CONTROLLER_BUTTON_BACK, 1);
        botao(SDL_CONTROLLER_BUTTON_START, 750);
        SDL_JoystickSetVirtualButton(j, SDL_CONTROLLER_BUTTON_BACK, 0);
        QTest::qWait(60);
        QCOMPARE(g.size(), 3);
        SDL_JoystickClose(j);
        SDL_JoystickDetachVirtual(n);
        QTRY_VERIFY(!c.conectado());
        QCOMPARE(c.estilo(), "teclado");
    }

    void segredosSoParaODono()
    {
        QTemporaryDir d;
        const QString a = d.path() + "/contas/loja/token.json";
        QVERIFY(Segredos::gravar(a, "abc"));
        const auto outros = QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther | QFile::ExeGroup | QFile::ExeOther;
        QVERIFY(!(QFile::permissions(a) & outros));
        QVERIFY(!(QFile::permissions(QFileInfo(a).path()) & outros));
        QCOMPARE(Segredos::ler(a), QByteArray("abc"));
        criar(d.path() + "/contas/loja/sub/solto.json", "x");
        QFile::setPermissions(d.path() + "/contas/loja/sub/solto.json", QFile::ReadOwner | QFile::ReadOther);
        Segredos::proteger(d.path() + "/contas/loja");
        QVERIFY(!(QFile::permissions(d.path() + "/contas/loja/sub/solto.json") & outros));
        Segredos::apagar(a);
        QVERIFY(!QFile::exists(a));

        const QString t = Segredos::ocultar("run -AUTH_PASSWORD=abc123 -x https://a/?code=ZZZ&b=1 {\"access_token\": \"tok-9\", \"nome\": \"Fulano\"} Authorization: Bearer qqq");
        for (const char *s : {"abc123", "ZZZ", "tok-9", "qqq"}) QVERIFY2(!t.contains(s), s);
        QVERIFY(t.contains("Fulano") && t.contains("b=1") && t.contains("-x"));
    }
    void redeRecusaSemCriptografia()
    {
        Rede r;
        int status = -1;
        r.obter(QUrl("http://exemplo.com/x"), this, [&](const Rede::Resposta &x) { status = x.status; });
        QTRY_COMPARE(status, 0);
        QCOMPARE(Imagens::extensao("\x89PNG...."), "png");
        QCOMPARE(Imagens::extensao("<html>"), "");
    }
    void nomesParecidos()
    {
        QCOMPARE(Capas::semelhanca("The Witcher® 3: Wild Hunt", "the witcher 3 wild hunt"), 1.0);
        QCOMPARE(Capas::semelhanca("Pokémon™", "pokemon"), 1.0);
        QVERIFY(Capas::semelhanca("Portal", "Portal 2") < 0.7);
        QVERIFY(Capas::semelhanca("Final Fantasy VII", "Final Fantasy X") < 0.7);
        QVERIFY(Capas::semelhanca("Hollow Knight", "Metal Slug") < 0.1);
        const QList<Capas::Achado> l{{"Portal 2", 620}, {"Portal", 400}, {"Portal Stories: Mel", 317400}};
        QCOMPARE(Capas::melhor(l, "portal", 0.7).id, 400);
        QCOMPARE(Capas::melhor(l, "PORTAL 2", 0.7).id, 620);
        QCOMPARE(Capas::melhor(l, "Outra Coisa", 0.7).id, 0);
    }
    void artesAutomaticas()
    {
        QTemporaryDir d;
        Biblioteca b(d.path());
        const QString id = b.salvar({{"categoria", "jogo"}, {"nome", "Meu Jogo"}, {"arquivo", "/bin/true"}, {"execucao", "nativo"}});
        const QString com = b.salvar({{"categoria", "jogo"}, {"nome", "Completo"}, {"arquivo", "/bin/true"}, {"capa", "/a.jpg"}, {"heroi", "/b.jpg"}});
        const QString semQuerer = b.salvar({{"categoria", "jogo"}, {"nome", "Sem Arte"}, {"arquivo", "/bin/true"}, {"semBusca", true}});
        Q_UNUSED(com) Q_UNUSED(semQuerer)
        QCOMPARE(b.semArte(), QStringList{id});
        b.definirArte(id, "Outro Nome", "/x.jpg", "/y.jpg", true);          // o nome mudou durante a busca
        QCOMPARE(b.item(id)["capa"].toString(), "");
        b.definirArte(id, "Meu Jogo", "", "/y.jpg", false);                 // caiu a internet no meio
        QCOMPARE(b.semArte(), QStringList{id});
        b.definirArte(id, "Meu Jogo", "/x.jpg", "/z.jpg", true);
        QCOMPARE(b.item(id)["capa"].toString(), "/x.jpg");
        QCOMPARE(b.item(id)["heroi"].toString(), "/y.jpg");                 // não troca o que já existe
        QVERIFY(b.semArte().isEmpty());
        Biblioteca de_novo(d.path());
        QCOMPARE(de_novo.item(id)["heroi"].toString(), "/y.jpg");
    }
    void aplicativosInstalados()
    {
        QTemporaryDir d;
        const QString a = d.path() + "/a", b = d.path() + "/b";
        criar(a + "/firefox.desktop", "[Desktop Entry]\nType=Application\nName=Firefox\nName[pt_BR]=Raposa\nName[pt]=Errado\nGenericName[pt_BR]=Navegador\nExec=sh %u\nCategories=Network;WebBrowser;\n[Desktop Action x]\nName=Nova janela\nExec=false\n");
        criar(b + "/firefox.desktop", "[Desktop Entry]\nType=Application\nName=Outro\nExec=sh\n");   // a primeira pasta vence
        criar(b + "/kde/x.desktop", "[Desktop Entry]\nType=Application\nName=Sub\nExec=sh\n");
        criar(b + "/oculto.desktop", "[Desktop Entry]\nType=Application\nName=O\nExec=sh\nNoDisplay=true\n");
        criar(b + "/gnome.desktop", "[Desktop Entry]\nType=Application\nName=G\nExec=sh\nOnlyShowIn=GNOME;\n");
        criar(b + "/sumiu.desktop", "[Desktop Entry]\nType=Application\nName=S\nExec=/nao/existe\n");
        criar(b + "/tente.desktop", "[Desktop Entry]\nType=Application\nName=T\nExec=sh\nTryExec=nao-existe-mesmo\n");
        criar(b + "/link.desktop", "[Desktop Entry]\nType=Link\nName=L\nExec=sh\n");
        const auto l = Atalhos::todos({a, b});
        QStringList ids;
        for (const auto &x : l) ids << x.id;
        ids.sort();
        QCOMPARE(ids, (QStringList{"firefox", "kde-x"}));
        const auto f = l[l[0].id == "firefox" ? 0 : 1];
        QCOMPARE(f.nome, "Raposa");
        QCOMPARE(f.descricao, "Navegador");
        QCOMPARE(f.comando, QStringList{"sh"});
    }
    void comandoDeInstalacao()
    {
        const QByteArray bazzite = "NAME=\"Bazzite\"\nID=bazzite\nID_LIKE=\"fedora\"\nVARIANT_ID=bazzite\n";
        QCOMPARE(Instalar::tipo(bazzite, true), Instalar::FedoraAtomico);
        QCOMPARE(Instalar::tipo("ID=fedora\n", false), Instalar::Fedora);
        QCOMPARE(Instalar::tipo("ID=cachyos\nID_LIKE=arch\n", false), Instalar::Arch);
        QCOMPARE(Instalar::tipo("ID=debian\n", false), Instalar::Outro);
        const QString t = Instalar::texto(Instalar::FedoraAtomico, "a", "b");
        QVERIFY(t.contains("rpm-ostree install b") && t.contains("reinicie"));
    }
    void codigosDeLogin()
    {
        QTemporaryDir d;
        Rede r;
        const QProcessEnvironment e;
        Epic ep(&r, e, d.path());
        Gog g(&r, e, d.path());
        const QString c = QString("a1b2").repeated(8);
        QCOMPARE(ep.codigoDe(QUrl("https://localhost/launcher/authorized?code=" + c)), c);
        QCOMPARE(ep.codigoDe(QUrl("https://golpe.com/launcher/authorized?code=" + c)), "");
        QCOMPARE(ep.codigoDe(QUrl("http://localhost/launcher/authorized?code=" + c)), "");
        QCOMPARE(ep.codigoDe(QUrl("https://localhost/x?code=--delete")), "");
        QCOMPARE(g.codigoDe(QUrl("https://embed.gog.com/on_login_success?origin=client&code=" + c)), c);
        QCOMPARE(g.codigoDe(QUrl("https://embed.gog.com.golpe.com/on_login_success?code=" + c)), "");
        QVERIFY(!ep.conectada() && !g.conectada());
        QCOMPARE(ep.enderecoLogin().host(), "www.epicgames.com");
        QCOMPARE(g.enderecoLogin().host(), "auth.gog.com");
    }
    void listaDaEpic()
    {
        const auto l = Epic::lerLista(js("[{'app_name':'A','app_title':' Jogo  A ','asset_infos':{'Windows':'GameAsset(app_name=`A`, build_version=`1.2`, x=1)'},'metadata':{'keyImages':[{'type':'DieselGameBox','url':'https://c/w.jpg'},{'type':'DieselGameBoxTall','url':'https://c/t a.jpg'},{'type':'DieselGameBoxTall','url':'http://inseguro/x.jpg'}],'customAttributes':{'CloudSaveFolder':{'value':'{AppData}/A'}}}},{'app_name':'B','app_title':'B','asset_infos':{'Windows':{'build_version':'3'}},'metadata':{'customAttributes':{'ThirdPartyManagedApp':{'value':'Origin'}}}},{'app_name':'','app_title':'lixo'}]"));
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0].titulo, "Jogo A");
        QCOMPARE(l[0].versao, "1.2");
        QVERIFY(l[0].nuvem && l[0].impedimento.isEmpty());
        QVERIFY(l[0].capa.startsWith("https://c/t%20a.jpg"));
        QVERIFY(l[0].heroi.startsWith("https://c/w.jpg"));
        QCOMPARE(l[1].versao, "3");
        QVERIFY(l[1].impedimento.contains("EA"));
        QVERIFY(Epic::lerLista("erro qualquer").isEmpty());
    }
    void jogosDaGog()
    {
        auto obj = [](const QByteArray &j) { return QJsonDocument::fromJson(j).object(); };
        const auto j = Gog::lerJogo(obj(js("{'type':'game','title':{'*':'Vale'},'supported_operating_systems':[{'slug':'windows'},{'slug':'linux'}],'game':{'visible_in_library':true,'vertical_cover':{'url_format':'https://i/v{formatter}.{ext}?n=1'},'background':{'url_format':'https://i/b{formatter}.{ext}'}}}")), "7");
        QCOMPARE(j.id, "7");
        QCOMPARE(j.capa, "https://i/v.jpg?n=1");
        QVERIFY(j.nativo);
        QVERIFY(Gog::lerJogo(obj(js("{'type':'dlc','title':{'*':'D'},'game':{}}")), "8").id.isEmpty());

        const QString w = "/p", jogo = "/j/Vale", u = "/p/drive_c/users/steamuser";
        QCOMPARE(Gog::pastaDeSaves("<?DOCUMENTS?>\\Vale\\Saves", w, jogo), u + "/Documents/Vale/Saves");
        QCOMPARE(Gog::pastaDeSaves("<?INSTALL?>/save", w, jogo), jogo + "/save");
        QCOMPARE(Gog::pastaDeSaves("%LocalAppData%/X", w, jogo), u + "/AppData/Local/X");
        // Fora do lugar esperado, não sincroniza: apagar ou sobrescrever a pasta errada seria pior.
        QCOMPARE(Gog::pastaDeSaves("<?DOCUMENTS?>/../../../../etc", w, jogo), "");
        QCOMPARE(Gog::pastaDeSaves("<?NOVIDADE?>/x", w, jogo), "");
        QCOMPARE(Gog::pastaDeSaves("/home/fulano", w, jogo), "");
        QCOMPARE(Gog::pastaDeSaves("<?INSTALL?>", w, jogo), "");
    }
    void desinstalarNaoApagaPastaErrada()
    {
        QTemporaryDir d;
        const QString dados = d.path() + "/dados", pessoal = d.path() + "/Documentos importantes";
        criar(pessoal + "/tese.txt", "x");
        criar(dados + "/lojas/gog.json", QString::fromUtf8(js("{'jogos':[{'id':'5','titulo':'J','instalado':true,'pasta':'%1','plataforma':'windows'},{'id':'6','titulo':'K','instalado':true,'pasta':'%2','plataforma':'windows'}]}")).arg(pessoal, d.path() + "/K").toUtf8());
        criar(d.path() + "/K/goggame-6.info", "{}");
        Rede r;
        Gog g(&r, QProcessEnvironment(), dados);
        QString erro;
        g.desinstalar("5", [&](const QString &e) { erro = e; });
        QVERIFY(!erro.isEmpty());
        QVERIFY(QFile::exists(pessoal + "/tese.txt"));
        g.desinstalar("6", [&](const QString &e) { erro = e; });
        QCOMPARE(erro, "");
        QVERIFY(!QFile::exists(d.path() + "/K"));
    }
    void copiaDosSaves()
    {
        QTemporaryDir d;
        Rede r;
        Gog g(&r, QProcessEnvironment(), d.path());
        criar(d.path() + "/s/a/b.sav", "progresso");
        QVERIFY(g.guardarCopia("gog-1", {d.path() + "/s", d.path() + "/nao-existe"}));
        const QDir c(d.path() + "/copias-de-saves/gog-1");
        const QStringList l = c.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        QCOMPARE(l.size(), 1);
        QFile f(c.filePath(l[0]) + "/0/a/b.sav");
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("progresso"));
        // Repetir sem nada novo não gasta uma das cinco vagas; mudar o save, sim.
        const QDir copias(d.path() + "/copias-de-saves/gog-1");
        auto quantas = [&] { return copias.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(); };
        const auto antes = quantas();
        QTest::qWait(1100);
        QVERIFY(g.guardarCopia("gog-1", {d.path() + "/s"}));
        QCOMPARE(quantas(), antes);
        criar(d.path() + "/s/novo.sav", "2");
        QTest::qWait(1100);
        QVERIFY(g.guardarCopia("gog-1", {d.path() + "/s"}));
        QCOMPARE(quantas(), antes + 1);
    }

    void progressoDosDownloads()
    {
        // Saída real do legendary e do gogdl
        const auto a = Downloads::lerProgresso("[DLManager] INFO: = Progress: 1.00% (1/99), Running for 00:00:01, ETA: 00:10:00\n[DLManager] INFO: = Progress: 42.50% (42/99), Running for 00:00:02, ETA: 01:02:03\n"
                                               "[DLManager] INFO:  - Downloaded: 100.00 MiB, Written: 90.00 MiB\n[DLManager] INFO:  + Download\t- 10.50 MiB/s (raw) / 11.00 MiB/s (decompressed)\n");
        QCOMPARE(a.pct, 42.5);
        QCOMPARE(a.falta, 3723);
        QCOMPARE(a.baixado, 100.0 * 1024 * 1024);
        QCOMPARE(a.velocidade, 10.5 * 1024 * 1024);
        const auto b = Downloads::lerProgresso("[PROGRESS] INFO: = Progress: 17.42 5242880/30100000, Running for: 00:00:04, ETA: 00:00:19\n");
        QCOMPARE(b.pct, 17.42);
        QCOMPARE(b.falta, 19);
        QCOMPARE(Downloads::lerProgresso("nada").pct, -1.0);
        QVERIFY(Downloads::traduzirErro("Login failed ... ConnectionError(...)").contains("internet"));
        QVERIFY(Downloads::traduzirErro("Login failed! Cannot continue").contains("expirou"));
        QVERIFY(Downloads::traduzirErro("Not enough available disk space!").contains("espaço"));
    }
    void catalogos()
    {
        auto obj = [](const QByteArray &j) { return QJsonDocument::fromJson(j).object(); };
        const auto s = Vitrine::lerSteam(obj(js("{'items':[{'type':'app','name':'P','id':620,'price':{'initial':3399,'final':679},'platforms':{'linux':true}},{'type':'app','name':'Q','id':1},{'type':'bundle','name':'R','id':2}]}")));
        QCOMPARE(s.size(), 2);
        QVERIFY(s[0].toMap()["preco"].toString().contains("6,79"));
        QVERIFY(s[0].toMap()["cheio"].toString().contains("33,99"));
        QCOMPARE(s[1].toMap()["preco"].toString(), "Ver na loja");
        const QDateTime agora = QDateTime::fromString("2026-12-29T20:00:00Z", Qt::ISODate);
        auto el = [](const char *n, const char *campo, const char *i, const char *f, int desc) {
            return QString::fromUtf8(js("{'title':'%1','productSlug':'%1/home','promotions':{'%2':[{'promotionalOffers':[{'startDate':'%3','endDate':'%4','discountSetting':{'discountPercentage':%5}}]}]}}")).arg(n, campo, i, f).arg(desc);
        };
        const QString t = "{\"data\":{\"Catalog\":{\"searchStore\":{\"elements\":[" + QStringList{
            el("depois", "upcomingPromotionalOffers", "2026-12-30T16:00:00.000Z", "2027-01-06T16:00:00.000Z", 0),
            el("agora", "promotionalOffers", "2026-12-29T16:00:00.000Z", "2026-12-30T16:00:00.000Z", 0),
            el("vencido", "promotionalOffers", "2026-12-20T16:00:00.000Z", "2026-12-21T16:00:00.000Z", 0),
            el("so-desconto", "promotionalOffers", "2026-12-29T16:00:00.000Z", "2026-12-30T16:00:00.000Z", 50), QString("{\"title\":\"nada\",\"promotions\":null}")}.join(',') + "]}}}}";
        const auto g = Vitrine::lerGratis(obj(t.toUtf8()), agora);
        QCOMPARE(g.size(), 2);
        QCOMPARE(g[0].toMap()["nome"].toString(), "agora");
        QCOMPARE(g[0].toMap()["url"].toString(), "https://store.epicgames.com/pt-BR/p/agora");
        QVERIFY(g[1].toMap()["breve"].toBool());
    }
    void unidadesDaGpu()
    {
        QTemporaryDir d;
        const QString r = d.path(), g = r + "/sys/class/drm/card1/device", estado = r + "/run/bc250-control-center/cu-live-state.json", conf = r + "/etc/bc250-cu-live-manager.conf";
        criar(g + "/vendor", "0x1002");
        criar(g + "/device", "0x13fe");
        criar(r + "/driver.json", js("{'unidades':24}"));
        criar(r + "/proc/sys/kernel/random/boot_id", "abc-1\n");
        auto unidades = [&] { return Hardware(r).gpu()["unidades"].toInt(); };
        QCOMPARE(unidades(), 24);
        // Desbloqueio salvo, mas com o serviço desligado: não está valendo.
        criar(conf, "# x\nBC250_WGP_MASKS=0x1f,0x1f,0x1f,0x1f\n");
        QCOMPARE(unidades(), 24);
        criar(r + "/etc/systemd/system/multi-user.target.wants/bc250-cu-live-manager.service", "x");
        QCOMPARE(unidades(), 40);
        criar(conf, "BC250_WGP_MASKS=\"0x1f,0x0f,0x1f,0x07\"\n");
        QCOMPARE(unidades(), 34);
        for (const char *ruim : {"BC250_WGP_MASKS=0x1f,0x1f\n", "BC250_WGP_MASKS=0xff,1,1,1\n", "BC250_WGP_MASKS=a,b,c,d\n", ""}) { criar(conf, ruim); QCOMPARE(unidades(), 24); }
        // O que foi lido na placa vale mais. De outra vez que o PC ligou, não vale.
        criar(conf, "BC250_WGP_MASKS=0x0f,0x0f,0x0f,0x0f\n");
        criar(estado, js("{'schema':1,'boot_id':'abc-1','cu_active_cus':40,'cu_total_cus':40}"));
        QCOMPARE(unidades(), 40);
        criar(estado, js("{'schema':1,'boot_id':'velho','cu_active_cus':40,'cu_total_cus':40}"));
        QCOMPARE(unidades(), 32);
        criar(estado, js("{'schema':1,'boot_id':'abc-1','cu_active_cus':400,'cu_total_cus':40}"));
        QCOMPARE(unidades(), 32);
        // Liberadas com o launcher aberto: a tela fica sabendo.
        QFile::remove(estado);
        Hardware h(r);
        QCOMPARE(h.gpu()["unidades"].toInt(), 32);
        QSignalSpy avisos(&h, &Hardware::gpuMudou);
        criar(estado, js("{'schema':1,'boot_id':'abc-1','cu_active_cus':36,'cu_total_cus':40}"));
        h.medir();
        QCOMPARE(avisos.size(), 1);
        QCOMPARE(h.gpu()["unidades"].toInt(), 36);
        // Em outra placa, nada disso é lido.
        criar(g + "/device", "0x744c");
        QCOMPARE(unidades(), 24);
    }
    void placaNvidia()
    {
        if (QStandardPaths::findExecutable("cc").isEmpty()) QSKIP("sem compilador");
        QTemporaryDir d;
        const QString c = d.path() + "/n.c", so = d.path() + "/libnvidia-ml.so.1";
        criar(c, "#include <string.h>\nint nvmlInit_v2(void){return 0;}int nvmlShutdown(void){return 0;}int nvmlDeviceGetHandleByIndex_v2(unsigned i,void**d){*d=(void*)8;return i;}"
                 "int nvmlDeviceGetName(void*d,char*t,unsigned n){strncpy(t,\"NVIDIA GeForce RTX 5090\",n);return 0;}int nvmlDeviceGetNumGpuCores(void*d,unsigned*v){*v=21760;return 0;}"
                 "int nvmlDeviceGetTemperature(void*d,int t,unsigned*v){*v=63;return 0;}int nvmlDeviceGetClockInfo(void*d,int t,unsigned*v){*v=2610;return 0;}"
                 "int nvmlDeviceGetUtilizationRates(void*d,unsigned*u){u[0]=97;u[1]=40;return 0;}int nvmlDeviceGetPowerUsage(void*d,unsigned*v){*v=512300;return 0;}"
                 "int nvmlDeviceGetMemoryInfo(void*d,unsigned long long*m){m[0]=34359738368ull;m[2]=8589934592ull;m[1]=m[0]-m[2];return 0;}int nvmlSystemGetDriverVersion(char*t,unsigned n){strncpy(t,\"590.10\",n);return 0;}\n");
        QCOMPARE(QProcess::execute("cc", {"-shared", "-fPIC", "-w", "-o", so, c}), 0);
        criar(d.path() + "/sys/class/drm/card0/device/vendor", "0x10de");
        Hardware h(d.path());
        h.medir();
        QCOMPARE(h.leituras()["gpuTemp"].toInt(), 63);
        QCOMPARE(h.leituras()["gpuMhz"].toInt(), 2610);
        QCOMPARE(h.leituras()["gpuUso"].toInt(), 97);
        QCOMPARE(h.leituras()["gpuW"].toInt(), 512);
        QCOMPARE(h.leituras()["vramUsada"].toDouble(), 8589934592.0);
        QCOMPARE(h.gpu()["nome"].toString(), "NVIDIA GeForce RTX 5090");
        QCOMPARE(h.gpu()["nucleos"].toInt(), 21760);
        // Sem o driver: segue sem travar.
        QVERIFY(!Nvidia("/nao/existe.so").pronta() && Nvidia("/nao/existe.so").leituras().isEmpty());
    }
    void sonsDaInterface()
    {
        const auto mover = Efeitos::lerWav(":/sons/mover.wav"), sel = Efeitos::lerWav(":/sons/selecionar.wav");
        QVERIFY(mover.size() > 10000 && sel.size() > mover.size());
        // Começa na hora: nada de silêncio no início.
        for (const auto *s : {&mover, &sel}) QVERIFY(std::any_of(s->begin(), s->begin() + 48000 / 50 * 2, [](qint16 v) { return std::abs(int(v)) > 500; }));
        QVERIFY(Efeitos::lerWav("/nao/existe").empty());
        const std::vector<qint16> sons[2] = {{30000, 30000, 100}, {30000, -30000}};
        std::vector<Efeitos::Voz> v{{0, 0}, {1, 0}};
        qint16 b[4];
        Efeitos::misturar(b, 4, v, sons, 100);
        QCOMPARE(b[0], qint16(32767));   // limita em vez de virar ruído
        QCOMPARE(b[1], qint16(0));
        QCOMPARE(b[2], qint16(100));
        QCOMPARE(b[3], qint16(0));
        QVERIFY(v.empty());
        v = {{0, 0}};
        Efeitos::misturar(b, 2, v, sons, 50);
        QCOMPARE(b[0], qint16(7500));
        QCOMPARE(v.size(), size_t(1));   // continua no próximo pedaço

        qputenv("SDL_AUDIODRIVER", "dummy");
        Efeitos e;
        QWindow janela;
        janela.installEventFilter(&e);
        auto tecla = [&](int k, bool repetida = false) { QKeyEvent t(QEvent::KeyPress, k, {}, {}, repetida); QCoreApplication::sendEvent(&janela, &t); };
        e.definir(true, 40);
        e.focou();                                    // a tela mudou sozinha: sem som
        QCOMPARE(e.tocados(Efeitos::Mover), 0);
        tecla(Qt::Key_Right); e.focou(); e.focou();   // um passo, um som
        QCOMPARE(e.tocados(Efeitos::Mover), 1);
        tecla(Qt::Key_Right);                         // no fim da lista nada se move
        QTest::qWait(200);
        e.focou();
        QCOMPARE(e.tocados(Efeitos::Mover), 1);
        tecla(Qt::Key_Return); e.focou(); tecla(Qt::Key_Return, true);
        QCOMPARE(e.tocados(Efeitos::Selecionar), 1);
        QCOMPARE(e.tocados(Efeitos::Mover), 1);
        e.definirJogo(true); tecla(Qt::Key_Return); e.definirJogo(false);
        e.definir(false, 40); tecla(Qt::Key_Return);
        e.definir(true, 0); tecla(Qt::Key_Return);
        e.definir(true, 40); e.setProperty("silencio", true); tecla(Qt::Key_Return);
        QCOMPARE(e.tocados(Efeitos::Selecionar), 1);
        qunsetenv("SDL_AUDIODRIVER");
    }
    static QByteArray appinfo29(const QList<std::tuple<quint32, QByteArray, QByteArray>> &apps)
    {
        auto n4 = [](quint32 v) { QByteArray b(4, 0); qToLittleEndian(v, b.data()); return b; };
        const QList<QByteArray> chaves{"appinfo", "appid", "common", "name", "type", "extended"};
        QByteArray corpo;
        for (const auto &[id, nome, tipo] : apps) {
            const QByteArray z(1, 0);
            QByteArray v = z + n4(0) + '\2' + n4(1) + n4(id) + z + n4(5) + '\1' + n4(3) + "errado" + z + '\x08' + z + n4(2) + '\1' + n4(3) + nome + z + '\1' + n4(4) + tipo + z + "\x08\x08\x08";
            corpo += n4(id) + n4(quint32(60 + v.size())) + QByteArray(60, 'x') + v;
        }
        corpo += n4(0);
        QByteArray d = n4(0x07564429) + n4(1), t(8, 0);
        qToLittleEndian<qint64>(16 + corpo.size(), t.data());
        d += t + corpo + n4(quint32(chaves.size()));
        for (const QByteArray &c : chaves) d += c + '\0';
        return d;
    }
    void bibliotecaCompletaDaSteam()
    {
        // appinfo.vdf: leitura e arquivos cortados ou estragados
        const QByteArray info = appinfo29({{10, "Jogo Antigo", "Game"}, {11, "Trilha", "Music"}, {12, "Fora", "game"}});
        const auto r = ContaSteam::lerAppinfo(info, {10, 11});
        QCOMPARE(r.size(), 2);
        QCOMPARE(r[10].first, "Jogo Antigo");
        QCOMPARE(r[11].second, "Music");
        for (qsizetype i = 0; i < info.size(); ++i) ContaSteam::lerAppinfo(info.left(i), {10, 11, 12});
        for (int k = 0; k < 4000; ++k) { QByteArray x = info; for (int n = 0; n < 3; ++n) x[QRandomGenerator::global()->bounded(int(x.size()))] = char(QRandomGenerator::global()->bounded(256)); ContaSteam::lerAppinfo(x, {10, 11, 12}); }

        QTemporaryDir d;
        const QString s = d.path() + "/.local/share/Steam";
        criar(s + "/steam.sh", "");
        criar(s + "/config/loginusers.vdf", "\"users\" { \"76561197960266728\" { \"AccountName\" \"segredo\" \"PersonaName\" \"Fulano\" \"MostRecent\" \"1\" } }");
        criar(s + "/userdata/1000/config/localconfig.vdf", "\"UserLocalConfigStore\" { \"Software\" { \"Valve\" { \"Steam\" { \"apps\" { \"200\" { \"LastPlayed\" \"1\" } \"3000000000\" { \"a\" \"1\" } } } } } }");
        criar(s + "/userdata/1000/config/librarycache/300.json", "[]");
        criar(s + "/appcache/librarycache/400_header.jpg", "x");
        criar(s + "/appcache/librarycache/500/abc.jpg", "x");
        criar(s + "/appcache/librarycache/assets.vdf", "x");
        QCOMPARE(ContaSteam::locais(s, "1000"), (QSet<quint32>{200, 300, 400, 500}));
        QVERIFY(ContaSteam::locais({}, "1000").isEmpty());

        // A Steam é achada pelo comando; aqui, um de mentira.
        const QByteArray caminhos = qgetenv("PATH");
        criar(d.path() + "/bin/steam", "#!/bin/sh\n");
        QFile::setPermissions(d.path() + "/bin/steam", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("PATH", (d.path() + "/bin:").toUtf8() + caminhos);
        const auto volta = qScopeGuard([&] { qputenv("PATH", caminhos); });
        QDir().mkpath(s + "/steamapps");
        Rede rede;
        Steam steam(d.path());
        ContaSteam c(&rede, &steam, {}, d.path() + "/dados");
        QVERIFY(c.conectada());
        QCOMPARE(c.usuario(), "Fulano");
        QCOMPARE(c.codigoDe(QUrl("https://localhost/steam?jogos=10,20")), "10,20");
        for (const char *u : {"https://localhost/steam?jogos=10,x", "https://localhost/steam?jogos=", "https://localhost.exemplo.com/steam?jogos=1", "http://localhost/steam?jogos=1", "https://store.steampowered.com/steam?jogos=1", "https://localhost/steam?code=1"})
            QVERIFY2(c.codigoDe(QUrl(u)).isEmpty(), u);
        // Uma lista enorme passa inteira.
        QStringList muitos;
        for (int i = 1; i <= 20000; ++i) muitos << QString::number(i * 10);
        QCOMPARE(c.codigoDe(QUrl("https://localhost/steam?jogos=" + muitos.join(','))).count(','), 19999);

        QSignalSpy login(&c, &Loja::loginTerminou);
        c.entrar("10,20,30");
        QCOMPARE(login.size(), 1);
        QVERIFY(login[0][0].toBool() && c.completa());
        QFile f(d.path() + "/dados/lojas/steam-conta.json");
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().contains("[10,20,30]"));
        QVERIFY(!(f.permissions() & (QFile::ReadOther | QFile::ReadGroup)));
        QVERIFY(ContaSteam(&rede, &steam, {}, d.path() + "/dados").completa());
        c.esquecerLogin();
        QVERIFY(!c.completa() && !ContaSteam(&rede, &steam, {}, d.path() + "/dados").completa());

        // Um jogo baixando e outro instalado
        criar(s + "/steamapps/appmanifest_200.acf", "\"AppState\" { \"appid\" \"200\" \"name\" \"Pronto\" \"StateFlags\" \"4\" \"installdir\" \"Pronto\" }");
        criar(s + "/steamapps/appmanifest_300.acf", "\"AppState\" { \"appid\" \"300\" \"name\" \"Vindo\" \"StateFlags\" \"1026\" \"installdir\" \"Vindo\" \"BytesToDownload\" \"1000\" \"BytesDownloaded\" \"250\" }");
        QDir().mkpath(s + "/steamapps/common/Pronto");
        steam.atualizar();
        QCOMPARE(c.progresso("300"), 25);
        QCOMPARE(c.progresso("200"), -1);
        QVERIFY(c.jogo("200")["instalado"].toBool() && !c.jogo("300")["instalado"].toBool());
        QCOMPARE(c.jogo("200")["itemId"].toString(), "steam-200");
        // A Steam marcou que falta uma atualização (4 + 2)
        QVERIFY(!c.jogo("200")["atualizar"].toBool());
        criar(s + "/steamapps/appmanifest_200.acf", "\"AppState\" { \"appid\" \"200\" \"name\" \"Pronto\" \"StateFlags\" \"6\" \"installdir\" \"Pronto\" \"x\" \"1\" }");
        steam.atualizar();
        QVERIFY(c.jogo("200")["atualizar"].toBool());
    }
    void capasAlternativas()
    {
        const auto e = Vitrine::lerEpic(QJsonDocument::fromJson(js("{'data':{'Catalog':{'searchStore':{'elements':[{'title':'J','id':'1','namespace':'n','productSlug':'j','keyImages':[{'type':'VaultClosed','url':'https://a/v.jpg'},{'type':'Thumbnail','url':'https://a/t.jpg'},{'type':'OfferImageTall','url':'https://a/alta.jpg'},{'type':'DieselStoreFrontWide','url':'https://a/larga.jpg'},{'type':'heroCarouselVideo','url':'com.epicgames.video://x'}]}]}}}}")).object());
        QCOMPARE(e.size(), 1);
        const QStringList l = e[0].toMap()["capas"].toStringList();
        QVERIFY(l.size() >= 3 && l[0].startsWith("https://a/larga.jpg"));
        for (const QString &u : l) QVERIFY2(u.startsWith("https://"), qPrintable(u));
        const QStringList s = Vitrine::enderecosDaSteam(QJsonDocument::fromJson(js("{'asset_url_format':'steam/apps/7/${FILENAME}?t=1','header':'abc/header.jpg','main_capsule':'abc/capsule.jpg'}")).object(), {"header", "main_capsule", "nada"});
        QVERIFY(s.size() >= 2 && s[0].endsWith("/steam/apps/7/abc/header.jpg?t=1"));
        QVERIFY(Vitrine::enderecosDaSteam({}, {"header"}).isEmpty());
    }
    void quemUsaOProcessador()
    {
        QTemporaryDir d;
        const QString p = d.path();
        auto processo = [&](int pid, const char *nome, int uso) { criar(p + '/' + QString::number(pid) + "/stat", QByteArray::number(pid) + " (" + nome + ") S 1 1 1 0 -1 0 0 0 0 0 " + QByteArray::number(uso) + " 0 0 0 20 0 1 0 1 1 1\n"); };
        criar(p + "/stat", "cpu  1000 0 0 1000 0 0 0 0 50 0\n");
        processo(10, "fossilize_repla", 100); processo(11, "fossilize_repla", 100); processo(12, "steamwebhelper", 50); processo(13, "jogo (x) y", 0); processo(14, "parado", 900);
        criar(p + "/uptime", "1");
        Consumo c(p);
        c.medir();
        QVERIFY(c.lista().isEmpty());       // a primeira medida é só o ponto de partida
        criar(p + "/stat", "cpu  1600 0 0 1400 0 0 0 0 90 0\n");
        processo(10, "fossilize_repla", 300); processo(11, "fossilize_repla", 300); processo(12, "steamwebhelper", 80); processo(13, "jogo (x) y", 100); processo(15, "novo", 500);
        c.medir();
        const auto l = c.lista();
        QCOMPARE(l.size(), 3);              // quem acabou de aparecer espera a próxima medida
        QCOMPARE(l[0].toMap()["nome"].toString(), Consumo::programa("fossilize"));
        QCOMPARE(l[0].toMap()["uso"].toInt(), 40);
        QCOMPARE(l[1].toMap()["nome"].toString(), "jogo (x) y");
        QCOMPARE(l[2].toMap()["nome"].toString(), "Steam");
        QVERIFY(c.shaders());
    }
    void steamSemAvisosAToa()
    {
        QTemporaryDir d;
        const QString s = d.path() + "/.local/share/Steam/steamapps";
        auto jogo = [&](int id, int estado, int feito = 0) {
            const QByteArray n = QByteArray::number(id);
            criar(s + "/appmanifest_" + n + ".acf", "\"AppState\" { \"appid\" \"" + n + "\" \"name\" \"Jogo " + n + "\" \"StateFlags\" \"" + QByteArray::number(estado) + "\" \"BytesToDownload\" \"1000\" \"BytesDownloaded\" \"" + QByteArray::number(feito) + "\" }");
        };
        jogo(100, 4, 1000);
        Steam steam(d.path());
        QSignalSpy mudou(&steam, &Steam::mudou), andou(&steam, &Steam::baixandoMudou);
        steam.atualizar();
        steam.atualizar();
        QCOMPARE(mudou.size(), 0);              // nada mudou: a interface não refaz nada
        jogo(200, 1026, 100);
        steam.atualizar();
        QCOMPARE(mudou.size(), 1);
        QVERIFY(steam.baixandoAgora());
        QTest::qWait(20);
        jogo(200, 1026, 500);
        steam.atualizar();
        QCOMPARE(mudou.size(), 1);
        QCOMPARE(andou.size(), 1);
        QCOMPARE(steam.baixando().value(200), 50);
        QTest::qWait(20);
        jogo(200, 1026 | 512, 501);             // pausado
        steam.atualizar();
        QVERIFY(!steam.baixandoAgora() && steam.baixando().contains(200));
        jogo(200, 6, 0);                        // só com atualização pendente
        steam.atualizar();
        QVERIFY(!steam.baixandoAgora());
        jogo(200, 4, 1000);
        steam.atualizar();
        QCOMPARE(steam.jogos().size(), 2);
        QVERIFY(!steam.baixandoAgora() && steam.baixando().isEmpty());
        // Entre uma anotação e outra da Steam, vale o que ela grava no disco.
        const QString proc = d.path() + "/proc";
        auto gravou = [&](qint64 b) { criar(proc + "/77/io", "rchar: 1\nwrite_bytes: " + QByteArray::number(b) + "\ncancelled_write_bytes: 0\n"); };
        const qint64 GB = 1 << 30;
        auto grande = [&](int estado, qint64 feito) {
            criar(s + "/appmanifest_300.acf", "\"AppState\" { \"appid\" \"300\" \"name\" \"Grande\" \"StateFlags\" \"" + QByteArray::number(estado) + "\" \"BytesToDownload\" \"" + QByteArray::number(5 * GB)
                  + "\" \"BytesDownloaded\" \"" + QByteArray::number(feito) + "\" \"BytesToStage\" \"" + QByteArray::number(10 * GB) + "\" }");
        };
        steam.definirRaizProc(proc);
        steam.definirPid(77);
        gravou(1000);
        grande(1026, 0);
        QSignalSpy baixou(&steam, &Steam::baixou);
        steam.atualizar();
        QCOMPARE(steam.downloads().size(), 1);
        QCOMPARE(steam.downloads()[0].estado, "baixando");
        QVERIFY(steam.downloads()[0].novo && steam.downloads()[0].pct == 0);
        gravou(1000 + 2 * GB);
        steam.medirDownloads();
        QVERIFY(qAbs(steam.downloads()[0].pct - 20) < 0.1);
        grande(1026, 3 * GB / 2);                // ela anotou 30%: a conta segue daí
        steam.medirDownloads();
        QVERIFY(qAbs(steam.downloads()[0].pct - 30) < 0.1);
        gravou(1000 + 3 * GB);
        steam.medirDownloads();
        QVERIFY(qAbs(steam.downloads()[0].pct - 40) < 0.1);
        gravou(1000 + 30 * GB);
        steam.medirDownloads();
        QCOMPARE(steam.downloads()[0].pct, 99.0);     // quem diz que acabou é ela
        grande(1026 | 512, 4 * GB);
        steam.medirDownloads();
        QCOMPARE(steam.downloads()[0].estado, "pausado");
        grande(4, 5 * GB);
        steam.atualizar();
        QTRY_COMPARE(baixou.size(), 1);
        QVERIFY(steam.downloads().isEmpty());
        QFile::remove(s + "/appmanifest_300.acf");
        steam.atualizar();
        QFile::remove(s + "/appmanifest_100.acf");
        const int antes = int(mudou.size());
        steam.atualizar();
        QCOMPARE(mudou.size(), antes + 1);
        QCOMPARE(steam.jogos().size(), 1);
    }
    void jogosVoltamAoQueEram()
    {
        const QByteArray original = "[/Script/Jogo.Usuario]\r\nbUseVSync=False\r\nFrameRateLimit=0.000000\r\nIdioma=pt\r\n\r\n[ScalabilityGroups]\r\nsg.ResolutionQuality=100.000000\r\nsg.ShadowQuality=3\r\nsg.TextureQuality=3\r\n";
        // Como a 0.11 deixava, e a pessoa ainda mudou o idioma e as texturas no menu do jogo.
        const QByteArray agora = "[/Script/Jogo.Usuario]\r\nbUseVSync=False\r\nFrameRateLimit=60.000000\r\nIdioma=en\r\n\r\n[ScalabilityGroups]\r\nsg.ResolutionQuality=67.000000\r\nsg.ShadowQuality=1\r\nsg.TextureQuality=0\r\nsg.EffectsQuality=1\r\n";
        const QVariantMap f{{"nivel", 1}, {"escala", 67}, {"texturas", 1}};
        QCOMPARE(Volta::unreal(agora, original, f), QByteArray("[/Script/Jogo.Usuario]\r\nbUseVSync=False\r\nFrameRateLimit=0.000000\r\nIdioma=en\r\n\r\n[ScalabilityGroups]\r\nsg.ResolutionQuality=100.000000\r\nsg.ShadowQuality=3\r\nsg.TextureQuality=0\r\n"));
        QVERIFY(!Volta::unreal(agora, "", f).contains("FrameRateLimit"));
        QCOMPARE(Volta::unreal(original, original, f), original);

        const QByteArray spider = "[Software\\\\Insomniac Games\\\\Marvel's Spider-Man Remastered\\\\Graphics] 1660\n#time=1d8\n\"RTReflections\"=dword:00000001\n\"ShadowQuality\"=dword:00000003\n\"VSync\"=dword:00000000\n\n";
        const QByteArray resto = "[Software\\\\Outro\\\\Graphics] 2\n\"RTReflections\"=dword:00000000\n\"VSync\"=dword:00000001\n";
        QByteArray mexido = spider;
        mexido.replace("RTReflections\"=dword:00000001", "RTReflections\"=dword:00000000").replace("VSync\"=dword:00000000", "VSync\"=dword:00000001").replace("Quality\"=dword:00000003", "Quality\"=dword:00000002").replace("1660", "1777");
        QByteArray certo = spider;
        certo.replace("Quality\"=dword:00000003", "Quality\"=dword:00000002").replace("1660", "1777");
        QCOMPARE(Volta::registro("WINE\n\n" + mexido + resto, spider), "WINE\n\n" + certo + resto);
        QCOMPARE(Volta::registro(resto, spider), resto);

        QTemporaryDir d;
        const QString ini = d.path() + "/a/GameUserSettings.ini", novo = d.path() + "/b/GameUserSettings.ini", reg = d.path() + "/win/pfx/user.reg";
        const auto ler = [](const QString &a) { QFile x(a); return x.open(QIODevice::ReadOnly) ? x.readAll() : QByteArray(); };
        criar(ini, agora); criar(ini + ".antes-do-cronos", original); criar(novo, agora); criar(reg, mexido + resto);
        const QJsonObject feito{{"aplicado", true}, {"nivel", 1}, {"escala", 67}, {"texturas", 1}};
        QJsonObject a = feito, b = feito, c = feito;
        a["arquivo"] = ini;
        b["arquivo"] = novo; b["criado"] = true; b["conferir"] = true;
        c["registro"] = true; c["graficosAntes"] = QString::fromUtf8(spider);
        criar(d.path() + "/recomendadas.json", QJsonDocument(QJsonObject{{"a", a}, {"b", b}, {"c", c}, {"sumiu", c}, {"e", QJsonObject{{"perguntado", true}}}}).toJson());
        QVERIFY(Volta::desfazer(d.path(), [&](const QString &id) { return id == "c" ? LocalDoJogo{"Aranha", "", d.path() + "/win", 1817070, false} : LocalDoJogo{}; }));
        QVERIFY(ler(ini).contains("FrameRateLimit=0.000000") && !QFile::exists(ini + ".antes-do-cronos") && !QFile::exists(novo));
        QCOMPARE(ler(reg), certo + resto);
        QVERIFY(!QFile::exists(d.path() + "/recomendadas.json"));
        criar(d.path() + "/bc250-force-vsync", ""); criar(d.path() + "/steam/jogos/10", "DXVK_FRAME_RATE=60\n"); criar(d.path() + "/steam/todos", "+gamemode\n");
        Volta::limpar(d.path(), d.path());
        QVERIFY(!QFile::exists(d.path() + "/bc250-force-vsync") && !QFile::exists(d.path() + "/steam/jogos") && QFile::exists(d.path() + "/steam/todos"));
    }

    void resolucaoDeSaida()
    {
        QCOMPARE(Telas::proporcaoDe({1920, 1080}), "16:9");
        QCOMPARE(Telas::proporcaoDe({1366, 768}), "16:9");
        QCOMPARE(Telas::proporcaoDe({2560, 1080}), "21:9");
        QCOMPARE(Telas::proporcaoDe({3440, 1440}), "21:9");
        QCOMPARE(Telas::proporcaoDe({5120, 1440}), "32:9");
        QCOMPARE(Telas::proporcaoDe({1920, 1200}), "16:10");
        QCOMPARE(Telas::proporcaoDe({1280, 1024}), "5:4");
        QCOMPARE(Telas::proporcaoDe({4096, 2160}), "256:135");

        const QByteArray json = R"(aviso qualquer
{"outputs":[{"name":"DP-2","connected":true,"enabled":true,"priority":2,"currentModeId":"9","preferredModes":["9"],"modes":[{"id":"9","refreshRate":60,"size":{"width":1280,"height":1024}}]},
{"name":"HDMI-A-1","vendor":"Samsung","model":"LF27","connected":true,"enabled":true,"priority":1,"currentModeId":"2","preferredModes":["1"],"modes":[
{"id":"1","refreshRate":59.951,"size":{"width":2560,"height":1440}},{"id":"3","refreshRate":143.9,"size":{"width":2560,"height":1440}},{"id":"2","refreshRate":60,"size":{"width":1920,"height":1080}},{"id":"4","refreshRate":59.94,"size":{"width":1920,"height":1080}},{"id":"5","refreshRate":75,"size":{"width":640,"height":480}}]},
{"name":"DP-9","connected":false,"enabled":false,"modes":[]}]})";
        const auto k = Telas::lerKscreen(json);
        QVERIFY(k.size() == 2 && !k[0].principal && k[1].principal && k[1].nome == "Samsung LF27" && k[1].modos.size() == 5);
        QCOMPARE(Telas::escolher(k[1], "2560x1440", 0)->id, "3");
        QCOMPARE(Telas::escolher(k[1], "2560x1440", 60)->id, "1");
        QVERIFY(!Telas::escolher(k[1], "3840x2160", 0) && Telas::lerKscreen("nada").isEmpty());

        const auto x = Telas::lerXrandr("Screen 0: minimum 320 x 200\nDP-1 disconnected (normal)\nHDMI-1 connected primary 1920x1080+0+0 (normal) 527mm x 296mm\n   1920x1080     60.00*+  50.00    59.94  \n   1920x1080i    60.00\n   1280x720      60.00    50.00  \n");
        QVERIFY(x.size() == 1 && x[0].saida == "HDMI-1" && x[0].modo == "1920x1080@60.00" && x[0].modos.size() == 5 && x[0].modos[0].preferido && !x[0].modos[1].preferido);

        QTemporaryDir d;
        QByteArray edid(128, '\0');
        edid.replace(72, 18, QByteArray("\0\0\0\xfc\0LG ULTRAWIDE", 17) + '\n');
        criar(d.path() + "/sys/card1-HDMI-A-1/status", "connected\n");
        criar(d.path() + "/sys/card1-HDMI-A-1/enabled", "enabled\n");
        criar(d.path() + "/sys/card1-HDMI-A-1/edid", edid);
        criar(d.path() + "/sys/card1-HDMI-A-1/modes", "2560x1080\n2560x1080\n1920x1080\n1920x1080i\n1280x720\n");
        criar(d.path() + "/sys/card1-DP-1/status", "disconnected\n");

        // Gamescope: a escolha fica em um arquivo que a sessão lê ao abrir.
        QProcessEnvironment e;
        e.insert("PATH", d.path() + "/bin");
        e.insert("CRONOS_SESSAO", "1");
        {
            Telas t(e, true, d.path() + "/config");
            t.definirSys(d.path() + "/sys");
            t.atualizar();
            QVERIFY(t.podeMudar() && t.automatica() && t.monitor() == "LG ULTRAWIDE" && t.nativa() == "2560x1080" && t.proporcao() == "21:9" && t.resolucoes().size() == 3 && t.taxas().isEmpty());
            t.usar("1280x720");
            QVERIFY(!t.automatica() && t.atual() == "1280x720" && !t.faltam());
            QFile f(d.path() + "/config/cronos/resolucao");
            QVERIFY(f.open(QIODevice::ReadOnly) && f.readAll() == "1280x720\n");
            t.usar("");
            QVERIFY(t.automatica() && !f.exists());
        }

        // KDE: troca, espera a resposta e volta sozinha.
        criar(d.path() + "/tela.json", json);
        criar(d.path() + "/bin/kscreen-doctor", QString("#!/bin/sh\n[ \"$1\" = -j ] && exec /bin/cat '%1/tela.json'\necho \"$1\" >> '%1/pedidos'\n[ \"$1\" != output.HDMI-A-1.mode.1 ]\n").arg(d.path()).toUtf8());
        QFile::setPermissions(d.path() + "/bin/kscreen-doctor", QFile::ReadOwner | QFile::ExeOwner);
        e.insert("XDG_CURRENT_DESKTOP", "KDE");
        e.insert("WAYLAND_DISPLAY", "wayland-0");
        const auto pedidos = [&] { QFile f(d.path() + "/pedidos"); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        {
            Telas t(e, false, d.path() + "/config");
            t.definirSys(d.path() + "/nada");
            QSignalSpy mudou(&t, &Telas::mudou), avisou(&t, &Telas::avisou);
            t.atualizar();
            QTRY_COMPARE(mudou.count(), 1);
            QVERIFY(t.podeMudar() && !t.automatica() && t.atual() == "1920x1080" && t.nativa() == "2560x1440" && t.resolucoes().size() == 2 && t.taxas().size() == 1);
            t.usar("2560x1440", 60);                            // o monitor recusou
            QVERIFY(avisou.count() == 1 && !t.faltam());
            QTRY_COMPARE(mudou.count(), 2);
            t.usar("");
            QCOMPARE(t.faltam(), Telas::PRAZO);
            QVERIFY(t.automatica() && qRound(t.taxa()) == 144);
            t.usar("1920x1080");                                // no meio da pergunta, não empilha outra troca
            t.desfazer();
            QVERIFY(!t.faltam());
            t.usar("");
            t.confirmar();
            t.desfazer();                                       // já confirmada
            QTRY_VERIFY(t.atual() == "1920x1080");              // o falso não muda de verdade
            t.usar("");
        }
        // Fechou no meio da pergunta: volta.
        QCOMPARE(pedidos(), QByteArray("output.HDMI-A-1.mode.1\noutput.HDMI-A-1.mode.3\noutput.HDMI-A-1.mode.2\noutput.HDMI-A-1.mode.3\noutput.HDMI-A-1.mode.3\noutput.HDMI-A-1.mode.2\n"));
        // Outro ambiente Wayland: mostra o que há, sem prometer trocar.
        e.insert("XDG_CURRENT_DESKTOP", "GNOME");
        Telas t(e, false, d.path() + "/config");
        t.definirSys(d.path() + "/sys");
        t.atualizar();
        QVERIFY(!t.podeMudar() && t.nativa() == "2560x1080");
    }

    void fsrPeloOptiscaler()
    {
        QTemporaryDir d;
        QByteArray exe(300, '\0');
        exe[0] = 'M'; exe[1] = 'Z'; exe[0x3c] = char(0x80);
        exe.replace(0x80, 6, QByteArray("PE\0\0\x64\x86", 6));
        const QString jogo = d.path() + "/jogo", bin = jogo + "/Aventura/Binaries/Win64";
        criar(jogo + "/Aventura.exe", exe + QByteArray(9000, 'x'));
        criar(bin + "/Aventura-Win64-Shipping.exe", exe);
        QVERIFY(!Ampliador::analisar(jogo).compativel());
        criar(jogo + "/Engine/Plugins/DLSS/nvngx_dlss.dll", "dlss");
        criar(bin + "/amd_fidelityfx_dx12.dll", "do jogo");
        Ampliador::Analise a = Ampliador::analisar(jogo);
        QCOMPARE(a.entrada, "DLSS");
        QCOMPARE(a.pasta, bin);
        // Um pacote no mesmo formato do original.
        const QString fonte = d.path() + "/fonte";
        criar(fonte + "/OptiScaler.dll", "opti");
        criar(fonte + "/OptiScaler.ini", "[Upscalers]\r\nDx12Upscaler=auto\r\n[FSR]\r\nFsr4Update=auto\r\nFsr4ForceEnableInt8=auto\r\n; Fsr4Update=nada\r\n");
        criar(fonte + "/amd_fidelityfx_dx12.dll", "novo");
        criar(fonte + "/D3D12_Optiscaler/D3D12Core.dll", "core");
        criar(fonte + "/setup_windows.bat", "x");
        QProcess p;
        p.setWorkingDirectory(fonte);
        p.start("bsdtar", {"--format=7zip", "-cf", d.path() + "/p.7z", "."});
        if (!p.waitForFinished() || p.exitCode()) QSKIP("falta o bsdtar");
        const QString pacote = d.path() + "/pacote";
        QCOMPARE(Ampliador::extrair(d.path() + "/p.7z", pacote), "");
        QVERIFY(QFile::exists(pacote + "/D3D12_Optiscaler/D3D12Core.dll"));
        QVERIFY(!Ampliador::extrair(fonte + "/OptiScaler.dll", pacote + "2").isEmpty());
        auto ler = [](const QString &x) { QFile f(x); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        QVariantMap r;
        criar(bin + "/dxgi.dll", "reshade");              // outro programa já usa este nome
        QCOMPARE(Ampliador::instalar(pacote, bin, "AMD BC-250 (Cyan Skillfish)", true, r), "");
        QCOMPARE(r["dll"].toString(), "winmm");
        QCOMPARE(ler(bin + "/winmm.dll"), "opti");
        QCOMPARE(ler(bin + "/dxgi.dll"), "reshade");
        QCOMPARE(ler(bin + "/amd_fidelityfx_dx12.dll"), "novo");
        const QByteArray ini = ler(bin + "/OptiScaler.ini");
        QVERIFY(ini.contains("Dx12Upscaler=fsr31\r\n") && ini.contains("Fsr4ForceEnableInt8=3\r\n") && ini.contains("\r\nFsr4Update=true\r\n") && ini.contains("; Fsr4Update=nada"));
        QVERIFY(!QFile::exists(bin + "/setup_windows.bat"));
        QVERIFY(Ampliador::remover(r));
        QCOMPARE(ler(bin + "/amd_fidelityfx_dx12.dll"), "do jogo");
        QCOMPARE(QDir(bin).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name), (QStringList{"Aventura-Win64-Shipping.exe", "amd_fidelityfx_dx12.dll", "dxgi.dll"}));
        QCOMPARE(Ampliador::instalar(pacote, bin, "AMD Radeon RX 9070 XT", false, r), "");
        QVERIFY(ler(bin + "/OptiScaler.ini").contains("Fsr4ForceEnableInt8=auto"));
        // Registro do Wine: entra uma vez, sai sem deixar rastro.
        const QByteArray reg = "WINE REGISTRY Version 2\n\n[Software\\\\Wine\\\\DllOverrides] 1700\n#time=1d\n\"mscoree\"=\"\"\n\n[Outra]\n\"dxgi\"=\"x\"\n";
        const QByteArray com = Ampliador::editarRegistro(reg, "dxgi", true);
        QVERIFY(com.contains("#time=1d\n\"dxgi\"=\"native,builtin\"\n\"mscoree\""));
        QCOMPARE(Ampliador::editarRegistro(com, "dxgi", true), com);
        QCOMPARE(Ampliador::editarRegistro(com, "dxgi", false), reg);
        QVERIFY(Ampliador::editarRegistro("WINE\n", "dxgi", true).endsWith("[Software\\\\Wine\\\\DllOverrides]\n\"dxgi\"=\"native,builtin\"\n"));
        // Anti-cheat em qualquer canto do jogo bloqueia.
        criar(jogo + "/EasyAntiCheat/Settings.json", "{}");
        a = Ampliador::analisar(jogo);
        QVERIFY(!a.bloqueio.isEmpty() && !a.compativel());
    }

    void escreverEmOutrosProgramas()
    {
        // Um teclado ABNT2, resumido.
        Teclas::Mapa m{{'a', {38, false, false}}, {'A', {38, true, false}}, {' ', {65, false, false}}, {'/', {97, false, false}}, {0xe7, {47, false, false}}, {0xfe51, {34, false, false}}, {0xfe53, {48, false, false}},
                       {0x20ac, {26, false, true}}, {0xff0d, {36, false, false}}, {'o', {32, false, false}}};
        using L = QList<Teclas::Toque>;
        QCOMPARE(Teclas::para('A', m), (L{{38, true, false}}));
        QCOMPARE(Teclas::para(0xe7, m), (L{{47, false, false}}));                         // ç tem tecla própria
        QCOMPARE(Teclas::para(0xe1, m), (L{{34, false, false}, {38, false, false}}));      // á = ´ + a
        QCOMPARE(Teclas::para(0xf5, m), (L{{48, false, false}, {32, false, false}}));      // õ
        QCOMPARE(Teclas::para('~', m), (L{{48, false, false}, {65, false, false}}));
        QCOMPARE(Teclas::para(0xe2, m), (L{{38, false, false}}));                         // sem ^ no teclado: sai sem acento
        QCOMPARE(Teclas::para(0x20ac, m), (L{{26, false, true}}));
        QCOMPARE(Teclas::para('\n', m), (L{{36, false, false}}));
        QVERIFY(Teclas::para(0x4e2d, m).isEmpty());
        Kwin k;
        QSignalSpy s(&k, &Kwin::mudou);
        k.receber("Frente", {42.0, "{id}", "Firefox", "org.mozilla.firefox", "Pagina", true});
        QCOMPARE(k.frente().pid, 42);
        QCOMPARE(k.frente().classe, "Firefox");
        k.receber("Frente", {42, "{id}", "Firefox", "org.mozilla.firefox", "Pagina", true});
        k.receber("Outra", {1});
        QCOMPARE(s.count(), 1);
    }

    void catalogoDoRecompLauncher()
    {
        const QByteArray j = js("{'apps':[{'id':'zelda','name':'Zelda 64: Recompiled','game':'Majora','systems':['windows','linux'],'cover':'https://x/c.jpg','size':'28 MB'},"
            "{'id':'a','name':'Projeto A','game':'Mar','systems':['linux']},{'id':'b','name':'Projeto B','game':'Mar','systems':['windows'],'project_cover':'/p.jpg'},"
            "{'id':'mac','name':'So Mac','systems':['macos']},{'id':'logo','name':'Em breve','systems':['linux'],'soon':true},{'id':'../x','name':'Ruim','systems':['linux']}]}");
        QHash<QString, QString> sobre;
        const auto l = LojaRecomp::lerCatalogo(j, &sobre);
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[0].titulo, "Majora");
        QVERIFY(l[0].nativo && !l[2].nativo);
        QCOMPARE(l[1].titulo, "Mar (Projeto A)");
        QCOMPARE(l[2].capa, "https://recomplauncher.com/p.jpg");
        QCOMPARE(sobre["zelda"], "Zelda 64: Recompiled  •  28 MB");
        // Nome e capa mudam só no launcher.
        QTemporaryDir d;
        Biblioteca b(d.path());
        b.definirLojas([] { Item i; i.id = "recomp-zelda"; i.nome = "Majora"; i.origem = "recomp"; i.capa = "/original.png"; return QList<Item>{i}; });
        QVERIFY(b.ajustar("recomp-zelda", {{"nome", " A Máscara "}, {"capa", "/minha.png"}}));
        QCOMPARE(b.item("recomp-zelda")["nome"], "A Máscara");
        QCOMPARE(b.item("recomp-zelda")["nomeOriginal"], "Majora");
        QCOMPARE(b.jogos("todos", "mascara").size(), 1);
        Biblioteca outra(d.path());
        outra.definirLojas([] { Item i; i.id = "recomp-zelda"; i.nome = "Majora"; i.origem = "recomp"; i.capa = "/original.png"; return QList<Item>{i}; });
        QCOMPARE(outra.item("recomp-zelda")["capa"], "/minha.png");
        QVERIFY(outra.ajustar("recomp-zelda", {{"nome", ""}, {"capa", ""}}));
        QCOMPARE(outra.item("recomp-zelda")["nome"], "Majora");
        QCOMPARE(outra.item("recomp-zelda")["capa"], "/original.png");
    }

    void despedidaDaSteam()
    {
        QTemporaryDir d;
        const QString raiz = d.path() + "/.local/share/Steam", pedidos = d.path() + "/pedidos";
        QDir().mkpath(raiz + "/steamapps");
        criar(d.path() + "/bin/steam", "#!/bin/sh\necho \"$*\" >> " + pedidos.toUtf8() + "\n");
        QFile::setPermissions(d.path() + "/bin/steam", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray caminhos = qgetenv("PATH");
        qputenv("PATH", (d.path() + "/bin:").toUtf8() + caminhos);
        const auto volta = qScopeGuard([&] { qputenv("PATH", caminhos); });
        // Um processo chamado "steam", para ela contar como aberta.
        QVERIFY(QFile::copy(QStandardPaths::findExecutable("sleep"), d.path() + "/steam"));
        QProcess viva;
        viva.start(d.path() + "/steam", {"60"});
        QVERIFY(viva.waitForStarted());
        criar(d.path() + "/.steam/steam.pid", QByteArray::number(viva.processId()));
        Steam steam(d.path());
        QVERIFY(steam.aberta());
        Executor ex(&steam, QProcessEnvironment::systemEnvironment(), d.path() + "/dados", d.path() + "/estado");
        auto fechamentos = [&] { QFile f(pedidos); return f.open(QIODevice::ReadOnly) ? f.readAll().count("-shutdown") : 0; };
        auto manifesto = [&](int estado, int feito) { criar(raiz + "/steamapps/appmanifest_7.acf", "\"AppState\" { \"appid\" \"7\" \"name\" \"Sete\" \"StateFlags\" \"" + QByteArray::number(estado) + "\" \"BytesToDownload\" \"100\" \"BytesDownloaded\" \"" + QByteArray::number(feito) + "\" }"); };
        Despedida x(&steam, &ex);
        x.definirTempos(0, 0, 0, 900);
        QCOMPARE(x.largar(false), "fechou");
        QTRY_COMPARE(fechamentos(), 1);
        QVERIFY(!x.esperando());
        // Baixando: espera, e só fecha quando termina e os saves sossegam.
        manifesto(1026, 10);
        QCOMPARE(x.largar(false), "baixando");
        x.passo(); x.passo();
        QVERIFY(x.esperando());
        manifesto(4, 100);
        criar(raiz + "/logs/cloud_log.txt", "enviando");
        x.passo();
        QVERIFY(x.esperando());
        QFile nuvem(raiz + "/logs/cloud_log.txt");
        QVERIFY(nuvem.open(QIODevice::ReadWrite) && nuvem.setFileTime(QDateTime::currentDateTime().addSecs(-60), QFileDevice::FileModificationTime));
        nuvem.close();
        QTest::qWait(100);
        QCOMPARE(fechamentos(), 1);
        x.passo();
        QTRY_COMPARE(fechamentos(), 2);
        QVERIFY(!x.esperando());
        // Pediu para instalar e saiu antes de o download aparecer.
        QCOMPARE(x.largar(true), "fechando");
        QVERIFY(x.esperando());
        x.cancelar();                       // abriu a Steam de novo
        x.passo();
        QTest::qWait(100);
        QCOMPARE(fechamentos(), 2);
        // Download que não anda: desiste de esperar e deixa a Steam aberta.
        x.definirTempos(0, 0, 0, 0);
        manifesto(1026, 20);
        QCOMPARE(x.largar(false), "baixando");
        QTest::qWait(20);
        x.passo();
        QVERIFY(!x.esperando());
        QCOMPARE(fechamentos(), 2);
        // Abriu a janela de instalar e só voltou: fecha. Se confirmou, o download aparece em instantes e ela continua.
        x.definirTempos(0, 0, 0, 900);
        manifesto(4, 100);
        QCOMPARE(x.largar(true), "fechando");
        x.passo();
        QTRY_COMPARE(fechamentos(), 3);
        QSignalSpy ficou(&x, &Despedida::ficouBaixando);
        x.definirTempos(0, 60, 0, 900);
        QCOMPARE(x.largar(true), "fechando");
        manifesto(1026, 1);
        x.passo(); x.passo();
        QCOMPARE(ficou.count(), 1);
        QVERIFY(x.esperando());
        QCOMPARE(fechamentos(), 3);
        x.cancelar();
        viva.kill();
        viva.waitForFinished();
        x.definirTempos(0, 0, 0, 900);
        x.largar(true);
        x.passo();                          // já fechou sozinha
        QVERIFY(!x.esperando());
    }
    void sitesSoComCriptografia()
    {
        QTemporaryDir d;
        Site s(QProcessEnvironment::systemEnvironment(), d.path());
        QSignalSpy falhou(&s, &Site::falhou), sem(&s, &Site::semNavegador);
        for (const char *u : {"http://a.com", "file:///etc/passwd", "steam://run/1", "https://", "javascript:alert(1)"}) s.abrir(u, false);
        QCOMPARE(falhou.size(), 5);
        QVERIFY(!s.aberto());
        s.abrir("https://exemplo.com", false);     // nos testes não há a janela: cai no navegador comum
        QCOMPARE(sem.size(), 1);
        criar(d.path() + "/sites/x", "1");
        QVERIFY(s.temDados() && s.apagarDados() && !s.temDados());
    }
    void unidadesParaLigar()
    {
        using M = Unidades::Mascaras;
        QCOMPARE(Unidades::montar(24, {}), (M{7, 7, 7, 7}));
        QCOMPARE(Unidades::montar(28, {}), (M{15, 15, 7, 7}));
        QCOMPARE(Unidades::montar(34, {}), (M{31, 15, 15, 15}));
        QCOMPARE(Unidades::montar(40, {}), (M{31, 31, 31, 31}));
        const QVariantMap p{{"0.1.4", "ruim"}, {"1.0.3", "ruim"}, {"0.0.3", "bom"}};
        QCOMPARE(Unidades::montar(40, p), (M{31, 15, 23, 31}));
        QCOMPARE(Unidades::contar(Unidades::montar(36, p)), 36);
        QTemporaryDir d;
        const QString r = d.path() + "/raiz";
        Unidades u(d.path(), r);
        u.atualizar();
        QVERIFY(!u.ferramenta() && !u.salvas() && !u.interrompido() && u.maximo() == 40);
        const QString f = r + "/var/lib/cronos/cu/bc250-cu-live-manager";
        criar(f, "x");
        QFile::setPermissions(f, QFile::ReadOwner | QFile::ExeOwner);
        criar(r + "/proc/sys/kernel/random/boot_id", "b2\n");
        criar(r + "/etc/bc250-cu-live-manager.conf", "BC250_WGP_MASKS=0x1f,0x1f,0x1f,0x0f\n");
        criar(d.path() + "/bc250/cu/estado.json", js("{'fase':'par','boot':'b1','testando':'0.1.4','pares':{'0.1.4':'ruim'},'aprovadas':[31,15,31,31]}"));
        u.atualizar();
        QVERIFY(u.ferramenta() && u.interrompido());
        QCOMPARE(u.salvas(), 0);                // tabela gravada, mas o serviço está desligado
        QCOMPARE(u.aprovadas(), 38);
        QCOMPARE(u.maximo(), 38);
        QCOMPARE(u.ruins(), QStringList{"par 5 da fileira 2"});
        criar(r + "/etc/systemd/system/multi-user.target.wants/bc250-cu-live-manager.service", "x");
        criar(d.path() + "/bc250/cu/estado.json", js("{'fase':'par','boot':'b2'}"));
        u.atualizar();
        QVERIFY(!u.interrompido());             // ainda testando, no mesmo dia
        QCOMPARE(u.salvas(), 38);
        // O número na tela vem de quem mexeu por último.
        const QString g = r + "/sys/class/drm/card1/device";
        criar(g + "/vendor", "0x1002");
        criar(g + "/device", "0x13fe");
        criar(r + "/run/bc250-control-center/cu-live-state.json", js("{'schema':1,'boot_id':'b2','cu_active_cus':40,'cu_total_cus':40}"));
        QTest::qWait(15);
        criar(r + "/run/cronos/cu.json", js("{'schema':1,'boot_id':'b2','cu_active_cus':38,'cu_total_cus':40}"));
        QCOMPARE(Hardware(r).gpu()["unidades"].toInt(), 38);
        u.atualizar();
        QCOMPARE(u.lidas(), 38);
        QVERIFY(u.divergencias().isEmpty());
        // O serviço pode estar ligado por outro caminho do systemd. O que vale é estar ligado, e não onde.
        QVERIFY(QFile::remove(r + "/etc/systemd/system/multi-user.target.wants/bc250-cu-live-manager.service"));
        criar(r + "/etc/systemd/system/graphical.target.wants/bc250-cu-live-manager.service", "x");
        u.atualizar();
        QCOMPARE(u.salvas(), 38);
        // Ligou o PC e elas não vieram.
        QTest::qWait(15);
        criar(r + "/run/cronos/cu.json", js("{'boot_id':'b2','cu_active_cus':24}"));
        u.atualizar();
        QCOMPARE(u.divergencias().size(), 1);
        QCOMPARE(u.divergencias()[0].toMap()["salvo"].toInt(), 38);
        QCOMPARE(u.divergencias()[0].toMap()["real"].toInt(), 24);
        // Uma leitura de antes de reiniciar não diz nada.
        criar(r + "/run/cronos/cu.json", js("{'boot_id':'b1','cu_active_cus':24}"));
        u.atualizar();
        QVERIFY(!u.lidas() && u.divergencias().isEmpty());
        // Outro programa tirou o que nós salvamos.
        u.definirSalvas(40);
        u.atualizar();
        QCOMPARE(u.divergencias().size(), 1);
        // O que o serviço sabe dos pares vale mais que o arquivo antigo do usuário.
        criar(r + "/var/lib/cronos/cu.json", js("{'fase':'pronto','boot':'b2','pares':{'1.1.4':'ruim'}}"));
        u.atualizar();
        QCOMPARE(u.ruins(), QStringList{"par 5 da fileira 4"});
        // A tabela lida vai para onde o Control Center a procura, só se ele já foi usado aqui.
        criar(r + "/run/cronos/cu-tabela.txt", "| SE0.SH0 |");
        u.atualizar();
        QVERIFY(!QFile::exists(r + "/dados/bc250-control-center"));
        QDir().mkpath(r + "/dados/bc250-control-center");
        u.atualizar();
        QFile t(r + "/dados/bc250-control-center/Data/cu_dashboard_live.txt");
        QVERIFY(t.open(QIODevice::ReadOnly));
        QCOMPARE(t.readAll(), QByteArray("| SE0.SH0 |\n"));
    }
    void cursorEControle()
    {
        Cursor c;
        qApp->installEventFilter(&c);
        QWindow w;
        auto mexer = [&](int x, int y) { QMouseEvent e(QEvent::MouseMove, QPointF(x, y), QPointF(x, y), Qt::NoButton, Qt::NoButton, Qt::NoModifier); QCoreApplication::sendEvent(&w, &e); };
        QVERIFY(!qApp->overrideCursor());
        c.esconder(); c.esconder();
        QVERIFY(c.escondido() && qApp->overrideCursor() && qApp->overrideCursor()->shape() == Qt::BlankCursor);
        mexer(500, 400); mexer(500, 400); mexer(503, 401);       // a janela abriu embaixo do ponteiro; a mesa tremeu
        QVERIFY(c.escondido());
        mexer(520, 400);
        QVERIFY(!c.escondido() && !qApp->overrideCursor());
        c.esconder();
        QMouseEvent b(QEvent::MouseButtonPress, QPointF(5, 5), QPointF(5, 5), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&w, &b);
        QVERIFY(!c.escondido());
        // Com o controle movendo o ponteiro, ele fica à vista.
        c.esconder(); c.definirMouse(true);
        QVERIFY(!c.escondido());
        c.esconder();
        QVERIFY(!c.escondido());
        c.definirMouse(false); c.esconder();
        QVERIFY(c.escondido());

        // Desligar o controle: só o que está no Bluetooth
        QTemporaryDir d;
        const QString e7 = d.path() + "/class/input/event7/device", e8 = d.path() + "/class/input/event8/device", e9 = d.path() + "/class/input/event9/device";
        criar(e7 + "/uniq", "a4:ae:12:34:56:78\n"); criar(e7 + "/id/bustype", "0005\n");
        criar(e8 + "/uniq", "a4:ae:12:34:56:78\n"); criar(e8 + "/id/bustype", "0003\n");
        criar(e9 + "/uniq", "serie-1\n"); criar(e9 + "/id/bustype", "0005\n");
        QCOMPARE(Controle::enderecoDoSistema("/dev/input/event7", d.path()), QString("A4:AE:12:34:56:78"));
        QVERIFY(Controle::enderecoDoSistema("/dev/input/event8", d.path()).isEmpty());
        QVERIFY(Controle::enderecoDoSistema("/dev/input/event9", d.path()).isEmpty());
        QVERIFY(Controle::enderecoDoSistema("/dev/input/../../x", d.path()).isEmpty());
    }
    void sistemaInstalado()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/raiz", down = d.path() + "/Downloads", dados = d.path() + "/dados";
        // Outra distro: nada disto aparece
        criar(r + "/etc/os-release", "NAME=Bazzite\nID=bazzite\nVERSION_ID=45\n");
        criar(down + "/CronOS-Launcher-x86_64.AppImage", QByteArray("\x7f" "ELF\2\1\1\0AI\2", 11) + QByteArray(2 << 20, 'x'));
        { Atualizador a(dados, down, r); QVERIFY(!a.aoVivo() && !a.instalado() && a.versao().isEmpty() && a.arquivo().isEmpty()); }
        criar(r + "/etc/os-release", "NAME=\"CronOS\"\nID=cronos\nVERSION_ID=1.0\n");
        criar(r + "/etc/cronos/instalado", "{}");
        criar(r + "/proc/cmdline", "root=x mitigations=off quiet\n");
        QVERIFY(Atualizador::maisNova("1.10.0", "1.9.9") && !Atualizador::maisNova("1.3.0", "1.3.0") && !Atualizador::maisNova("1.2", "1.3.0"));
        Atualizador a(dados, down, r);
        QVERIFY(!a.usbComDefeito());
        criar(r + "/proc/cmdline", "root=x iommu=off mitigations=off\n");
        QVERIFY(Atualizador(dados, down, r).usbComDefeito());
        criar(r + "/proc/cmdline", "root=x amd_iommu=off mitigations=off\n");
        QVERIFY(!Atualizador(dados, down, r).usbComDefeito());
        QVERIFY(a.instalado() && !a.aoVivo() && a.semProtecoes() && !a.anterior());
        QCOMPARE(a.versao(), QString("1.0"));
        QCOMPARE(a.arquivo(), down + "/CronOS-Launcher-x86_64.AppImage");
        criar(r + "/var/lib/cronos/tem-anterior", "1");
        QVERIFY(a.anterior());
        // O arquivo não abre: nada muda, e nada sobra
        QSignalSpy t(&a, &Atualizador::trocou);
        auto trocar = [&] { t.clear(); a.trocar(); if (t.isEmpty()) t.wait(20000); return t.size() == 1 ? t[0] : QVariantList{false, "sem resposta"}; };
        QVERIFY(!trocar()[0].toBool());
        QVERIFY(!QFile::exists(dados + "/launcher") && !QFile::exists(dados + "/launcher.novo"));
        // Uma página salva no lugar do programa nem é considerada
        criar(down + "/CronOS-Launcher-x86_64.AppImage", QByteArray(2 << 20, '<'));
        a.procurar();
        QVERIFY(a.arquivo().isEmpty());
        // Pela ISO
        QDir().mkpath(r + "/run/archiso");
        Atualizador v(dados, down, r);
        QVERIFY(v.aoVivo() && !v.instalado() && v.arquivo().isEmpty());
    }
    void versaoNovaDoGithub()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/raiz", dados = d.path() + "/dados", base = "https://github.com/" REPOSITORIO "/releases/download/v99.0/", nome = "CronOS-Launcher-x86_64.AppImage";
        criar(r + "/etc/os-release", "NAME=\"CronOS\"\nID=cronos\nVERSION_ID=1.0\n");
        criar(r + "/etc/cronos/instalado", "{}");
        // Um programa que responde à pergunta da versão, do tamanho de um de verdade
        const QByteArray bom = "#!/bin/sh\necho 'cronos-launcher 99.0'\nexit 0\n" + QByteArray(2 << 20, '#');
        const QString soma = QCryptographicHash::hash(bom, QCryptographicHash::Sha256).toHex();
        auto lista = [&](const QString &tag, const QString &n, const QString &url, const QString &dig, const QString &extra = {}) {
            return QString("{%1\"tag_name\":\"%2\",\"body\":\"Novidades\",\"assets\":[{\"name\":\"outro.txt\"},{\"name\":\"%3\",\"browser_download_url\":\"%4\",\"digest\":\"%5\",\"size\":%6}]}").arg(extra, tag, n, url, dig).arg(bom.size()).toUtf8(); };
        QCOMPARE(Atualizador::escolher(lista("v99.0", nome, base + nome, "sha256:" + soma), "1.4.2")["versao"].toString(), "99.0");
        QVERIFY(Atualizador::escolher(lista("v1.4.2", nome, base + nome, "sha256:" + soma), "1.4.2").isEmpty());
        QVERIFY(Atualizador::escolher(lista("v1.4.1", nome, base + nome, "sha256:" + soma), "1.4.2").isEmpty());
        QVERIFY(Atualizador::escolher(lista("v99.0", nome, base + nome, ""), "1.4.2").isEmpty());
        QVERIFY(Atualizador::escolher(lista("v99.0", "Outro.AppImage", base + nome, "sha256:" + soma), "1.4.2").isEmpty());
        QVERIFY(Atualizador::escolher(lista("v99.0", nome, "https://github.com/outra/pessoa/releases/download/v99.0/" + nome, "sha256:" + soma), "1.4.2").isEmpty());
        QVERIFY(Atualizador::escolher(lista("v99.0", nome, base + nome, "sha256:" + soma, "\"prerelease\":true,"), "1.4.2").isEmpty());
        QVERIFY(Atualizador::escolher("<html>", "1.4.2").isEmpty());

        QTcpServer s;
        QVERIFY(s.listen(QHostAddress::LocalHost));
        QByteArray corpo = bom;
        connect(&s, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *c = s.nextPendingConnection();
            connect(c, &QTcpSocket::readyRead, c, [&, c] { c->readAll(); c->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(corpo.size()) + "\r\n\r\n" + corpo); c->disconnectFromHost(); });
            connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
        });
        criar(d.path() + "/lista.json", lista("v99.0", nome, base + nome, "sha256:" + soma));
        Atualizador a(dados, d.path() + "/Downloads", r);
        a.definirEndereco([&](const QString &u) { return u.contains("api.github.com") ? d.path() + "/lista.json" : QString("http://127.0.0.1:%1/x").arg(s.serverPort()); });
        QSignalSpy p(&a, &Atualizador::procurou), t(&a, &Atualizador::trocou);
        a.procurarNaInternet();
        QVERIFY(p.size() == 1 && p[0][0].toBool());
        QCOMPARE(a.nova()["versao"].toString(), "99.0");
        auto baixar = [&] { t.clear(); a.baixarNova(); if (t.isEmpty()) t.wait(20000); return t.size() == 1 ? t[0] : QVariantList{false, "sem resposta"}; };
        // Mexeram no arquivo no caminho: apagado, e nada muda
        corpo[40] = '!';
        QVERIFY(!baixar()[0].toBool());
        QVERIFY(!QFile::exists(dados + "/launcher") && !QFile::exists(dados + "/launcher.parte") && a.baixado() == -1);
        corpo = bom + "x";
        QVERIFY(!baixar()[0].toBool());
        corpo = bom;
        const QVariantList ok = baixar();
        QVERIFY2(ok[0].toBool(), qPrintable(ok[1].toString()));
        QCOMPARE(ok[1].toString(), "99.0");
        QVERIFY(QFileInfo(dados + "/launcher/CronOS-Launcher.AppImage").isExecutable() && !QFile::exists(dados + "/launcher.parte") && a.nova().isEmpty());
        QFile v(dados + "/launcher/versao");
        QVERIFY(v.open(QIODevice::ReadOnly) && v.readAll() == "99.0\n");
    }
    void versaoNovaDosJogos()
    {
        QTemporaryDir d;
        const Recomp::Ficha f{"", "", "", "", "v2.0", "v2.1"};
        auto tem = [&](const char *j) { return Recomp::temVersaoNova(QJsonDocument::fromJson(js(j)).object(), f, d.path()); };
        QVERIFY(tem("{'tag':'v2.0','repo':'a/b'}"));                          // a de Linux é a 2.1
        QVERIFY(!tem("{'tag':'2.1','repo':'a/b'}") && !tem("{'tag':'v3.0','repo':'a/b'}"));
        QVERIFY(tem("{'tag':'v1.9','repo':'a/b','proton':true}") && !tem("{'tag':'v2.0','repo':'a/b','proton':true}"));
        QVERIFY(!tem("{'tag':'v1.0','repo':'a/b','pinned':true}") && !tem("{'tag':'v1.0','repo':'a/b','local':true}") && !tem("{'tag':'v1.0'}") && !tem("{'repo':'a/b'}"));
        QVERIFY(!tem("{'tag':'nightly-680','repo':'a/b'}"));                  // não dá para comparar
        criar(d.path() + "/cache/releases/a__b.json", js("[{'tag_name':'v2.1'},{'tag_name':'nightly-680'},{'tag_name':'v9.9'}]"));
        QVERIFY(tem("{'tag':'nightly-680','repo':'a/b'}"));                   // a lista do projeto diz a ordem
        QVERIFY(tem("{'tag':'v9.9','repo':'a/b'}"));
    }
    void protecaoDeTemperatura()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/raiz", e = r + "/run/cronos/temperatura.json";
        QDir().mkpath(r + "/run/cronos");
        criar(r + "/etc/cronos/temperatura.json", "{\"ligada\": true, \"limite\": 90}");
        Temperatura t(d.path() + "/estado", r);
        QVERIFY(t.ligada() && t.limite() == 90 && t.fase().isEmpty() && t.desligou().isEmpty());
        QSignalSpy m(&t, &Temperatura::mudou);
        auto dizer = [&](const QByteArray &x) { criar(e + ".novo", x); QFile::remove(e); QFile::rename(e + ".novo", e); };
        dizer("{\"fase\":\"alerta\",\"graus\":91,\"quem\":\"GPU\",\"faltam\":0,\"reduzido\":false}");
        QTRY_COMPARE(t.fase(), QString("alerta"));
        QCOMPARE(t.graus(), 91);
        dizer("{\"fase\":\"desligando\",\"graus\":92,\"quem\":\"GPU\",\"faltam\":118,\"reduzido\":true}");
        QTRY_COMPARE(t.fase(), QString("desligando"));
        QVERIFY(t.faltam() == 118 && t.reduzido());
        QFile::remove(e);
        QTRY_VERIFY(t.fase().isEmpty());
        // Desligou por calor: avisa uma vez
        criar(r + "/var/lib/cronos/desligou-por-calor", "{\"graus\": 93, \"quem\": \"GPU\", \"limite\": 90}");
        QVERIFY(t.desligou().contains("93"));
        QVERIFY(t.desligou().isEmpty());
    }
    void temasDeEpoca()
    {
        for (const char *t : {"nucleo", "laminas", "cinza", "cristal", "onda"}) {
            QVERIFY(Fundos::tem(t));
            const QImage a = Arte::fundo({320, 180}, t), b = Arte::fundo({320, 180}, "noite");
            QVERIFY(a.size() == QSize(320, 180) && a != b);
            for (const char *s : {"mover", "selecionar"}) {
                const auto w = Efeitos::lerWav(QString(":/sons/%1-%2.wav").arg(t, s));
                QVERIFY2(w.size() > 4000 && w.size() < 48000 * 2, t);
            }
        }
        QVERIFY(!Fundos::tem("noite"));
        // A fita anda em volta: metade dela é igual à outra metade.
        const QImage f = Fundos::peca("fita1", {800, 100});
        for (int x = 0; x < 400; x += 7) for (int y = 0; y < 100; y += 9) QVERIFY(qAbs(qAlpha(f.pixel(x, y)) - qAlpha(f.pixel(x + 400, y))) < 12);
        for (const char *p : {"anel1", "anel2", "brasa", "faixa1", "faixa3", "bloco2"}) {
            const QImage i = Fundos::peca(p, {200, 200});
            bool algo = false;
            for (int y = 0; y < 200; ++y) for (int x = 0; x < 200; ++x) algo |= qAlpha(i.pixel(x, y)) > 40;
            QVERIFY2(algo && qAlpha(i.pixel(0, 199)) < 60, p);
        }
        Efeitos e;                       // sem saída de som, só não pode falhar
        e.definirTema("cinza"); e.definirTema("nao-existe"); e.definirTema("");
    }
    void memoriaSwap()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/raiz";
        criar(r + "/proc/meminfo", "MemTotal:       16000000 kB\n");
        criar(r + "/proc/sys/vm/swappiness", "150\n");
        criar(r + "/proc/swaps", "Filename\tType\tSize\tUsed\tPriority\n/dev/zram0 partition 8000000 1024 100\n/var/swap/cronos file 8388604 0 10\n/dev/sda3 partition 2000000 0 -2\n");
        Memoria m(r);
        m.atualizar();
        QCOMPARE(m.swaps().size(), 3);
        QCOMPARE(m.arquivoGb(), 8);
        QCOMPARE(m.zram(), 50);
        QCOMPARE(m.uso(), 150);
        QVERIFY(!m.temGerador());
        // Compactação: a que está em uso, e as que dá para escolher
        QVERIFY(m.compressao().isEmpty() && m.compressoes().isEmpty());
        criar(r + "/sys/block/zram0/comp_algorithm", "lzo-rle lzo lz4 lz4hc [zstd] deflate 842\n");
        m.atualizar();
        QCOMPARE(m.compressao(), QString("zstd"));
        QCOMPARE(m.compressoes(), (QStringList{"lz4", "zstd"}));
        criar(r + "/sys/block/zram0/comp_algorithm", "[lzo-rle] lzo lz4hc\n");
        m.atualizar();
        QVERIFY(m.compressoes().isEmpty());
        criar(r + "/proc/swaps", "Filename\tType\tSize\tUsed\tPriority\n");
        m.atualizar();
        QVERIFY(m.compressao().isEmpty() && m.swaps().isEmpty() && m.zram() == 0 && m.arquivoGb() == 0);
        // Salvo antes, mas o sistema voltou atrás ao ligar: diz o que e por quê.
        QVERIFY(m.divergencias().isEmpty());
        criar(r + "/proc/sys/vm/swappiness", "180\n");
        criar(r + "/proc/cmdline", "quiet systemd.zram=0 zswap.enabled=1\n");
        criar(r + "/etc/systemd/zram-generator.conf", "# Criado pelo CronOS\n[zram0]\nzram-size = ram * 25 / 100\n");
        criar(r + "/etc/sysctl.d/99-cronos-memoria.conf", "# Criado pelo CronOS\nvm.swappiness = 150\n");
        criar(r + "/etc/sysctl.d/99-bc250-swappiness.conf", "vm.swappiness = 180\n");
        criar(r + "/etc/sysctl.d/99-swappiness.conf", "vm.swappiness=180\n");
        m.atualizar();
        QCOMPARE(m.divergencias().size(), 2);
        QCOMPARE(m.divergencias()[0].toMap()["salvo"].toInt(), 25);
        QVERIFY(m.divergencias()[0].toMap()["motivo"].toString().contains("systemd.zram=0"));
        QCOMPARE(m.divergencias()[1].toMap()["salvo"].toInt(), 150);
        QVERIFY(m.divergencias()[1].toMap()["motivo"].toString().contains("/etc/sysctl.d/99-swappiness.conf"));
        criar(r + "/etc/sysctl.d/zz-cronos-memoria.conf", "# Criado pelo CronOS\nvm.swappiness = 150\n");
        criar(r + "/etc/systemd/system/cronos-zram.service", "# Criado pelo CronOS\n# porcento 25\n");
        criar(r + "/proc/sys/vm/swappiness", "150\n");
        criar(r + "/proc/swaps", "Filename\tType\tSize\tUsed\tPriority\n/dev/zram0 partition 4000000 0 100\n");
        m.atualizar();
        QVERIFY(m.divergencias().isEmpty());
    }
    void recompLauncherFacil()
    {
        QTemporaryDir d;
        qunsetenv("XDG_DATA_HOME");
        const QByteArray bom = QByteArray("\x7f" "ELF\2\1\1\0AI\2", 11) + QByteArray(2 << 20, 'x');
        const auto livre = QFile::ReadOwner | QFile::WriteOwner;
        QString parado;
        QVERIFY(Recomp::achar(d.path(), &parado).isEmpty() && parado.isEmpty());
        // Como o navegador deixa: sem permissão. Pela metade ainda não serve.
        const QString a = d.path() + "/Downloads/recomp-launcher_0.95_amd64.AppImage";
        criar(a, "metade");
        QFile::setPermissions(a, livre);
        QVERIFY(Recomp::achar(d.path(), &parado).isEmpty() && parado.isEmpty());
        Rede rede;
        Recomp r(d.path());
        r.definirRede(&rede, d.path() + "/dados/recomplauncher.json");
        QVERIFY(!r.instalado() && r.parado().isEmpty());
        criar(a, bom);
        QFile::setPermissions(a, livre);
        r.atualizar();
        QCOMPARE(r.parado(), a);
        QVERIFY(!r.instalado() && !QFileInfo(a).isExecutable());        // nada muda sem a pessoa pedir
        QCOMPARE(r.usar(a), QString());
        QVERIFY(r.instalado() && r.programa() == a && QFileInfo(a).isExecutable() && r.parado().isEmpty());
        // Uma pasta qualquer, com qualquer nome: fica anotado
        const QString b = d.path() + "/SSD/coisas/meu.AppImage";
        criar(b, bom);
        QCOMPARE(r.usar(b), QString());
        QCOMPARE(r.programa(), b);
        { Recomp o(d.path()); o.definirRede(&rede, d.path() + "/dados/recomplauncher.json"); QCOMPARE(o.programa(), b); }
        QFile::remove(b);
        r.atualizar();
        QCOMPARE(r.programa(), a);
        criar(b, "<html>");
        QVERIFY(!r.usar(b).isEmpty() && !r.usar("/nao/existe").isEmpty() && r.programa() == a);
        QDir().mkpath(d.path() + "/Downloads/sub");
        QVERIFY(QFile::rename(a, d.path() + "/Downloads/sub/RecompLauncher.appimage"));
        r.atualizar();
        QCOMPARE(r.programa(), d.path() + "/Downloads/sub/RecompLauncher.appimage");

        // A escolha da versão
        const QString soma = QCryptographicHash::hash(bom, QCryptographicHash::Sha256).toHex(), base = "https://github.com/elripalda/RecompLauncher/releases/download/v2/";
        auto lista = [&](const QString &nome, const QString &url, const QString &dig, qint64 n) {
            return QString("[{\"draft\":true,\"tag_name\":\"v9\",\"assets\":[]},{\"tag_name\":\"v2\",\"prerelease\":true,\"assets\":[{\"name\":\"x_aarch64.AppImage\",\"browser_download_url\":\"%1x\",\"digest\":\"sha256:%2\",\"size\":%3},"
                           "{\"name\":\"%4\",\"browser_download_url\":\"%5\",\"digest\":\"%6\",\"size\":%3}]}]").arg(base, soma).arg(n).arg(nome, url, dig).toUtf8(); };
        const QString nome = "RecompLauncher_2_amd64.AppImage";
        QCOMPARE(Recomp::escolher(lista(nome, base + nome, "sha256:" + soma, bom.size())).url, base + nome);
        QVERIFY(Recomp::escolher(lista(nome, "https://github.com/outro/x/releases/download/v2/" + nome, "sha256:" + soma, bom.size())).url.isEmpty());
        QVERIFY(Recomp::escolher(lista(nome, base + nome, "", bom.size())).url.isEmpty());
        QVERIFY(Recomp::escolher(lista("../" + nome, base + nome, "sha256:" + soma, bom.size())).url.isEmpty());
        QVERIFY(Recomp::escolher("<html>").url.isEmpty());

        // O download
        QTcpServer s;
        QVERIFY(s.listen(QHostAddress::LocalHost));
        QByteArray corpo = bom;
        connect(&s, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *c = s.nextPendingConnection();
            connect(c, &QTcpSocket::readyRead, c, [&, c] { c->readAll(); c->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(corpo.size()) + "\r\n\r\n" + corpo); c->disconnectFromHost(); });
        });
        r.definirEndereco([&](const QString &u) { return u.contains("api.github") ? d.path() + "/lista.json" : QString("http://127.0.0.1:%1/x").arg(s.serverPort()); });
        QSignalSpy fim(&r, &Recomp::baixou);
        auto baixar = [&] { fim.clear(); r.baixar(); if (fim.isEmpty()) fim.wait(15000); if (!fim.isEmpty()) qInfo() << fim[0][1]; return fim.size() == 1 && fim[0][0].toBool(); };
        QVERIFY(!baixar());                                             // sem resposta
        criar(d.path() + "/lista.json", lista(nome, base + nome, "sha256:" + soma, bom.size()));
        corpo[500] = 'y';
        QVERIFY(!baixar());                                             // soma errada
        corpo = bom + "a mais";
        QVERIFY(!baixar());
        const QString ap = d.path() + "/Applications";
        QCOMPARE(QDir(ap).entryList(QDir::Files | QDir::Hidden), QStringList());
        corpo = bom;
        QVERIFY(baixar());
        QCOMPARE(r.programa(), ap + '/' + nome);
        QVERIFY(QFileInfo(r.programa()).isExecutable() && r.baixa().isEmpty());
        QCOMPARE(QDir(ap).entryList(QDir::Files | QDir::Hidden), QStringList{nome});
    }
    void licencasDaSteam()
    {
        auto n32 = [](quint32 v) { QByteArray b(4, 0); qToLittleEndian(v, b.data()); return b; };
        auto lic = [&](quint32 id, const QList<quint32> &apps, bool nova) {
            QByteArray b = n32(id) + QByteArray(20, 'h') + n32(5) + (nova ? QByteArray(8, 't') : QByteArray());
            b += QByteArray(1, 0) + QByteArray::number(id) + '\0' + "\x02packageid" + '\0' + n32(id) + "\x07" "big" + '\0' + QByteArray(8, 1) + '\0' + "AppIDs" + '\0';
            for (qsizetype i = 0; i < apps.size(); ++i) b += "\x02" + QByteArray::number(i) + '\0' + n32(apps[i]);
            b += "\x08" + QByteArray(1, 0) + "depotids" + '\0' + "\x02" "0" + '\0' + n32(777) + "\x08" + "\x01" "nome" + '\0' + "x" + '\0' + "\x08\x08";
            return b;
        };
        for (const bool nova : {false, true}) {
            const QByteArray t = n32(nova ? 0x06565528 : 0x06565527) + n32(1) + lic(0, {7}, nova) + lic(10, {220, 400}, nova) + lic(11, {620}, nova);
            QCOMPARE(ContaSteam::lerLicencas(t + n32(0xffffffff)), (QSet<quint32>{220, 400, 620}));
            QCOMPARE(ContaSteam::lerLicencas(t.left(t.size() - 20)), (QSet<quint32>{220, 400}));          // cortado: fica o que deu para ler
        }
        QVERIFY(ContaSteam::lerLicencas("nada").isEmpty() && ContaSteam::lerLicencas(n32(0x06565599) + n32(1) + lic(10, {220}, true)).isEmpty());
        // No disco: só com uma conta neste PC
        QTemporaryDir d;
        criar(d.path() + "/appcache/packageinfo.vdf", n32(0x06565528) + n32(1) + lic(10, {220, 400}, true) + n32(0xffffffff));
        QDir().mkpath(d.path() + "/userdata/123/config");
        QDir().mkpath(d.path() + "/userdata/0");
        QCOMPARE(ContaSteam::locais(d.path(), "123"), (QSet<quint32>{220, 400}));
        QDir().mkpath(d.path() + "/userdata/456");
        QVERIFY(ContaSteam::locais(d.path(), "123").isEmpty());
    }
    void steamEmJanela()
    {
        QProcessEnvironment e;
        e.insert("XDG_CURRENT_DESKTOP", "gamescope");
        e.insert("GAMESCOPE_WAYLAND_DISPLAY", "gamescope-0");
        QCOMPARE(Executor::ambienteDaSteam(e).value("XDG_CURRENT_DESKTOP"), "KDE");
        QCOMPARE(Executor::ambienteDaSteam(e).value("GAMESCOPE_WAYLAND_DISPLAY"), "gamescope-0");        // os jogos ainda precisam dela
        e.insert("XDG_CURRENT_DESKTOP", "GNOME");
        QCOMPARE(Executor::ambienteDaSteam(e).value("XDG_CURRENT_DESKTOP"), "GNOME");
    }
    void jogosDoRecompLauncher()
    {
        QTemporaryDir d;
        qunsetenv("XDG_DATA_HOME");
        const QString p = d.path() + "/.local/share/com.recomplauncher.app", ap = d.path() + "/Applications/RecompLauncher_0_90_0-beta_70_amd64.appimage";
        QDir().mkpath(d.path() + "/jogos/z");
        criar(p + "/library.json", ("{\"format\":3,\"installed\":{\"zelda\":{\"id\":\"zelda\",\"name\":\"Zelda Recompilado\",\"path\":\"" + d.path() + "/jogos/z\",\"last_played\":1700000000,\"played_secs\":3600,\"tag\":\"v1\"},"
              "\"sumiu\":{\"id\":\"sumiu\",\"name\":\"X\",\"path\":\"/nao/existe\"},\"mau\":{\"id\":\"a; rm -rf\",\"name\":\"Y\",\"path\":\"" + d.path() + "/jogos/z\"}}}").toUtf8());
        criar(p + "/account.json", js("{'token':'SEGREDO','user':{'uid':'1','username':'Fulano'}}"));
        criar(p + "/cache/pc-catalog.json", js("{'apps':[{'id':'zelda','cover':'/media/pc-z-cover.jpg','project_hero':'https://recompstore.com/h.jpg'}]}"));
        QVERIFY(Recomp(d.path()).itens().isEmpty());        // sem o programa, não há como abrir
        criar(ap, "x");
        QFile::setPermissions(ap, QFile::ReadOwner | QFile::ExeOwner);
        Recomp r(d.path());
        QVERIFY(r.instalado());
        QCOMPARE(r.usuario(), "Fulano");
        QCOMPARE(r.itens().size(), 1);
        const Item i = r.itens()[0];
        QCOMPARE(i.id, "recomp-zelda");
        QCOMPARE(i.arquivo, ap);
        QCOMPARE(i.argumentos, "--play zelda");
        QCOMPARE(i.segundos, 3600);
        QCOMPARE(i.capa, "https://recomplauncher.com/media/pc-z-cover.jpg");
        QCOMPARE(i.heroi, "https://recompstore.com/h.jpg");
        // O nome do jogo e a capa que faltam na lista dele vêm do catálogo do launcher, pelo código ou pelo nome do projeto.
        QCOMPARE(i.nome, "Zelda Recompilado");
        criar(p + "/library.json", ("{\"format\":3,\"installed\":{\"local-9\":{\"id\":\"local-9\",\"name\":\"Longshot\",\"path\":\"" + d.path() + "/jogos/z\"},\"shipwright\":{\"id\":\"shipwright\",\"name\":\"Ship of Harkinian\",\"game\":\"The Legend of Zelda: Ocarina of Time\",\"path\":\"" + d.path() + "/jogos/z\"},"
              "\"zelda\":{\"id\":\"zelda\",\"name\":\"Zelda Recompilado\",\"path\":\"" + d.path() + "/jogos/z\",\"last_played\":1700000000,\"played_secs\":3600}}}").toUtf8());
        criar(d.path() + "/nosso.json", js("{'apps':[{'id':'longshot','name':'Longshot','game':'The Legend of Zelda: Ocarina of Time','project_grid':'https://recompstore.com/l.jpg'},{'id':'zelda','name':'x','game':'Multi Game Package'}]}"));
        r.definirCatalogo(d.path() + "/nosso.json");
        QCOMPARE(r.itens().size(), 3);
        QCOMPARE(r.itens()[0].nome, "The Legend of Zelda: Ocarina of Time (Longshot)");
        QCOMPARE(r.itens()[0].capa, "https://recompstore.com/l.jpg");
        QCOMPARE(r.itens()[1].nome, "The Legend of Zelda: Ocarina of Time (Ship of Harkinian)");
        QCOMPARE(r.itens()[2].nome, "Zelda Recompilado");
        QVERIFY(r.semFicha() == QStringList{"zelda"});
        // Como o catálogo é de verdade: o Longshot não fica no GitHub e vem na segunda lista, por versão.
        const QByteArray real = js("{'catalogVersion':1,'apps':[{'id':'zelda','name':'x','game':'Zelda 1'}],'apps_min':[{'min':'0.90.0-beta.43','apps':[{'id':'longshot','name':'Longshot','host':'forgejo','game':'The Legend of Zelda: Ocarina of Time',"
            "'cover':'https://recompstore.com/media/pc-longshot-cover-1a.jpg','systems':['windows','linux']},{'id':'zelda','name':'repetido','game':'errado'}]}]}");
        criar(d.path() + "/nosso.json", real);
        criar(p + "/library.json", ("{\"installed\":{\"longshot\":{\"id\":\"longshot\",\"name\":\"Longshot\",\"path\":\"" + d.path() + "/jogos/z\"}}}").toUtf8());
        QTest::qWait(1100);                              // o catálogo é relido pela data do arquivo
        criar(d.path() + "/nosso.json", real + " ");
        r.atualizar();
        QCOMPARE(r.itens()[0].nome, "The Legend of Zelda: Ocarina of Time");
        QCOMPARE(r.itens()[0].capa, "https://recompstore.com/media/pc-longshot-cover-1a.jpg");
        QVERIFY(r.semFicha().isEmpty());
        QCOMPARE(LojaRecomp::lerCatalogo(real).size(), 1);      // o "x" não diz o sistema
        QCOMPARE(LojaRecomp::lerCatalogo(real)[0].titulo, "The Legend of Zelda: Ocarina of Time");
        {   // Um "Longshot" guardado antes, ao editar, não esconde o nome certo. Um nome escolhido, sim.
            Biblioteca lb(d.path() + "/dados-l");
            lb.definirLojas([&] { return r.itens(); });
            QVERIFY(lb.ajustar("recomp-longshot", {{"nome", "Longshot"}}));
            QCOMPARE(lb.item("recomp-longshot")["nome"].toString(), "The Legend of Zelda: Ocarina of Time");
            QVERIFY(lb.ajustar("recomp-longshot", {{"nome", "Zelda OoT"}}));
            QCOMPARE(lb.item("recomp-longshot")["nome"].toString(), "Zelda OoT");
        }
        // Nem o catálogo tem: a página do jogo no site dele.
        const Recomp::Ficha pg = Recomp::lerPagina(QStringLiteral("<html><head><title>Longshot \u2014 PC recomp of The Legend of Zelda: Ocarina of Time &amp; mais \u00b7 RecompLauncher</title><meta property=\"og:image\" content=\"https://recomplauncher.com/og/pc/longshot.jpg?v=1\"></head>"
            "<img src=\"https://recompstore.com/media/pc-longshot-cover-0a1b2c.webp\">"), "longshot");
        QCOMPARE(pg.projeto, "Longshot");
        QCOMPARE(pg.jogo, "The Legend of Zelda: Ocarina of Time & mais");
        QCOMPARE(pg.capa, "https://recompstore.com/media/pc-longshot-cover-0a1b2c.webp");
        QCOMPARE(pg.heroi, "https://recomplauncher.com/og/pc/longshot.jpg?v=1");
        QVERIFY(Recomp::lerPagina("<title>404</title>", "x").jogo.isEmpty());
        // Nome e capa escolhidos lá, e um jogo adicionado por link.
        criar(d.path() + "/capa.jpg", "x");
        criar(p + "/my-recomps.json", js("[{'id':'gh-a-b','name':'B Recomp','game':'Jogo B','cover':'https://x.com/b.jpg'}]"));
        criar(p + "/library.json", ("{\"settings\":{\"ui\":{\"names\":{\"longshot\":\"Meu Zelda\"}}},\"installed\":{\"longshot\":{\"id\":\"longshot\",\"name\":\"Longshot\",\"cover_file\":\"" + d.path() + "/capa.jpg\",\"path\":\"" + d.path() + "/jogos/z\"},"
              "\"gh-a-b\":{\"id\":\"gh-a-b\",\"name\":\"B Recomp\",\"path\":\"" + d.path() + "/jogos/z\"}}}").toUtf8());
        r.atualizar();
        QCOMPARE(r.itens()[0].nome, "Jogo B");
        QCOMPARE(r.itens()[1].nome, "Meu Zelda");
        QCOMPARE(r.itens()[1].capa, d.path() + "/capa.jpg");
        criar(p + "/library.json", ("{\"installed\":{\"a\":{\"id\":\"a\",\"path\":\"" + d.path() + "/jogos/z\"},\"b\":{\"id\":\"b\",\"path\":\"" + d.path() + "/jogos/z\"},\"zelda\":{\"id\":\"zelda\",\"path\":\"" + d.path() + "/jogos/z\",\"played_secs\":3600}}}").toUtf8());
        QFile::remove(p + "/my-recomps.json");
        r.atualizar();
        Biblioteca b(d.path() + "/dados");
        b.definirLojas([&] { return r.itens(); });
        QCOMPARE(b.jogos("recomp", "").size(), 3);
        QVERIFY(b.alternarFavorito("recomp-zelda") && b.registrarUso("recomp-zelda", 1800000000000, 60));
        QCOMPARE(b.item("recomp-zelda")["segundos"].toInt(), 3600);
        QCOMPARE(b.item("recomp-zelda")["argumentos"].toString(), "--play zelda");
        QVERIFY(b.item("recomp-zelda")["favorito"].toBool());
        QCOMPARE(b.item("recomp-zelda")["ultimoUso"].toLongLong(), 1800000000000);
    }
    void visualPersonalizado()
    {
        const QSize t(64, 36);
        const QImage noite = Arte::fundo(t), preto = Arte::fundo(t, "preto"), violeta = Arte::fundo(t, "violeta");
        QCOMPARE(Arte::fundo(t, "nao-existe"), noite);
        QVERIFY(noite != violeta && preto.pixel(60, 30) == qRgb(0, 0, 0));
        QTemporaryDir d;
        QImage foto(200, 100, QImage::Format_RGB32);
        foto.fill(Qt::red);
        foto.save(d.path() + "/f.png");
        const QImage c = Arte::foto(d.path() + "/f.png", {40, 40});
        QCOMPARE(qAlpha(c.pixel(0, 0)), 0);
        QCOMPARE(c.pixelColor(20, 20), QColor(Qt::red));
        QVERIFY(Arte::foto("/nao/existe", {40, 40}).isNull());
    }
    void nomesQueCombinam()
    {
        QVERIFY(Biblioteca::combina("Marvel\u2019s Spider-Man Remastered", "spider man"));
        QVERIFY(Biblioteca::combina("Marvel's Spider-Man 2", "spiderman 2"));
        QVERIFY(Biblioteca::combina("Assassin\u2019s Creed\u00ae II", "assassins creed 2"));
        QVERIFY(Biblioteca::combina("Grand Theft Auto IV", "auto grand"));
        QVERIFY(Biblioteca::combina("Pok\u00e9mon", "pokemon"));
        QVERIFY(Biblioteca::combina("Qualquer", ""));
        QVERIFY(Biblioteca::combina("Cidade de Vidro", "vi") && Biblioteca::combina("Final 6", "vi") && Biblioteca::combina("Civilization VI", "6"));
        QVERIFY(!Biblioteca::combina("Resident Evil 4", "resident evil 5"));
        QVERIFY(!Biblioteca::combina("Portal", "portal 2"));
    }
    void buscaCompletaDaSteam()
    {
        // Trecho de uma resposta real da Steam: um jogo com desconto, um sem preço ainda e um pacote (que fica de fora).
        const QString h = QString::fromUtf8(js("<a href='https://store.steampowered.com/app/304240/' data-ds-appid='304240' data-ds-itemkey='App_304240' class='search_result_row'><div class='search_capsule'><img src='https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/304240/capsule_231x87.jpg?t=1' ></div><span class='title'>Resident Evil &amp; Cia</span><span class='platform_img win'></span><span class='platform_img linux'></span><div class='x' data-price-final='2225'><div class='discount_original_price'>R$89,00</div><div class='discount_final_price'>R$22,25</div></div></a> "
            "<a href='x' data-ds-itemkey='App_4824610'><span class='title'>Resident Evil Veronica</span><div data-price-final='0'></div></a>"
            "<a href='y' data-ds-itemkey='App_570'><span class='title'>Dota 2</span><div data-price-final='0'><div class='discount_final_price free'>Gratuito</div></div></a>"
            "<a href='z' data-ds-itemkey='Sub_1252652'><span class='title'>Pacote</span></a>"));
        const auto l = Vitrine::lerSteamCompleta({{"success", 1}, {"results_html", h}});
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[0].toMap()["nome"].toString(), "Resident Evil & Cia");
        QCOMPARE(l[0].toMap()["id"].toString(), "304240");
        QVERIFY(l[0].toMap()["preco"].toString().contains("22,25"));
        QCOMPARE(l[0].toMap()["cheio"].toString(), "R$89,00");
        QVERIFY(l[0].toMap()["nativo"].toBool());
        QCOMPARE(l[1].toMap()["preco"].toString(), "Ver na loja");
        QCOMPARE(l[2].toMap()["preco"].toString(), QString::fromUtf8("Gr\u00e1tis"));
    }
    void buscaDaEpic()
    {
        const auto o = QJsonDocument::fromJson(js("{'data':{'Catalog':{'searchStore':{'elements':[{'title':'Alan Wake 2','id':'a7','productSlug':'alan-wake-2/home','keyImages':[{'type':'heroCarouselVideo','url':'com.epicgames.video://x'},{'type':'OfferImageWide','url':'https://cdn1.epicgames.com/w'}],'catalogNs':{'mappings':[{'pageSlug':'alan-wake-2'}]},'price':{'totalPrice':{'discountPrice':6750,'originalPrice':22500,'currencyCode':'BRL'}}},"
            "{'title':'Outro','id':'b','productSlug':null,'urlSlug':'outro','keyImages':[],'catalogNs':{'mappings':[]},'effectiveDate':'2099-01-01T00:00:00.000Z','price':{'totalPrice':{'discountPrice':0,'originalPrice':0,'currencyCode':'BRL'}}}]}}}}")).object();
        const auto l = Vitrine::lerEpic(o);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0].toMap()["url"].toString(), "https://store.epicgames.com/pt-BR/p/alan-wake-2");
        QVERIFY(l[0].toMap()["preco"].toString().contains("67,50") && l[0].toMap()["cheio"].toString().contains("225,00"));
        QVERIFY(l[0].toMap()["capaUrl"].toString().startsWith("https://cdn1.epicgames.com/w"));
        QCOMPARE(l[1].toMap()["url"].toString(), "https://store.epicgames.com/pt-BR/p/outro");
        QCOMPARE(l[1].toMap()["preco"].toString(), "Em breve");
    }
    void preferencias()
    {
        QTemporaryDir d;
        {
            Ajustes a(d.path());
            QSignalSpy s(&a, &Ajustes::mudou);
            QCOMPARE(a.valor("fps", 7).toInt(), 7);
            a.definir("fps", 60);
            a.definir("fps", 60);
            QCOMPARE(s.count(), 1);
        }
        QCOMPARE(Ajustes(d.path()).valor("fps").toInt(), 60);
    }
    void melhoriasDosJogos()
    {
        auto valor = [](const Executor::Comando &c, const QString &k) { for (const auto &[a, b] : c.ambiente) if (a == k) return b; return QString(); };
        Executor::Comando c;
        c.partes = {"/jogo"};
        c.ambiente = {{"MANGOHUD_CONFIG", "do usuario"}};
        Executor::melhorar(c, {true, "fps"}, true, true);
        QCOMPARE(c.partes, (QStringList{"gamemoderun", "mangohud", "/jogo"}));
        QCOMPARE(valor(c, "MANGOHUD_CONFIG"), "do usuario");
        Executor::Comando w;   // Windows: o MangoHud entra só pelo ambiente
        w.partes = {"umu-run", "a.exe"};
        w.prefixo = "/p";
        Executor::melhorar(w, {false, "completo"}, true, true);
        QCOMPARE(w.partes.first(), "umu-run");
        QCOMPARE(valor(w, "MANGOHUD"), "1");
        Executor::Comando s;
        s.steam = true;
        s.partes = {"steam"};
        Executor::melhorar(s, {true, "fps"}, true, true);
        QVERIFY(s.ambiente.isEmpty() && s.partes.size() == 1);
    }
    void tensoesDaBc250()
    {
        const auto mv = [](const QVariantList &l) { QList<int> r; for (const auto &x : l) r << x.toMap()["mv"].toInt(); return r; };
        const auto mhz = [](const QVariantList &l) { QList<int> r; for (const auto &x : l) r << x.toMap()["mhz"].toInt(); return r; };
        QCOMPARE(Overclock::padrao(2000), 960);
        QCOMPARE(Overclock::padrao(1250), 861);      // entre dois pontos, como o governador calcula
        QCOMPARE(Overclock::padrao(100), 700);
        QCOMPARE(Overclock::padrao(9999), 1085);
        // O arquivo de verdade: fora de ordem, com comentários e com pontos acima do limite.
        QTemporaryDir d;
        const QString r = d.path(), arq = r + "/etc/cyan-skillfish-governor-smu/config.toml";
        criar(arq, "[dbus]\nenabled = true\n\n[[safe-points]]\nfrequency = 2000\nvoltage = 940\n\n[[safe-points]]\nvoltage = 700\nfrequency = 500\n# [[safe-points]]\n# frequency = 900\n# voltage = 1\n\n[[safe-points]]\nfrequency = 1500\nvoltage = 880\n[[safe-points]]\nfrequency = 2350\nvoltage = 1130\n");
        Hardware hw(r);
        Overclock o(&hw, d.path() + "/dados", r);
        QVariantList p = o.pontosSalvos();
        QCOMPARE(mhz(p), (QList<int>{500, 1500, 2000}));
        QCOMPARE(mv(p), (QList<int>{700, 880, 940}));
        // Só a máxima: a curva padrão esticada, com o último exato.
        p = Overclock::soMaximo(p, 1000);
        QCOMPARE(mv(p), (QList<int>{700, 931, 1000}));
        QCOMPARE(mv(Overclock::soMaximo(p, 960)), (QList<int>{700, 900, 960}));
        // Outra frequência máxima.
        QCOMPARE(mhz(Overclock::comTopo(p, 1800)), (QList<int>{500, 1500, 1800}));
        const QVariantList maior = Overclock::comTopo(p, 2150);
        QCOMPARE(mhz(maior), (QList<int>{500, 1500, 2000, 2050, 2100, 2125, 2150}));
        QCOMPARE(mv(maior), (QList<int>{700, 931, 1000, 1000, 1000, 1020, 1035}));
        // Ponto a ponto: os vizinhos acompanham, e nada passa dos limites.
        QCOMPARE(mv(Overclock::trocar(p, 1, 1050)), (QList<int>{700, 1050, 1050}));
        QCOMPARE(mv(Overclock::trocar(p, 2, 900)), (QList<int>{700, 900, 900}));
        QCOMPARE(mv(Overclock::trocar(p, 2, 5000)), (QList<int>{700, 931, Overclock::TETO_MV}));
        QCOMPARE(mv(Overclock::trocar(p, 0, 10)).first(), 700);
        QCOMPARE(Overclock::trocar(p, 9, 800), p);
        // Sem safe points no arquivo: os do governador.
        criar(arq, "[dbus]\nenabled = true\n");
        QCOMPARE(mv(o.pontosSalvos()).last(), 960);
        // Outro programa trocou a tabela salva.
        criar(arq, "[[safe-points]]\nfrequency = 500\nvoltage = 700\n[[safe-points]]\nfrequency = 2000\nvoltage = 980\n");
        o.definirSalvo(true, {}, {{"pontos", QVariantList{QVariantList{500, 700}, QVariantList{2000, 980}}}});
        QVERIFY(o.divergencias().isEmpty());
        o.definirSalvo(true, {}, {{"pontos", QVariantList{QVariantList{500, 700}, QVariantList{2000, 1000}}}});
        QCOMPARE(o.divergencias().size(), 1);
        QCOMPARE(o.divergencias()[0].toMap()["chave"].toString(), "tensao");
        // A tabela de fábrica do serviço tem de ser a mesma que a tela mostra.
        QProcess p2;
        p2.start("python3", {"-I", "-B", "-c", "import importlib.util as u, sys; s = u.spec_from_file_location('a', sys.argv[1]); m = u.module_from_spec(s); s.loader.exec_module(m)\nprint(m.TETO_MV, *(f'{f}:{v}' for f, v in m.FABRICA))", PASTA_FONTE "/dados/servico/ajudante.py"});
        QVERIFY(p2.waitForFinished(10000));
        QStringList nossa{QString::number(Overclock::TETO_MV)};
        for (const auto &x : Overclock::fabrica()) nossa << QString("%1:%2").arg(x.mhz).arg(x.mv);
        QCOMPARE(QString::fromUtf8(p2.readAll()).trimmed(), nossa.join(' '));
    }
    void quadrosPorSegundo()
    {
        auto msg = [](quint32 versao, quint64 t) { QByteArray b(90, '\0'); memcpy(b.data(), &versao, 4); memcpy(b.data() + 8, &t, 8); return b; };
        QCOMPARE(Quadros::tempoDoQuadro(msg(1, 16666666)), quint64(16666666));
        QCOMPARE(Quadros::tempoDoQuadro(msg(1, ~0ull)), quint64(0));            // mensagem sobre o monitor
        QCOMPARE(Quadros::tempoDoQuadro(msg(2, 16666666)), quint64(0));         // formato que não conhecemos
        QCOMPARE(Quadros::tempoDoQuadro(QByteArray(8, '\0')), quint64(0));
        QCOMPARE(Quadros::conta(QList<quint64>(60, 16666666), 1000), 60);
        QCOMPARE(Quadros::conta(QList<quint64>(142, 6944444), 1000), 144);
        QCOMPARE(Quadros::conta({}, 1000), 0);
        QCOMPARE(Quadros::conta(QList<quint64>(10, 16666666), 1000), 10);       // travou no meio do segundo
        // A fila de verdade do sistema.
        const int chave = 0x43524f4e ^ int(QCoreApplication::applicationPid()), fila = ::msgget(chave, 0600 | IPC_CREAT);
        if (fila < 0) QSKIP("sem filas do sistema aqui");
        struct { long tipo = 1; char d[90]; } m;
        const QByteArray b = msg(1, 20000000);
        memcpy(m.d, b.constData(), 90);
        for (int i = 0; i < 30; ++i) ::msgsnd(fila, &m, 90, IPC_NOWAIT);        // restos de antes: não contam
        Quadros q(chave);
        q.medir(true);
        QCOMPARE(q.fps(), -1);
        QTimer t;
        connect(&t, &QTimer::timeout, this, [&] { ::msgsnd(fila, &m, 90, IPC_NOWAIT); });
        t.setTimerType(Qt::PreciseTimer);
        t.start(20);
        QTRY_VERIFY_WITH_TIMEOUT(q.fps() > 0, 3000);
        QVERIFY2(q.fps() >= 40 && q.fps() <= 50, qPrintable(QString::number(q.fps())));
        q.medir(false);
        QCOMPARE(q.fps(), -1);
        ::msgctl(fila, IPC_RMID, nullptr);
    }
    void launcherEnxuto()
    {
        const QByteArray m = "7f0000000000-7f0000100000 rw-p 00000000 00:00 0 \n7f0000100000-7f0000200000 r-xp 00000000 08:01 55 /usr/lib/libQt6Core.so\n"
                             "7f0000200000-7f0000210000 rw-p 00000000 08:01 55 /usr/lib/libQt6Core.so\n7f0000300000-7f0000400000 rw-s 00000000 00:05 99 /dev/dri/renderD128\n"
                             "7f0000500000-7f0000600000 rw-p 00000000 00:05 99 /dev/nvidia0\n55d000000000-55d000200000 rw-p 00000000 00:00 0 [heap]\n7ffd00000000-7ffd00004000 r--p 00000000 00:00 0 [vvar]\n";
        const auto l = Enxuto::pedacos(m);
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[0].first, quintptr(0x7f0000000000));
        QCOMPARE(l[2].second, quintptr(0x55d000200000));
        QCOMPARE(Enxuto::pedacosDe(m + "7e0000000000-7e0000100000 r-xp 00000000 00:2a 7 /tmp/app1/usr/lib/a.so\n7e0000200000-7e0000210000 rw-p 00000000 00:2a 7 /tmp/app1/usr/lib/a.so\n7e0000300000-7e0000310000 r-xp 00000000 00:2a 8 /tmp/app12/b.so\n", "/tmp/app1").size(), 1);
        QVERIFY(Enxuto::pedacosDe(m, "").isEmpty() && !Enxuto::naMemoria(""));
        QTemporaryDir so;
        for (const char *n : {"appimage_extracted_a", "appimage_extracted_b"}) criar(so.path() + '/' + n + "/usr/bin/cronos-launcher", "x");
        criar(so.path() + "/appimage_extracted_c/usr/bin/outro", "x");
        criar(so.path() + "/proc/12/maps", ("1-2 r-xp 0 0 1 " + so.path() + "/appimage_extracted_b/usr/bin/cronos-launcher\n").toUtf8());
        QCOMPARE(Enxuto::sobras(so.path(), so.path() + "/proc", 0), QStringList{so.path() + "/appimage_extracted_a"});
        QVERIFY(Enxuto::sobras(so.path(), so.path() + "/proc").isEmpty());          // recente: pode estar abrindo agora
        QTemporaryDir arq;
        criar(arq.path() + "/a/b.bin", QByteArray(200000, 'z'));
        QCOMPARE(Enxuto::guardarArquivos(arq.path()), qint64(200000));
        QFile lido(arq.path() + "/a/b.bin");
        QVERIFY(lido.open(QIODevice::ReadOnly) && lido.readAll().count('z') == 200000);
        QCOMPARE(Enxuto::uso("VmRSS:\t  900 kB\nRssAnon:\t    100 kB\nVmSwap:\t   40 kB\n"), qMakePair(qint64(102400), qint64(40960)));
        QTemporaryDir d;
        QVERIFY(!Enxuto(d.path()).pode());
        criar(d.path() + "/proc/meminfo", "SwapFree: 8000000 kB\n");
        criar(d.path() + "/proc/swaps", "Filename Type Size Used Priority\n/swapfile file 8000000 0 -2\n");
        QVERIFY(!Enxuto(d.path()).pode());                    // em disco, a volta engasgaria
        criar(d.path() + "/proc/swaps", "Filename Type Size Used Priority\n/dev/zram0 partition 8000000 0 100\n");
        Enxuto e(d.path());
        QVERIFY(e.pode());
        // Passa por cima da memória deste próprio programa: ela precisa continuar inteira.
        QByteArray g(8 << 20, 'x');
        QSignalSpy s(&e, &Enxuto::mudou);
        e.definirEspera(50);
        e.situacao(true, true);
        QVERIFY(s.wait(8000));
        QVERIFY(e.medida()["antes"].toLongLong() > 0);
        QCOMPARE(g.count('x'), g.size());
        e.situacao(false, true);
    }
    void raizDoJogo()
    {
        QTemporaryDir d;
        const QString c = QFileInfo(d.path()).canonicalFilePath() + "/home/eu", J = c + "/Jogos", S = QFileInfo(d.path()).canonicalFilePath() + "/midia/SSD";
        Desinstalador::Lugar l;
        l.casa = c;
        l.comuns = {c + "/Baixados", c + "/Documentos"};
        l.montagens = {"/", S, c + "/Jogos/Montado/outro"};
        l.proibidas = {c + "/.local/share/cronos", c + "/LojaEpic/Alan"};
        auto t = [&](const QString &p) { criar(p, "x"); return p; };
        auto acha = [&](const QString &exe, const QString &arg = {}) { return Desinstalador::procurar(t(exe), arg, l); };
        // ---- Certos ----
        t(J + "/Simples/dado.pak");
        QCOMPARE(acha(J + "/Simples/jogo.exe").pasta, J + "/Simples");
        QCOMPARE(acha(J + "/Sozinho/jogo.x86_64").pasta, J + "/Sozinho");
        t(J + "/Fundo/data/a.pak"); t(J + "/Fundo/leia.txt");
        QCOMPARE(acha(J + "/Fundo/bin/x64/jogo.exe").pasta, J + "/Fundo");                        // executável em subpasta
        t(J + "/Unreal/Engine/Binaries/a.dll"); t(J + "/Unreal/Projeto/Content/Paks/p.pak");
        QCOMPARE(acha(J + "/Unreal/Projeto/Binaries/Win64/Projeto-Win64-Shipping.exe").pasta, J + "/Unreal");
        t(J + "/DaGog/goggame-123.info");
        QCOMPARE(acha(J + "/DaGog/NomeEsquisito/jogo.exe").pasta, J + "/DaGog");
        t(J + "/GogLinux/start.sh"); t(J + "/GogLinux/support/a.sh");
        QCOMPARE(acha(J + "/GogLinux/game/jogo.x86_64").pasta, J + "/GogLinux");
        t(c + "/Hollow/Hollow_Data/a.assets");
        QCOMPARE(acha(c + "/Hollow/Hollow.exe").pasta, c + "/Hollow");                            // direto na pasta pessoal
        QCOMPARE(acha(c + "/.wine/drive_c/Program Files (x86)/Antigo/jogo.exe").pasta, c + "/.wine/drive_c/Program Files (x86)/Antigo");
        t(J + "/RPG/Aventura/Aventura.pck");
        QCOMPARE(acha(J + "/RPG/Aventura/Aventura.exe").pasta, J + "/RPG/Aventura");              // separado por gênero
        const auto ap = acha(c + "/Baixados/Jogo.AppImage");
        QVERIFY(ap.certo() && ap.soArquivo);
        QCOMPARE(ap.pasta, c + "/Baixados/Jogo.AppImage");
        // ---- Na dúvida, não ----
        auto nega = [&](const Desinstalador::Achado &a) { return !a.certo() && a.pasta.isEmpty() && !a.motivo.isEmpty(); };
        QVERIFY(nega(acha(c + "/Baixados/solto.exe")));
        QVERIFY(nega(acha(J + "/solto.exe")));
        QVERIFY(nega(acha(c + "/solto.exe")));
        QFile::remove(J + "/solto.exe");
        QVERIFY(nega(acha(J + "/bin/jogo.exe")));
        t(c + "/Trecos/foto.jpg"); t(c + "/Trecos/viagem/a.jpg");
        QVERIFY(nega(acha(c + "/Trecos/game/jogo.exe")));                                         // nada diz que Trecos é do jogo
        t(c + "/Misturado/conta.docx");
        QVERIFY(nega(acha(c + "/Misturado/jogo.exe")));
        t(c + "/Projeto/planta.dwg");
        QVERIFY(nega(acha(c + "/Projeto/jogo.exe")));
        t(c + "/Varios/Um/um.exe"); t(c + "/Varios/Um/um.pak"); t(c + "/Varios/Dois/dois.exe"); t(c + "/Varios/Dois/d.dll");
        QVERIFY(nega(acha(c + "/Varios/menu.exe")));
        t(c + "/Confuso/outro.exe");
        QVERIFY(nega(acha(c + "/Confuso/Pasta/jogo.exe")));
        QVERIFY(nega(acha(c + "/.config/algo/jogo.exe")));
        QVERIFY(nega(acha(c + "/.local/share/cronos/prefixos/a/drive_c/Games/X/x.exe")));
        QVERIFY(nega(acha(c + "/LojaEpic/Alan/bin/alan.exe")));
        QVERIFY(nega(acha(c + "/SteamLibrary/steamapps/common/Portal/portal.exe")));
        QVERIFY(nega(acha(J + "/Montado/jogo.exe")));                                             // outro disco dentro
        QVERIFY(nega(acha(J + "/Simples/jogo.exe", "--rom /jogos/zelda.iso")));                    // emulador
        QVERIFY(!nega(acha(J + "/Simples/jogo.exe", "-windowed -w 1920")));
        QVERIFY(nega(acha(QFileInfo(d.path()).canonicalFilePath() + "/opt/jogo/jogo.exe")));       // fora da pasta pessoal
        QVERIFY(nega(Desinstalador::procurar("/usr/bin/env", {}, l)));
        QVERIFY(nega(Desinstalador::procurar(J + "/nao/existe.exe", {}, l)));
        QFile::link(J + "/Simples/jogo.exe", J + "/Sozinho/atalho.exe");
        QVERIFY(nega(Desinstalador::procurar(J + "/Sozinho/atalho.exe", {}, l)));
        QFile::remove(J + "/Sozinho/atalho.exe");
        l.outros = {J + "/Simples/configurar.exe"};
        QVERIFY(nega(acha(J + "/Simples/jogo.exe")));                                             // dois itens na mesma pasta
        QCOMPARE(Desinstalador::montagensDe("36 35 98:0 / /run/media/eu/Meu\\040SSD rw shared:1 - exfat /dev/sda1 rw\n"), QStringList{"/run/media/eu/Meu SSD"});
    }
    void apagarJogo()
    {
        QTemporaryDir d;
        const QString c = QFileInfo(d.path()).canonicalFilePath(), J = c + "/Jogos";
        criar(c + "/importante/save.dat", "1");
        criar(J + "/Alvo/jogo.exe", "1"); criar(J + "/Alvo/data/a.pak", QByteArray(300000, 'x')); criar(J + "/Vizinho/outro.exe", "1");
        QFile::link(c + "/importante", J + "/Alvo/data/atalho");
        QDir().mkpath(J + "/Alvo/presa"); criar(J + "/Alvo/presa/b.dat", "1");
        QFile::setPermissions(J + "/Alvo/presa", QFile::ReadOwner | QFile::ExeOwner);
        Desinstalador x;
        bool aberto = true;
        x.definirLugar([&] { Desinstalador::Lugar l; l.casa = c; l.montagens = {"/"}; return l; });
        x.definirPedido([&](const QString &id) { return Desinstalador::Pedido{id, "Alvo", J + "/Alvo/jogo.exe", {}}; });
        x.definirImpedimento([&](const QString &) { return aberto ? QString("aberto") : QString(); });
        QVERIFY(!x.verificar("i")["pode"].toBool());
        aberto = false;
        const auto r = x.verificar("i");
        QVERIFY(r["pode"].toBool());
        QCOMPARE(r["pasta"].toString(), J + "/Alvo");
        QTRY_VERIFY(x.atual()["bytes"].toDouble() >= 300000);
        QSignalSpy s(&x, &Desinstalador::terminou);
        x.apagar("i", J);                                                                         // não é a pasta confirmada
        QCOMPARE(s.size(), 1);
        QVERIFY(!s.takeFirst()[2].toBool() && QFile::exists(J + "/Alvo/jogo.exe"));
        x.apagar("i", J + "/Alvo");
        QVERIFY(s.wait(5000));
        QVERIFY2(s[0][2].toBool(), qPrintable(s[0][3].toString()));
        QVERIFY(s[0][4].toDouble() >= 300000);
        QVERIFY(!QFile::exists(J + "/Alvo") && QFile::exists(J + "/Vizinho/outro.exe"));
        QVERIFY(QFile::exists(c + "/importante/save.dat"));                                       // o atalho sai, o que ele aponta fica
    }
    void unidadesPeloKernel()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/raiz", mascara = r + "/sys/module/amdgpu/parameters/bc250_cc_wgp_mask";
        Unidades u(d.path(), r);
        criar(r + "/proc/sys/kernel/random/boot_id", "b1");
        criar(mascara, "(null)\n");
        u.atualizar();
        QVERIFY(!u.podeKernel());               // kernel igual, mas em outro sistema: quem liga é o serviço
        criar(r + "/etc/cronos/instalado", "{}");
        criar(r + "/var/lib/cronos/cu.json", js("{'fase':'aprovado','boot':'b1','aprovadas':[31,31,31,31],'ganho':1.62}"));
        criar(r + "/run/cronos/cu.json", js("{'boot_id':'b1','cu_active_cus':40}"));
        u.definirSalvas(40, 40);
        u.atualizar();
        QVERIFY(u.podeKernel() && u.salvoNoKernel() && u.rendeu() && !u.noKernel());
        QCOMPARE(u.ganho(), 1.62);
        QCOMPARE(u.salvas(), 40);
        QVERIFY(u.divergencias().isEmpty());    // salvas agora: valem já, e no kernel só depois de reiniciar
        criar(r + "/proc/sys/kernel/random/boot_id", "b2");
        criar(mascara, "0x1f,0x1f,0x1f,0x1f\n");
        u.atualizar();
        QCOMPARE(u.noKernel(), 40);
        QCOMPARE(u.lidas(), 40);
        QVERIFY(u.divergencias().isEmpty());
        criar(mascara, "(null)\n");             // ligou pela opção reserva
        u.atualizar();
        QCOMPARE(u.divergencias().size(), 1);
        QCOMPARE(u.divergencias()[0].toMap()["real"].toInt(), 24);
        criar(r + "/var/lib/cronos/cu.json", js("{'aprovadas':[31,31,31,31],'ganho':1.03}"));
        u.atualizar();
        QVERIFY(!u.rendeu());
    }

    void xDeFechar()
    {
        QRectF z;
        // Janela do tamanho da tela: no canto.
        QCOMPARE(Janelas::lugarDoX({1920, 1080}, {0, 0, 1920, 1080}, 50, &z), QRectF(1862, 8, 50, 50));
        QCOMPARE(z, QRectF(1854, 0, 66, 66));
        // Menor, no meio: acompanha o canto dela.
        QCOMPARE(Janelas::lugarDoX({1920, 1080}, {154, 86, 1612, 908}, 50, &z), QRectF(1708, 94, 50, 50));
        QCOMPARE(z, QRectF(1700, 86, 66, 66));
        // Pequena: o Gamescope dobra, e o canto vai junto.
        QCOMPARE(Janelas::lugarDoX({1920, 1080}, {0, 0, 800, 500}, 50, &z), QRectF(1702, 48, 50, 50));
        QCOMPARE(z, QRectF(767, 0, 33, 33));
        QVERIFY(Janelas::lugarDoX({1920, 1080}, {}, 50, &z).isEmpty());
    }
    void memoriaUnificada()
    {
        QTemporaryDir d;
        const QString r = d.path();
        criar(r + "/sys/class/drm/card1/device/vendor", "0x1002\n");
        criar(r + "/sys/class/drm/card1/device/device", "0x13fe\n");
        criar(r + "/sys/class/drm/card1/device/mem_info_vram_total", "536870912\n");
        criar(r + "/sys/class/drm/card1/device/mem_info_vram_used", "104857600\n");
        criar(r + "/proc/meminfo", "MemTotal: 1048576 kB\nMemAvailable: 524288 kB\nSwapTotal: 2048 kB\nSwapFree: 1024 kB\n");
        Hardware h(r);
        h.medir();
        const QVariantMap l = h.leituras();
        QCOMPARE(l["unificadaTotal"].toDouble(), 1536.0 * 1048576);
        QCOMPARE(l["unificadaUsada"].toDouble(), 612.0 * 1048576);
        QCOMPARE(l["swapUsada"].toDouble(), 1048576.0);
        criar(r + "/sys/class/drm/card1/device/device", "0x744c\n");          // outra placa: as duas separadas
        Hardware h2(r);
        h2.medir();
        QVERIFY(!h2.leituras().contains("unificadaTotal"));
        // A tela de desempenho e o medidor pedem a medida cada um por si.
        h2.observar(true); h2.definirNoJogo(true); h2.observar(false);
        QVERIFY(h2.noJogo() && !h2.observando());
    }
    void sensores()
    {
        QTemporaryDir d;
        const QString r = d.path();
        criar(r + "/sys/class/hwmon/hwmon0/name", "amdgpu\n");
        criar(r + "/sys/class/hwmon/hwmon0/temp1_input", "68000\n");
        criar(r + "/sys/class/hwmon/hwmon0/freq1_input", "1850000000\n");
        criar(r + "/sys/class/hwmon/hwmon1/name", "k10temp");
        criar(r + "/sys/class/hwmon/hwmon1/temp1_input", "61250");
        criar(r + "/sys/class/drm/card1/device/vendor", "0x1002\n");
        criar(r + "/sys/class/drm/card1/device/device", "0x13fe\n");
        criar(r + "/sys/class/drm/card1/device/gpu_busy_percent", "655\n");
        criar(r + "/proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        Hardware h(r);
        QVERIFY(h.bc250());
        h.medir();
        const auto l = h.leituras();
        QCOMPARE(l["gpuTemp"].toInt(), 68);
        QCOMPARE(l["gpuMhz"].toInt(), 1850);
        QCOMPARE(l["cpuTemp"].toInt(), 61);
        QVERIFY(!l.contains("gpuUso"));   // 655% é defeito conhecido, não medida
        QCOMPARE(l["memUsada"].toDouble(), 600.0 * 1024);
        QTemporaryDir vazio;
        QVERIFY(!Hardware(vazio.path()).bc250());
    }
    void clockDaGpuComOitoNucleos()
    {
        QTemporaryDir d;
        const QString r = d.path(), hw = r + "/sys/class/hwmon/hwmon0", g = r + "/sys/class/drm/card1/device";
        criar(hw + "/name", "amdgpu");
        criar(hw + "/temp1_input", "58000");
        criar(hw + "/power1_average", "65000000000");
        criar(g + "/vendor", "0x1002");
        criar(g + "/device", "0x13fe");
        criar(g + "/gpu_busy_percent", "655");
        criar(g + "/pp_dpm_sclk", "0: 1000Mhz \n1: 5625Mhz *\n2: 2000Mhz \n");
        criar(r + "/proc/self/mountinfo", "22 1 0:5 / /sys rw - sysfs sysfs rw\n");
        Hardware h(r);
        for (const char *hz : {"2000000\n", "4000000\n", "2230000000\n"}) {   // lixo: até o que parece possível
            criar(hw + "/freq1_input", hz);
            h.medir();
            QVERIFY(!h.leituras().contains("gpuMhz") && h.leituras()["clockErrado"].toBool());
            QVERIFY(!h.leituras().contains("gpuW") && !h.leituras().contains("gpuUso"));
            QCOMPARE(h.leituras()["gpuTemp"].toInt(), 58);
        }
        // O governador corrigiu os dois arquivos.
        criar(r + "/proc/self/mountinfo", "100 20 0:25 /patched_gpu_metrics /sys/x/gpu_metrics rw - tmpfs tmpfs rw\n101 20 0:25 /patched_freq_metrics /sys/x/freq1_input rw - tmpfs tmpfs rw\n");
        criar(hw + "/freq1_input", "1850000000\n");
        QByteArray m(128, '\0');
        m[28] = char(8734 & 0xff);
        m[29] = char(8734 >> 8);
        criar(g + "/gpu_metrics", m);
        h.medir();
        QCOMPARE(h.leituras()["gpuMhz"].toInt(), 1850);
        QCOMPARE(h.leituras()["gpuUso"].toInt(), 87);
        QVERIFY(!h.leituras().contains("clockErrado"));
    }
    void nucleosDaCpu()
    {
        QTemporaryDir d;
        const QString r = d.path();
        QByteArray info, a = "cpu 0 0 0 0 0 0 0 0\n", b = a;
        for (int i = 0; i < 16; ++i) {
            info += "processor\t: " + QByteArray::number(i) + "\nmodel name\t: AMD BC-250\ncpu MHz\t\t: " + QByteArray::number(3000 + i * 10) + ".5\n\n";
            criar(r + QString("/sys/devices/system/cpu/cpu%1/topology/core_id").arg(i), QByteArray::number(i / 2));
            a += "cpu" + QByteArray::number(i) + " 100 0 0 900 0 0 0 0\n";
            b += "cpu" + QByteArray::number(i) + (i < 2 ? " 200 0 0 900 0 0 0 0\n" : " 125 0 0 975 0 0 0 0\n");
        }
        criar(r + "/proc/cpuinfo", info);
        criar(r + "/proc/stat", a);
        Hardware h(r);
        h.medir();
        criar(r + "/proc/stat", b);
        h.medir();
        const auto n = h.leituras()["nucleos"].toList();
        QCOMPARE(n.size(), 8);
        QCOMPARE(n[0].toMap()["uso"].toInt(), 100);
        QCOMPARE(n[7].toMap()["uso"].toInt(), 25);
        QCOMPARE(n[7].toMap()["mhz"].toInt(), 3151);
        QCOMPARE(h.leituras()["cpuMhz"].toInt(), 3056);      // média pelo trabalho de cada um
        QCOMPARE(h.leituras()["cpuPico"].toInt(), 100);
    }
    void clockDaCpu()
    {
        const auto a = Processador::lerAjuste("[overclock]\nfrequency = 3700\nscale = -5\nmax_temperature = 85\n\n");
        QCOMPARE(a["mhz"].toInt(), 3700);
        QCOMPARE(a["graus"].toInt(), 85);
        QCOMPARE(a["mv"].toInt(), 1257);
        QVERIFY(Processador::lerAjuste("[overclock]\nfrequency = 9000\nscale = -5\nmax_temperature = 85\n").isEmpty());
        QVERIFY(Processador::lerAjuste("").isEmpty());
        const QString log = "INICIO boot-A 4000 1275 85\nTESTANDO 3900 1260\nPASSOU 3900 1262 80\nTESTANDO 4000 1270\n";
        QVERIFY(!Processador::lerDiario(log, "boot-A")["travou"].toBool());    // ainda rodando
        QVERIFY(Processador::lerDiario(log, "boot-B")["travou"].toBool());
        QCOMPARE(Processador::lerDiario(log, "boot-B")["passou"].toInt(), 3900);
        QVERIFY(!Processador::lerDiario(log + "FIM voltou\n", "boot-B")["travou"].toBool());
        QVERIFY(!Processador::lerDiario("", "boot-B")["travou"].toBool());
        QTemporaryDir d;
        const QString r = d.path() + "/raiz", e = d.path() + "/com 'aspas";
        criar(r + "/etc/bc250-smu-oc.conf", "[overclock]\nfrequency = 3700\nscale = -5\nmax_temperature = 85\n");
        Processador p(e, r);
        p.atualizar();
        QVERIFY(p.ajuste().isEmpty());   // o arquivo existe, mas o serviço está desligado
        QDir().mkpath(r + "/etc/systemd/system/multi-user.target.wants");
        QVERIFY(QFile::link("/etc/systemd/system/bc250-smu-oc.service", r + "/etc/systemd/system/multi-user.target.wants/bc250-smu-oc.service"));
        p.atualizar();
        QCOMPARE(p.ajuste()["mhz"].toInt(), 3700);
        QVERIFY(p.aviso().isEmpty());
        criar(e + "/bc250/cpu/diario.txt", log.toUtf8());
        p.atualizar();
        QVERIFY(p.aviso().contains("4000") && p.aviso().contains("3900"));
        p.limparAviso();
        p.atualizar();
        QVERIFY(p.aviso().isEmpty());
        // Aviso do serviço, que só o administrador apaga: visto uma vez, não volta.
        QVERIFY(QFile::remove(r + "/etc/systemd/system/multi-user.target.wants/bc250-smu-oc.service"));
        criar(r + "/var/lib/cronos-cpu/aviso", "4000");
        p.atualizar();
        QVERIFY(p.aviso().contains("4000"));
        p.limparAviso();
        p.atualizar();
        QVERIFY(p.aviso().isEmpty());
        // Salvo x valendo.
        QTemporaryDir d2;
        const QString s = d2.path() + "/raiz";
        criar(s + "/proc/sys/kernel/random/boot_id", "b2\n");
        criar(s + "/etc/bc250-smu-oc.conf", "[overclock]\nfrequency = 3700\nscale = -5\nmax_temperature = 85\n");
        criar(s + "/etc/systemd/system/multi-user.target.wants/bc250-smu-oc.service", "x");
        Processador q(d2.path(), s);
        q.definirSalvo({{"mhz", 3700}});
        const auto motivo = [&] { q.atualizar(); return q.divergencias().isEmpty() ? QString() : q.divergencias()[0].toMap()["motivo"].toString(); };
        QVERIFY(motivo().isEmpty());
        criar(s + "/run/cronos/cpu.json", js("{'boot':'b2','mhz':3700,'mv':1200}"));
        QVERIFY(motivo().isEmpty());
        criar(s + "/run/cronos/cpu.json", js("{'boot':'b2','mhz':3500,'mv':1100}"));
        QVERIFY(motivo().contains("Outro programa"));
        criar(s + "/run/cronos/cpu.json", js("{'boot':'b1','mhz':3500,'mv':1100}"));       // de antes de reiniciar
        QVERIFY(motivo().isEmpty());
        criar(s + "/run/falhou-bc250-smu-oc.service", "");
        QVERIFY(motivo().contains("falhou"));
        // Desligou de repente: não aplica sozinho, mas o que foi salvo continua salvo.
        criar(s + "/var/lib/cronos-cpu/suspenso", "3700");
        QVERIFY(motivo().contains("de repente"));
        QCOMPARE(q.ajuste()["mhz"].toInt(), 3700);
        QVERIFY(QFile::remove(s + "/var/lib/cronos-cpu/suspenso") && QFile::remove(s + "/run/falhou-bc250-smu-oc.service"));
        q.definirSalvo({{"mhz", 4000}});
        QVERIFY(motivo().contains("trocou"));
    }
    void servicoDeAjustes()
    {
        QTemporaryDir d;
        const QString r = d.path() + "/r", soquete = r + "/run/cronos/ajudante.sock";
        const QByteArray eu = QByteArray::number(::getuid());
        QProcessEnvironment amb = QProcessEnvironment::systemEnvironment();
        amb.insert("PATH", d.path() + "/bin:" + amb.value("PATH"));
        Ajudante a(d.path() + "/estado com 'aspas", amb, r);
        QCOMPARE(a.estado(), "ausente");
        QVERIFY(!a.pedir({{"op", "swap"}, {"uso", 60}}, "Swap").isEmpty() && !a.ocupado());
        criar(r + "/usr/local/libexec/cronos/versao", QByteArray::number(Ajudante::VERSAO));
        criar(r + "/etc/cronos/permitidos", "999999\n");
        QDir().mkpath(r + "/run/cronos");
        QLocalServer s;
        QVERIFY2(s.listen(soquete), qPrintable(s.errorString()));
        a.atualizar();
        QCOMPARE(a.estado(), "ausente");            // instalado, mas para outro usuário
        criar(r + "/etc/cronos/permitidos", "999999\n" + eu + "\n");
        criar(r + "/etc/cronos/desempenho.json", js("{'cus':40,'swap':{'uso':150}}"));
        a.atualizar();
        QCOMPARE(a.estado(), "pronto");
        QCOMPARE(a.salvos()["cus"].toInt(), 40);
        criar(r + "/usr/local/libexec/cronos/versao", "0");
        a.atualizar();
        QCOMPARE(a.estado(), "ausente");
        criar(r + "/usr/local/libexec/cronos/versao", QByteArray::number(Ajudante::VERSAO));
        a.atualizar();

        QLocalSocket *c = nullptr;
        auto atender = [&] { QTest::qWait(1); if (!s.hasPendingConnections()) s.waitForNewConnection(2000); c = s.nextPendingConnection(); };
        auto linha = [&] { while (c && !c->canReadLine() && c->state() == QLocalSocket::ConnectedState) QTest::qWait(5); return c ? c->readLine().trimmed() : QByteArray(); };
        QSignalSpy fim(&a, &Ajudante::terminou), pergunta(&a, &Ajudante::perguntou);
        QVERIFY(a.pedir({{"op", "swap"}, {"arquivo", 16}, {"uso", 60}}, "Aplicando a swap").isEmpty());
        QVERIFY(a.ocupado() && !a.pedir({{"op", "cu-ler"}}, "").isEmpty());
        atender();
        QCOMPARE(QJsonDocument::fromJson(linha()).object(), (QJsonObject{{"op", "swap"}, {"arquivo", 16}, {"uso", 60}}));
        c->write(js("{'t':'andamento','pct':40,'x':'Criando o arquivo'}\n{'t':'linha','x':'nada'}\n{'t':'fim','ok':true,'x':'Feito'}\n"));
        QTRY_COMPARE(fim.count(), 1);
        QCOMPARE(fim[0][0].toString(), "swap");
        QVERIFY(fim[0][1].toBool() && fim[0][2].toString() == "Feito" && !a.ocupado() && a.erro().isEmpty());

        // Um teste que passa espera a decisão, e continua esperando enquanto a pessoa joga.
        QVERIFY(a.pedir({{"op", "cpu-testar"}, {"mhz", 3700}, {"mv", 1275}, {"graus", 85}}, "Testando").isEmpty());
        QVERIFY(a.testando());
        atender();
        linha();
        c->write(js("{'t':'pergunta','tipo':'cpu','alvo':3700,'mhz':3700,'mv':1200,'graus':80,'minutos':60}\n"));
        QTRY_COMPARE(pergunta.count(), 1);
        QCOMPARE(a.pergunta()["tipo"].toString(), "cpu");
        QVERIFY(a.ocupado() && !a.testando());
        QVERIFY(a.pedir({{"op", "swap"}, {"uso", 60}}, "x").contains("decida"));
        a.responder(true);
        a.responder(false);                          // já respondeu: não manda outra
        QCOMPARE(linha(), QByteArray("{\"responder\":true}"));
        QVERIFY(!c->canReadLine() && a.pergunta().isEmpty());
        c->write(js("{'t':'fim','ok':true,'x':'Salvo'}\n"));
        QTRY_COMPARE(fim.count(), 2);

        // Cancelar, e o serviço cair no meio.
        QVERIFY(a.pedir({{"op", "cu-testar"}, {"cus_", 40}, {"segundos", 60}}, "Testando").isEmpty());
        atender();
        linha();
        a.cancelar();
        QCOMPARE(linha(), QByteArray("{\"cancelar\":true}"));
        c->abort();
        QTRY_COMPARE(fim.count(), 3);
        QVERIFY(!fim[2][1].toBool() && a.erro()["op"].toString() == "cu-testar" && !a.erro()["texto"].toString().isEmpty());

        QVERIFY(a.suspensoAgora().isEmpty());
        criar(r + "/var/lib/cronos-cpu/suspenso", "3700");
        QVERIFY(a.suspensoAgora().contains("CPU") && a.suspensoAgora().isEmpty());        // avisa uma vez
        // Uma leitura que ninguém pediu não atrapalha nem avisa: o pedido da pessoa entra logo depois.
        QVERIFY(a.pedir({{"op", "cu-ler"}}, "", true).isEmpty());
        QVERIFY(a.pedir({{"op", "gpu-reaplicar"}}, "Aplicando").isEmpty());
        atender();
        QVERIFY(linha().contains("cu-ler"));
        c->write(js("{'t':'fim','ok':false,'x':'Sem ferramenta'}\n"));
        QTRY_COMPARE(fim.count(), 4);
        QVERIFY(fim[3][2].toString().isEmpty() && a.op() == "gpu-reaplicar" && a.erro().isEmpty());
        atender();
        QVERIFY(linha().contains("gpu-reaplicar"));
        c->write(js("{'t':'fim','ok':false,'codigo':'negado','x':'Este usuário ainda não foi autorizado neste PC.'}\n"));
        QTRY_COMPARE(fim.count(), 5);
        QVERIFY(a.erro()["texto"].toString().contains("autorizado"));
        s.close();
        QFile::remove(soquete);
        a.atualizar();
        QCOMPARE(a.estado(), "ausente");

        // A senha vai pela entrada do sudo: nem nos argumentos, nem em um arquivo.
        const QString sudo = d.path() + "/bin/sudo";
        criar(sudo, "#!/bin/bash\necho \"$*\" > '" + d.path().toUtf8() + "/argumentos'\n[ \"$1\" = -n ] && exit 1\nread -r s\n[ \"$s\" = 'cërta \"1' ] || { echo 'sudo: 1 incorrect password attempt'; exit 1; }\n"
                    "ls \"${@:6}\" >/dev/null; ls \"$(dirname \"$6\")\"  > '" + d.path().toUtf8() + "/copiados'; mkdir -p '" + r.toUtf8() + "/run/cronos'; touch '" + soquete.toUtf8() + "'; echo Pronto\n");
        QFile::setPermissions(sudo, QFile::ReadOwner | QFile::ExeOwner);
        QVERIFY(!a.dispensaSenha());
        QSignalSpy inst(&a, &Ajudante::instalou);
        a.instalar("errada");
        QVERIFY(a.instalando());
        QTRY_COMPARE(inst.count(), 1);
        QVERIFY(!inst[0][0].toBool() && inst[0][2].toBool() && !a.instalando());
        a.instalar("cërta \"1");
        QTRY_COMPARE(inst.count(), 2);
        QVERIFY2(inst[1][0].toBool(), qPrintable(inst[1][1].toString()));
        QCOMPARE(a.estado(), "pronto");
        QFile g(d.path() + "/argumentos"), k(d.path() + "/copiados");
        QVERIFY(g.open(QIODevice::ReadOnly) && k.open(QIODevice::ReadOnly));
        const QByteArray args = g.readAll(), copiados = k.readAll();
        QVERIFY(args.startsWith("-S -k -p  bash ") && !args.contains("rta") && args.contains(eu));
        for (const char *x : {"ajudante.py", "jogo.py", "instalar.sh", "abertura.py", "abertura-1080.xz", "papel.jpg", "papel.js", "swap.sh", "cu.py", "registros.py", "cpu.py", "bc250_smu", "carga-cpu", "carga-gpu"}) QVERIFY2(copiados.contains(x), x);
        QVERIFY(!QFile::exists(d.path() + "/estado com 'aspas/servico"));       // as cópias não ficam para trás
        QVERIFY(a.comandoInstalar().startsWith("sudo bash '") && a.comandoInstalar().contains("com '\\''aspas"));
        QProcess b;
        b.start("bash", {"-n", "-c", a.comandoInstalar()});
        QVERIFY(b.waitForFinished() && b.exitCode() == 0);
    }
    void editarArquivoDaSteam()
    {
        const QByteArray t = "\"UserLocalConfigStore\"\n{\n\t\"Software\"\n\t{\n\t\t\"Valve\"\n\t\t{\n\t\t\t\"Steam\"\n\t\t\t{\n\t\t\t\t\"apps\"\n\t\t\t\t{\n\t\t\t\t\t\"10\"\n\t\t\t\t\t{\n\t\t\t\t\t\t\"LastPlayed\"\t\t\"5\"\n\t\t\t\t\t\t\"LaunchOptions\"\t\t\"-a \\\"b c\\\" \\\\x\"\n\t\t\t\t\t}\n\t\t\t\t\t\"20\"\n\t\t\t\t\t{\n\t\t\t\t\t}\n\t\t\t\t}\n\t\t\t\t\"outro\"\t\t\"apps\"\n\t\t\t}\n\t\t}\n\t}\n\t\"apps\"\n\t{\n\t\t\"10\"\t\t\"nao e este\"\n\t}\n}\n";
        const auto onde = [](const char *id) { return QStringList{"UserLocalConfigStore", "Software", "Valve", "Steam", "apps", id, "LaunchOptions"}; };
        const auto ver = [](const QByteArray &x, const char *id) { return Vdf::analisar(x)["userlocalconfigstore"].toMap()["software"].toMap()["valve"].toMap()["steam"].toMap()["apps"].toMap()[id].toMap(); };
        QCOMPARE(ver(t, "10")["launchoptions"].toString(), "-a \"b c\" \\x");
        const QString novo = "A=1 sh -c 'j=\"$HOME/x\"; \"$@\"' z %command% \\o/";
        QByteArray x = Vdf::definir(t, onde("10"), novo);
        QCOMPARE(ver(x, "10")["launchoptions"].toString(), novo);
        QCOMPARE(ver(x, "10")["lastplayed"].toString(), "5");
        QCOMPARE(Vdf::definir(x, onde("10"), "-a \"b c\" \\x"), t);           // ida e volta: nem um espaço muda
        x = Vdf::definir(t, onde("20"), novo);                                   // o jogo existe, sem opções
        QCOMPARE(ver(x, "20")["launchoptions"].toString(), novo);
        x = Vdf::definir(x, onde("30"), "z");                                    // o jogo ainda não aparece
        QCOMPARE(ver(x, "30")["launchoptions"].toString(), "z");
        QCOMPARE(ver(x, "10"), ver(t, "10"));
        QCOMPARE(Vdf::analisar(x)["userlocalconfigstore"].toMap()["apps"], Vdf::analisar(t)["userlocalconfigstore"].toMap()["apps"]);
        // Tudo em uma linha, e sem os blocos de cima.
        x = Vdf::definir("\"UserLocalConfigStore\" { \"Software\" { \"Valve\" { \"Steam\" { \"Apps\" { \"200\" { \"LastPlayed\" \"1\" } } } } } }", onde("300"), "q");
        QCOMPARE(ver(x, "300")["launchoptions"].toString(), "q");
        QCOMPARE(ver(x, "200")["lastplayed"].toString(), "1");
        x = Vdf::definir("\"UserLocalConfigStore\"\n{\n}\n", onde("1"), "q");
        QCOMPARE(ver(x, "1")["launchoptions"].toString(), "q");
        for (const char *ruim : {"", "lixo", "\"Outra\"\n{\n}\n", "\"UserLocalConfigStore\"\n{\n\t\"Software\"\n\t{\n"}) QVERIFY2(Vdf::definir(ruim, onde("1"), "q").isEmpty(), ruim);
    }
    void ajustesNosJogosDaSteam()
    {
        QTemporaryDir d;
        const QString casa = d.path() + "/casa", r = casa + "/.local/share/Steam", conf = r + "/userdata/1000/config/localconfig.vdf", dados = d.path() + "/dados";
        criar(r + "/config/loginusers.vdf", "\"users\" { \"76561197960266728\" { \"PersonaName\" \"V\" \"MostRecent\" \"1\" } }");
        const QByteArray original = "\"UserLocalConfigStore\"\n{\n\t\"Software\"\n\t{\n\t\t\"Valve\"\n\t\t{\n\t\t\t\"Steam\"\n\t\t\t{\n\t\t\t\t\"apps\"\n\t\t\t\t{\n\t\t\t\t\t\"10\"\n\t\t\t\t\t{\n\t\t\t\t\t\t\"LaunchOptions\"\t\t\"FOO=1 %command% -x\"\n\t\t\t\t\t}\n\t\t\t\t\t\"20\"\n\t\t\t\t\t{\n\t\t\t\t\t\t\"LaunchOptions\"\t\t\"-novid\"\n\t\t\t\t\t}\n\t\t\t\t}\n\t\t\t}\n\t\t}\n\t}\n}\n";
        criar(conf, original);
        for (int i : {10, 20, 30}) criar(r + QString("/steamapps/appmanifest_%1.acf").arg(i), QString("\"AppState\" { \"appid\" \"%1\" \"name\" \"J%1\" \"StateFlags\" \"4\" \"installdir\" \"j%1\" }").arg(i).toUtf8());
        Steam s(casa);
        QCOMPARE(s.jogos().size(), 3);
        OpcoesSteam o(&s, dados);
        for (const char *t : {"", "-novid", "FOO=1 %command% -x", "gamemoderun %command%", "A='b c' mangohud %command%"}) {
            const QString j = o.juntar(t, 7);
            QVERIFY(OpcoesSteam::tem(j) && j.count("%command%") == 1);
            QCOMPARE(OpcoesSteam::separar(j), QString(t));
            QCOMPARE(o.juntar(j, 7), j);                       // de novo não repete
        }
        const auto opcoes = [&](const char *id) { return Vdf::ler(conf)["userlocalconfigstore"].toMap()["software"].toMap()["valve"].toMap()["steam"].toMap()["apps"].toMap()[id].toMap()["launchoptions"].toString(); };
        o.ajustar(OpcoesSteam::linhas(true, "fps"));
        QCOMPARE(o.escrever(), 3);
        QVERIFY(o.pronto(10) && o.pronto(20) && o.pronto(30));
        QVERIFY(opcoes("10").startsWith("FOO=1 sh -c '") && opcoes("10").endsWith("cronos-jogo 10 %command% -x"));
        QVERIFY(opcoes("20").endsWith("cronos-jogo 20 %command% -novid"));
        QFile c(conf + ".antes-do-cronos");
        QVERIFY(c.open(QIODevice::ReadOnly) && c.readAll() == original);
        QCOMPARE(o.escrever(), 0);                             // já está tudo lá

        // A chamada de verdade, pelo shell, como a Steam faz.
        const QString bin = d.path() + "/bin";
        criar(bin + "/gamemoderun", "#!/bin/sh\necho gamemode\nexec \"$@\"\n");
        criar(bin + "/mangohud", "#!/bin/sh\necho mangohud\nexec \"$@\"\n");
        criar(bin + "/jogo de teste", "#!/bin/sh\necho \"$FOO|$MANGOHUD_CONFIG\"\nfor a in \"$@\"; do echo \"[$a]\"; done\n");
        criar(bin + "/proton", "#!/bin/sh\nexec \"$2\" \"$3\"\n");
        for (const char *x : {"gamemoderun", "mangohud", "jogo de teste", "proton"}) QFile::setPermissions(bin + '/' + x, QFile::ReadOwner | QFile::ExeOwner);
        const auto rodar = [&](QString linha, const QString &comando, const QStringList &extra = {}) {
            QProcess p;
            QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
            e.insert("PATH", bin + ":" + e.value("PATH"));
            e.remove("XDG_RUNTIME_DIR");
            for (const QString &x : extra) e.insert(x.section('=', 0, 0), x.section('=', 1));
            p.setProcessEnvironment(e);
            p.start("/bin/sh", {"-c", linha.replace("%command%", comando)});
            p.waitForFinished(10000);
            return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
        };
        criar(dados + "/steam/jogos/10", "ruim; rm=1\n2X=3\n");
        const QString jogo = "'" + bin + "/jogo de teste' 'a b'", fim = "|fps_only,position=top-left\n[a b]\n[-x]";
        QCOMPARE(rodar(opcoes("10"), jogo), "gamemode\nmangohud\n1" + fim);
        QCOMPARE(rodar(opcoes("10"), jogo, {"MANGOHUD_CONFIG=meu"}), "gamemode\nmangohud\n1|meu\n[a b]\n[-x]");      // o que a pessoa escreveu vale mais
        QVERIFY(!rodar(opcoes("10"), "'" + bin + "/proton' run " + jogo).contains("mangohud\n"));
        o.ajustar({});
        QCOMPARE(rodar(opcoes("10"), jogo), "1|\n[a b]\n[-x]");
        QVERIFY(QFile::remove(dados + "/steam/jogo"));          // o CronOS foi apagado: o jogo abre igual
        QCOMPARE(rodar(opcoes("10"), jogo), "1|\n[a b]\n[-x]");

        // A pessoa apagou a chamada na Steam: não volta sozinha. Se pedir, volta.
        QVERIFY(QFile::remove(conf));
        criar(conf, original);
        QCOMPARE(o.escrever(), 0);
        QVERIFY(o.retirado(10) && !o.pronto(10));
        o.devolver("10");
        QVERIFY(o.pronto(10) && !o.pronto(20));

        // Com a Steam aberta: fecha só se houver o que aplicar, e espera ela sair.
        QProcess viva;
        viva.start("bash", {"-c", "exec -a steam sleep 60"});
        QVERIFY(viva.waitForStarted());
        criar(d.path() + "/x", "");
        QFile::copy("/bin/sleep", d.path() + "/steam");
        viva.kill(); viva.waitForFinished();
        viva.start(d.path() + "/steam", {"60"});
        QVERIFY(viva.waitForStarted());
        criar(casa + "/.steam/steam.pid", QByteArray::number(viva.processId()));
        s.verificarAberta();
        QVERIFY(s.aberta());
        o.definirTempos(20, 3000);
        int fechou = 0, abriu = 0;
        bool livre = false;
        o.definirFechar([&] { ++fechou; QTimer::singleShot(100, &viva, [&] { viva.kill(); }); });
        o.definirLivre([&] { return livre; });
        o.devolver("20");
        QCOMPARE(o.escrever(), 0);                             // aberta: não toca no arquivo
        const auto preparar = [&] { o.preparar(20, {}, [&] { ++abriu; }); };
        preparar();
        QVERIFY(abriu == 1 && !fechou);                        // nada a aplicar
        o.ajustar(OpcoesSteam::linhas(true, ""));
        QSignalSpy aviso(&o, &OpcoesSteam::avisou);
        preparar();
        QVERIFY(abriu == 2 && !fechou && aviso.count() == 1);  // baixando ou com jogo: não fecha
        livre = true;
        preparar();
        QCOMPARE(abriu, 2);
        QTRY_COMPARE(abriu, 3);
        QVERIFY(fechou == 1 && o.pronto(20));
        QVERIFY(o.retirarDeTodos().startsWith("Pronto"));
        QCOMPARE(opcoes("10"), "FOO=1 %command% -x");
        QCOMPARE(opcoes("20"), "-novid");
        QCOMPARE(o.escrever(), 0);
        QVERIFY(!OpcoesSteam(&s, dados).ativo());
        o.religar();
        QVERIFY(o.pronto(10));
    }
    void memoriaDaSteam()
    {
        QTemporaryDir d;
        const QString r = d.path(), proc = r + "/proc", cg = r + "/sys/fs/cgroup/user/steam.scope";
        const auto processo = [&](int pid, int pai, const char *nome, const char *linha = "") {
            criar(proc + QString("/%1/stat").arg(pid), QString("%1 (%2) S %3 0").arg(pid).arg(nome).arg(pai).toUtf8());
            criar(proc + QString("/%1/comm").arg(pid), QByteArray(nome) + '\n');
            criar(proc + QString("/%1/cmdline").arg(pid), QByteArray(linha).replace(' ', '\0'));
            criar(proc + QString("/%1/cgroup").arg(pid), "0::/user/steam.scope\n");
        };
        processo(100, 1, "steam.sh"); processo(101, 100, "steam"); processo(102, 101, "steamwebhelper"); processo(103, 101, "bash");
        processo(200, 101, "reaper", "reaper SteamLaunch AppId=7 -- jogo"); processo(201, 200, "jogo.exe");
        const auto grupo = [&](const char *pids) { criar(cg + "/cgroup.procs", pids); };
        const QByteArray zram = "Filename Type Size Used Priority\n/dev/zram0 partition 8000000 1000 100\n";
        criar(proc + "/swaps", "Filename Type Size Used Priority\n");
        criar(cg + "/memory.current", QByteArray::number(570ll << 20));
        criar(cg + "/memory.swap.current", "0");
        criar(cg + "/memory.stat", "anon 500000000\nworkingset_refault_anon 10\n");
        criar(cg + "/memory.reclaim", "");
        criar(r + "/sys/block/zram0/mm_stat", "400000000 90000000 100000000 0 0 0 0 0\n");
        grupo("100\n101\n102\n103\n200\n201\n");
        Processos::definirProc(proc);
        const auto voltar = qScopeGuard([] { Processos::definirProc("/proc"); });
        QCOMPARE(SteamLeve::grupoDe("1:cpu:/x\n0::/a/b\n"), "/a/b");
        SteamLeve s(d.path() + "/estado", r);
        s.definirTempos(600000, 600000);
        QList<qint64> movidos;
        s.definirAgrupar([&](const QList<qint64> &l) { movidos = l; return true; });
        s.situacao(101, true);
        s.passo();
        QCOMPARE(s.estado(), "semSwap");
        criar(proc + "/swaps", zram);
        s.passo();                                              // o jogo está junto: primeiro ele sai
        QVERIFY(movidos.contains(200) && movidos.contains(201) && movidos.size() == 2);
        QFile rec(cg + "/memory.reclaim");
        QCOMPARE(rec.size(), 0);
        grupo("100\n101\n102\n103\n999\n");
        processo(999, 1, "plasmashell");
        s.passo();                                              // outro programa no grupo: não recolhe nada
        QCOMPARE(s.estado(), "misturada");
        QCOMPARE(rec.size(), 0);
        grupo("100\n101\n102\n103\n");
        QSignalSpy mudou(&s, &SteamLeve::mudou);
        s.passo();
        QCOMPARE(s.estado(), "ativo");
        QTRY_VERIFY(!s.medida().isEmpty());
        QVERIFY(rec.size() > 0);
        QCOMPARE(s.medida()["antes"].toLongLong(), 570ll << 20);
        QVERIFY(qAbs(s.compressao() - 0.25) < 0.01);
        QVERIFY(!SteamLeve(d.path() + "/estado", r).medida().isEmpty());       // a tela mostra a última depois do jogo
        // Fora do segundo plano, para.
        s.situacao(101, false);
        QCOMPARE(s.estado(), "parado");
        // Sem o systemd do usuário, o comando fica como é.
        const QByteArray antes = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", d.path().toUtf8());
        QCOMPARE(SteamLeve::separado({"steam", "-silent"}, "x"), (QStringList{"steam", "-silent"}));
        qputenv("XDG_RUNTIME_DIR", antes);
    }
    void visualCpp()
    {
        // Um programa de Windows só com a tabela de importação.
        const auto exe = [](bool x64, const QStringList &dlls, bool atrasada = false) {
            QByteArray b(4096, '\0');
            const auto p16 = [&](int i, quint16 v) { qToLittleEndian(v, b.data() + i); };
            const auto p32 = [&](int i, quint32 v) { qToLittleEndian(v, b.data() + i); };
            b.replace(0, 2, "MZ"); p32(60, 128); b.replace(128, 4, QByteArray("PE\0\0", 4));
            const int op = 152, dirs = op + (x64 ? 112 : 96), tam = (x64 ? 112 : 96) + 128;
            p16(134, 1); p16(148, quint16(tam)); p16(op, x64 ? 0x20b : 0x10b);
            p32(dirs + (atrasada ? 13 : 1) * 8, 0x1000);
            const int sec = op + tam;
            p32(sec + 8, 0x1000); p32(sec + 12, 0x1000); p32(sec + 16, 3072); p32(sec + 20, 1024);
            int nome = 1024 + 1024;
            for (int i = 0; i < dlls.size(); ++i) {
                p32(1024 + i * (atrasada ? 32 : 20) + (atrasada ? 4 : 12), quint32(nome - 1024 + 0x1000));
                b.replace(nome, dlls[i].size(), dlls[i].toLatin1());
                nome += int(dlls[i].size()) + 1;
            }
            return b;
        };
        QTemporaryDir d;
        const QString j = d.path() + "/jogo", w = d.path() + "/win", c = w + "/drive_c/windows";
        criar(j + "/a.exe", exe(true, {"KERNEL32.dll", "VCRUNTIME140.dll", "VCRUNTIME140_1.dll"}));
        const auto p = VisualC::ler(j + "/a.exe");
        QVERIFY(p.ok && p.x64);
        QCOMPARE(p.bibliotecas, (QStringList{"kernel32.dll", "vcruntime140.dll", "vcruntime140_1.dll"}));
        QCOMPARE(VisualC::ler(QCoreApplication::applicationFilePath()).ok, false);
        criar(j + "/cortado.exe", exe(true, {"MSVCP140.dll"}).left(200));
        VisualC::ler(j + "/cortado.exe");
        QFile::remove(j + "/cortado.exe");
        QCOMPARE(VisualC::chaveDe("msvcr120.dll", false), "12-x86");
        QCOMPARE(VisualC::chaveDe("mfc140u.dll", true), "14-x64");
        for (const char *x : {"msvcrt.dll", "msvcp140d.dll", "ucrtbase.dll", "kernel32.dll"}) QVERIFY2(VisualC::chaveDe(x, true).isEmpty(), x);
        QCOMPARE(VisualC::precisa({"", j, "", w}), QStringList{"14-x64"});
        criar(j + "/Projeto/Binaries/Win64/P-Win64-Shipping.exe", exe(true, {"MSVCP120.dll"}, true));      // carga atrasada
        criar(j + "/velho.dll", exe(false, {"MSVCR100.dll"}));
        criar(j + "/vc_redist.x64.exe", exe(false, {"MSVCR90.dll"}));       // instalador que veio junto: não é o jogo
        QCOMPARE(VisualC::precisa({"", j, "", w}), (QStringList{"10-x86", "12-x64", "14-x64"}));
        criar(j + "/msvcr100.dll", "MZ");                       // o jogo trouxe a dele
        QCOMPARE(VisualC::precisa({"", j, "", w}), (QStringList{"12-x64", "14-x64"}));

        // A imitação do Proton não conta como instalada.
        const QByteArray wine = QByteArray("MZ") + QByteArray(62, '\0') + "Wine builtin DLL", deles = exe(true, {"KERNEL32.dll"});
        QDir().mkpath(c + "/syswow64");
        criar(c + "/system32/vcruntime140.dll", wine);
        criar(c + "/system32/msvcp140.dll", wine);
        QVERIFY(!VisualC::tem(w, "14-x64"));
        criar(c + "/system32/vcruntime140.dll", deles);
        QVERIFY(!VisualC::tem(w, "14-x64"));
        criar(c + "/system32/msvcp140.dll", deles);
        QVERIFY(VisualC::tem(w, "14-x64") && !VisualC::tem(w, "14-x86"));
        QVERIFY(!VisualC::tem(w, "9-x86"));
        criar(c + "/winsxs/x86_microsoft.vc90.crt_1fc_9.0.1_x/msvcr90.dll", deles);
        QVERIFY(VisualC::tem(w, "9-x86"));

        for (const char *v : {"14", "12", "11", "10", "9"}) for (const char *a : {"-x64", "-x86"}) QVERIFY(VisualC::enderecoOficial(QUrl(VisualC::pacote(QString(v) + a).url)));
        for (const char *u : {"http://aka.ms/x", "https://aka.ms.exemplo.com/x", "https://microsoft.com.br/x", "https://xmicrosoft.com/", "file:///x"}) QVERIFY2(!VisualC::enderecoOficial(QUrl(u)), u);

        // Do começo ao fim, com um "Proton" que copia as bibliotecas.
        QByteArray inst = exe(false, {"KERNEL32.dll"}) + QByteArray(1 << 20, 'x') + "Microsoft Corporation";
        qToLittleEndian(quint32(4096), inst.data() + 152 + 96 + 32);
        qToLittleEndian(quint32(inst.size() - 4096), inst.data() + 152 + 96 + 36);
        criar(d.path() + "/cache/visualc/12-x64.exe", inst);
        QVERIFY(VisualC::pareceInstalador(d.path() + "/cache/visualc/12-x64.exe"));
        criar(d.path() + "/curto.exe", inst.left(inst.size() - 5));
        QVERIFY(!VisualC::pareceInstalador(d.path() + "/curto.exe"));
        const QString proton = d.path() + "/proton";
        criar(proton, "#!/bin/sh\necho \"$W $*\" > '" + d.path().toUtf8() + "/pedido'\n[ -e '" + d.path().toUtf8() + "/falha' ] && exit 5\ncp '" + (c + "/system32/msvcp140.dll").toUtf8() + "' '" + (c + "/system32/msvcr120.dll").toUtf8() + "'\ncp '" + (c + "/system32/msvcp140.dll").toUtf8() + "' '" + (c + "/system32/msvcp120.dll").toUtf8() + "'\nexit 10\n");
        QFile::setPermissions(proton, QFile::ReadOwner | QFile::ExeOwner);
        VisualC v(d.path() + "/cache", d.path(), QProcessEnvironment::systemEnvironment());
        v.definirLocal([&](const QString &) { return VisualC::Local{"Jogo", j, "", w}; });
        v.definirProton([&](const QString &) { return VisualC::Comando{{proton, "rodar"}, {{"W", w}}, w, {}}; });
        QSignalSpy visto(&v, &VisualC::visto), fim(&v, &VisualC::terminou);
        v.procurar("x");
        QTRY_COMPARE(visto.count(), 1);
        QCOMPARE(visto[0][1].toStringList(), QStringList{"12-x64"});
        QCOMPARE(visto[0][2].toString(), "Visual C++ 2013");
        criar(d.path() + "/falha", "");
        v.instalar("x");
        QVERIFY(v.instalando());
        QTRY_COMPARE(fim.count(), 1);
        QVERIFY(!fim[0][1].toBool() && fim[0][2].toString().contains("código 5") && !v.instalando());
        QFile::remove(d.path() + "/falha");
        v.instalar("x");
        QTRY_COMPARE(fim.count(), 2);
        QVERIFY2(fim[1][1].toBool(), qPrintable(fim[1][2].toString()));      // o código de saída não importa: importa o que ficou lá
        QFile ped(d.path() + "/pedido");
        QVERIFY(ped.open(QIODevice::ReadOnly));
        QCOMPARE(QString(ped.readAll()).trimmed(), w + " rodar " + d.path() + "/cache/visualc/12-x64.exe /install /quiet /norestart");
        v.procurar("x");
        QTRY_COMPARE(visto.count(), 2);
        QVERIFY(visto[1][1].toStringList().isEmpty());
        v.ignorar("x", true);
        QVERIFY(VisualC(d.path() + "/cache", d.path(), {}).ignorado("x"));
    }
    void visualCFontes()
    {
        // Um programa com "assinatura", do tamanho mínimo
        auto prog = [](char marca) {
            QByteArray b(4096, '\0');
            b.replace(0, 2, "MZ"); qToLittleEndian(quint32(128), b.data() + 60); b.replace(128, 4, QByteArray("PE\0\0", 4)); qToLittleEndian(quint16(0x10b), b.data() + 152);
            b += QByteArray(1 << 20, marca) + "Microsoft Corporation";
            qToLittleEndian(quint32(4096), b.data() + 152 + 96 + 32); qToLittleEndian(quint32(b.size() - 4096), b.data() + 152 + 96 + 36);
            return b;
        };
        QTemporaryDir d;
        const QString j = d.path() + "/jogo", w = d.path() + "/win", s32 = w + "/drive_c/windows/system32", cache = d.path() + "/c/visualc", down = d.path() + "/Downloads";
        QDir().mkpath(down);
        // Os que vêm com o jogo: o certo pela pasta e pelo nome, o mais novo primeiro
        criar(j + "/_CommonRedist/vcredist/2013/vcredist_x64.exe", prog('3'));
        criar(j + "/_CommonRedist/vcredist/2019/VC_redist.x64.exe", prog('9'));
        criar(j + "/_CommonRedist/vcredist/2022/VC_redist.x64.exe", prog('2'));
        criar(j + "/_CommonRedist/vcredist/2022/VC_redist.x86.exe", prog('6'));
        criar(j + "/Engine/Extras/Redist/en-us/vc_redist.x64.exe", prog('e'));
        criar(j + "/falso/vc_redist.x64.exe", "MZ nada");
        const VisualC::Local l{"Jogo", j, "", w};
        const QStringList t = VisualC::trazidos(l, "14-x64");
        QCOMPARE(t.size(), 3);
        QVERIFY(t[0].contains("/2022/") && t[1].contains("/2019/"));
        QCOMPARE(VisualC::trazidos(l, "12-x64"), QStringList{j + "/_CommonRedist/vcredist/2013/vcredist_x64.exe"});
        QCOMPARE(VisualC::trazidos(l, "14-x86").size(), 1);
        QVERIFY(VisualC::trazidos(l, "10-x64").isEmpty());

        // Um "Proton" que instala, a não ser que o instalador seja o da lista de recusados
        const QByteArray deles = prog('d').left(4096);
        const QString proton = d.path() + "/proton";
        criar(d.path() + "/dll", deles);
        criar(proton, "#!/bin/sh\necho \"$1\" >> '" + d.path().toUtf8() + "/usados'\ncase \"$1\" in */2022/*) [ -e '" + d.path().toUtf8() + "/recusa' ] && exit 3;; esac\nmkdir -p '" + s32.toUtf8() + "'\nfor n in vcruntime140 msvcp140; do cp '" + d.path().toUtf8() + "/dll' '" + s32.toUtf8() + "/'$n.dll; done\n");
        QFile::setPermissions(proton, QFile::ReadOwner | QFile::ExeOwner);
        // O jogo pede o Visual C++ 14
        QByteArray e(4096, '\0');
        e.replace(0, 2, "MZ"); qToLittleEndian(quint32(128), e.data() + 60); e.replace(128, 4, QByteArray("PE\0\0", 4)); qToLittleEndian(quint16(1), e.data() + 134); qToLittleEndian(quint16(240), e.data() + 148);
        qToLittleEndian(quint16(0x20b), e.data() + 152); qToLittleEndian(quint32(0x1000), e.data() + 152 + 112 + 8);
        for (const auto &[o, v] : {std::pair{8, 0x1000}, std::pair{12, 0x1000}, std::pair{16, 3072}, std::pair{20, 1024}}) qToLittleEndian(quint32(v), e.data() + 392 + o);
        qToLittleEndian(quint32(0x1400), e.data() + 1024 + 12); e.replace(2048, 16, "VCRUNTIME140.dll");
        criar(j + "/jogo.exe", e);

        QTcpServer s;
        QVERIFY(s.listen(QHostAddress::LocalHost));
        QStringList pedidos;
        const QByteArray bom = prog('n');
        connect(&s, &QTcpServer::newConnection, this, [&] {
            while (QTcpSocket *c = s.nextPendingConnection()) connect(c, &QTcpSocket::readyRead, c, [&, c] {
                const QString q = QString::fromLatin1(c->readAll()).section(' ', 1, 1);
                pedidos << q;
                const QByteArray corpo = q == "/pagina" ? QByteArray("<!DOCTYPE html><html>calma</html>") : bom;
                c->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(corpo.size()) + "\r\n\r\n" + (q == "/meio" ? corpo.left(500000) : corpo));
                c->disconnectFromHost();
            });
        });
        const QString base = QString("http://127.0.0.1:%1").arg(s.serverPort());
        QStringList enderecos{"/pagina", "/meio", "/bom"};
        auto novo = [&] {
            auto v = std::make_unique<VisualC>(d.path() + "/c", d.path(), QProcessEnvironment::systemEnvironment());
            v->definirDownloads(down);
            v->definirLocal([&](const QString &) { return VisualC::Local{"Jogo", j, "", w}; });
            v->definirProton([&](const QString &) { return VisualC::Comando{{proton}, {}, w, {}}; });
            v->definirOficial([&](const QUrl &u) { return u.host() == "127.0.0.1"; });
            v->definirPacotes([&](const QString &k) { QStringList o; for (const QString &x : enderecos.mid(1)) o << base + x; return VisualC::Pacote{k, "Visual C++", base + enderecos[0], {}, o}; });
            return v;
        };
        auto usados = [&] { QFile f(d.path() + "/usados"); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts) : QStringList(); };
        auto rodar = [&](VisualC &v) {
            QFile::remove(d.path() + "/usados");
            QDir(w).removeRecursively();
            pedidos.clear();
            QSignalSpy visto(&v, &VisualC::visto), fim(&v, &VisualC::terminou);
            v.procurar("x");
            if (!visto.wait(5000) || visto[0][1].toStringList() != QStringList{"14-x64"}) return QString("não pediu");
            v.instalar("x");
            if (fim.isEmpty()) fim.wait(20000);
            return fim.size() != 1 ? QString("sem fim") : fim[0][1].toBool() ? QString() : fim[0][2].toString();
        };
        {   // O que veio com o jogo, sem internet nenhuma
            auto v = novo();
            QCOMPARE(rodar(*v), QString());
            QVERIFY(pedidos.isEmpty() && usados().size() == 1 && usados()[0].contains("/2022/"));
            QVERIFY(VisualC::preferencia(w).contains("vcruntime140_1=n,b"));
            // O primeiro não instala: passa ao seguinte
            criar(d.path() + "/recusa", "");
            QCOMPARE(rodar(*v), QString());
            QVERIFY(pedidos.isEmpty() && usados().size() == 2 && usados()[1].contains("/2019/"));
        }
        QDir(j + "/_CommonRedist").removeRecursively();
        QDir(j + "/Engine").removeRecursively();
        {   // Uma página, depois um arquivo pela metade, depois o certo
            auto v = novo();
            QCOMPARE(rodar(*v), QString());
            QCOMPARE(pedidos, (QStringList{"/pagina", "/meio", "/bom"}));
            QCOMPARE(usados(), QStringList{cache + "/14-x64.exe"});
            QCOMPARE(QDir(cache).entryList({"baixando*"}).size(), 0);
            // Na próxima vez, não baixa
            QCOMPARE(rodar(*v), QString());
            QVERIFY(pedidos.isEmpty());
        }
        QFile::remove(cache + "/14-x64.exe");
        {   // Só páginas: diz o que houve, e registra
            enderecos = {"/pagina"};
            auto v = novo();
            const QString m = rodar(*v);
            QVERIFY2(m.contains("mandou uma página") && m.contains("Downloads"), qPrintable(m));
            QFile r(cache + "/registro-download.txt");
            QVERIFY(r.open(QIODevice::ReadOnly));
            const QByteArray x = r.readAll();
            QVERIFY(x.contains("3c 21 44 4f") && x.contains("/pagina") && x.contains("HTTP 200"));
            // A pessoa deixou o arquivo em Downloads
            criar(down + "/VC_redist.x64 (1).exe", bom);
            criar(down + "/VC_redist.x64.exe", "<html>");
            QCOMPARE(rodar(*v), QString());
            QVERIFY(pedidos.isEmpty() && usados()[0].contains("/Downloads/"));
        }
        {   // Adiantar: baixa calado, e quem pede no meio passa na frente
            enderecos = {"/bom"};
            QDir(down).removeRecursively();
            auto v = novo();
            QSignalSpy fim(v.get(), &VisualC::terminou);
            QFile::remove(d.path() + "/usados");
            v->adiantar();
            QVERIFY(!v->instalando());
            QTRY_VERIFY(QFile::exists(cache + "/14-x64.exe") && QFile::exists(cache + "/14-x86.exe"));
            QVERIFY(fim.isEmpty() && usados().isEmpty());
            QFile::remove(cache + "/14-x64.exe");
            v->adiantar();
            QCOMPARE(rodar(*v), QString());
        }
    }
    void espacoEmDisco()
    {
        QTemporaryDir d;
        const QString c = QFileInfo(d.path()).canonicalFilePath() + "/casa", apps = c + "/Steam/steamapps";
        const QByteArray mega(1024 * 1024, 'x');
        auto encher = [&](const QString &arq, int mb) { criar(arq, mega.repeated(mb)); };
        encher(apps + "/common/Um/a.bin", 3);
        criar(apps + "/appmanifest_10.acf", "x");
        encher(apps + "/shadercache/10/s", 1);
        encher(apps + "/shadercache/99/s", 2);
        encher(apps + "/compatdata/99/pfx/save", 1);
        encher(c + "/Jogos/Dois/b.bin", 4);
        QVERIFY(::link(QFile::encodeName(c + "/Jogos/Dois/b.bin").constData(), QFile::encodeName(c + "/Jogos/Dois/c.bin").constData()) == 0);
        encher(c + "/Fotos/f", 2);
        encher(c + "/.cache/thumbnails/t", 1);
        encher(c + "/.cache/mesa_shader_cache_db/i", 1);
        QVERIFY(QFile::link(c + "/Fotos", c + "/atalho"));
        const auto perto = [](double b, double mb) { return std::abs(b / 1048576 - mb) < 0.3; };
        QVERIFY(perto(Armazenamento::tamanho(c + "/Jogos/Dois"), 4));    // dois nomes, um arquivo só
        QVERIFY(perto(Armazenamento::tamanho(c, {c + "/Jogos/Dois", apps}), 4));
        Armazenamento a(c, d.path() + "/estado");
        QStringList avisos;
        connect(&a, &Armazenamento::avisou, this, [&](const QString &t) { avisos << t; });
        QString pastaDois = c + "/Jogos/Dois", impedido;
        a.definirFontes([&] { return Armazenamento::Fontes{{{"steam-10", "Um", apps + "/common/Um", "steam"}, {"gog-2", "Dois", pastaDois, "gog"}}, {apps + "/compatdata"}, {apps}, {}}; });
        bool aceita = true;
        a.definirRegistro([&](const Armazenamento::Jogo &, const QString &nova, std::function<void(const QString &)> pronto) { if (aceita) pastaDois = nova; pronto(aceita ? QString() : QString("recusado")); });
        a.definirImpedimento([&](const QString &) { return impedido; });
        a.atualizar();
        QTRY_VERIFY_WITH_TIMEOUT(!a.medindo(), 10000);
        QVERIFY(perto(a.resumo()["jogos"].toDouble(), 7));
        QVERIFY(perto(a.resumo()["proton"].toDouble(), 1));
        QCOMPARE(a.jogos().first().toMap()["id"].toString(), "gog-2");
        QHash<QString, double> cache;
        for (const QVariant &v : a.limpezas()) cache[v.toMap()["id"].toString()] = v.toMap()["bytes"].toDouble();
        QVERIFY(perto(cache["orfaos"], 2) && perto(cache["steam"], 1) && perto(cache["mesa"], 1) && perto(cache["miniaturas"], 1));
        // A limpeza automática não toca em saves, jogos nem nos shaders em uso.
        QVERIFY(!a.conferir(0));
        QVERIFY(a.conferir(1e18));
        QTRY_VERIFY_WITH_TIMEOUT(!a.limpando() && !a.medindo(), 10000);
        QVERIFY(!QFile::exists(apps + "/shadercache/99") && !QFile::exists(c + "/.cache/thumbnails"));
        QVERIFY(QFile::exists(apps + "/shadercache/10/s") && QFile::exists(apps + "/compatdata/99/pfx/save") && QFile::exists(c + "/Fotos/f"));
        QVERIFY(!a.conferir(1e18));   // não fica repetindo
        // Mover: recusas, volta atrás e sucesso.
        const QString novo = QFileInfo(d.path()).canonicalFilePath() + "/outro";
        QVERIFY(!a.mover("steam-10", novo).isEmpty());
        QVERIFY(!a.mover("gog-2", c + "/Jogos").isEmpty());
        QVERIFY(!a.mover("gog-2", pastaDois + "/dentro").isEmpty());
        impedido = "aberto";
        QCOMPARE(a.mover("gog-2", novo), "aberto");
        impedido.clear();
        aceita = false;
        QCOMPARE(a.mover("gog-2", novo), "");
        QCOMPARE(a.movendo(), "gog-2");
        QTRY_VERIFY_WITH_TIMEOUT(a.movendo().isEmpty() && !a.medindo(), 10000);
        QVERIFY(avisos.last() == "recusado" && QFile::exists(c + "/Jogos/Dois/b.bin") && !QFile::exists(novo + "/Dois"));
        aceita = true;
        QCOMPARE(a.mover("gog-2", novo), "");
        QTRY_VERIFY_WITH_TIMEOUT(a.movendo().isEmpty() && !a.medindo(), 10000);
        QVERIFY(!QFile::exists(c + "/Jogos/Dois") && QFile::exists(novo + "/Dois/b.bin") && pastaDois == novo + "/Dois");
        // Outro disco de verdade: cancelar não deixa sobra, e a cópia completa apaga o original.
        QTemporaryDir memoria("/dev/shm/cronos-XXXXXX");
        if (!memoria.isValid() || QStorageInfo(memoria.path()).bytesAvailable() < 1200000000LL) return;
        QCOMPARE(a.mover("gog-2", memoria.path()), "");
        a.cancelarMudanca();
        QTRY_VERIFY_WITH_TIMEOUT(a.movendo().isEmpty() && !a.medindo(), 10000);
        QVERIFY2(avisos.last().contains("cancelada"), qPrintable(avisos.last()));
        QVERIFY(QDir(memoria.path()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot) && QFile::exists(novo + "/Dois/b.bin"));
        QCOMPARE(a.mover("gog-2", memoria.path()), "");
        QTRY_VERIFY_WITH_TIMEOUT(a.movendo().isEmpty() && !a.medindo(), 10000);
        QVERIFY(!QFile::exists(novo + "/Dois") && QFileInfo(memoria.path() + "/Dois/b.bin").size() == 4 << 20);
    }
    void copiaDeJogo()
    {
        QTemporaryDir d;
        const QString de = d.path() + "/a", para = d.path() + "/b";
        criar(de + "/.oculto/x", "um");
        criar(de + "/exe", QByteArray(9 << 20, 'z'));
        QVERIFY(QFile::link("exe", de + "/atalho"));
        ::chmod(QFile::encodeName(de + "/exe").constData(), 0755);
        double n = 0;
        QCOMPARE(Armazenamento::copiar(de, para, [&](double x) { n += x; return true; }), "");
        QCOMPARE(n, double((9 << 20) + 2));
        QVERIFY(QFileInfo(para + "/exe").isExecutable() && QFileInfo(para + "/exe").size() == 9 << 20);
        QCOMPARE(QFileInfo(para + "/exe").lastModified(), QFileInfo(de + "/exe").lastModified());
        QCOMPARE(QFile::symLinkTarget(para + "/atalho"), para + "/exe");
        QVERIFY(QFile::exists(para + "/.oculto/x"));
        QCOMPARE(Armazenamento::copiar(de, d.path() + "/c", [](double) { return false; }), "cancelado");
        // O launcher morreu no meio de uma cópia: a sobra some na próxima abertura.
        criar(d.path() + "/estado/mudanca.txt", (d.path() + "/.Jogo.cronos-movendo").toUtf8());
        criar(d.path() + "/.Jogo.cronos-movendo/x", "1");
        Armazenamento a(d.path(), d.path() + "/estado");
        QTRY_VERIFY(!QFile::exists(d.path() + "/.Jogo.cronos-movendo"));
        QVERIFY(QFile::exists(de + "/exe"));
        // Disco de verdade por trás da partição e da criptografia.
        const QString s = d.path() + "/sys";
        criar(s + "/devices/pci/nvme/nvme0/nvme0n1/size", "2000409264");
        criar(s + "/devices/pci/nvme/nvme0/nvme0n1/nvme0n1p3/partition", "3");
        criar(s + "/devices/pci/nvme/nvme0/nvme0n1/device/model", "KINGSTON SNV2S1000G  ");
        criar(s + "/devices/pci/nvme/nvme0/nvme0n1/device/device/current_link_speed", "16.0 GT/s PCIe");
        criar(s + "/devices/pci/nvme/nvme0/nvme0n1/device/device/current_link_width", "4");
        QDir().mkpath(s + "/devices/virtual/dm-0/slaves");
        QDir().mkpath(s + "/class/block");
        QVERIFY(QFile::link(s + "/devices/pci/nvme/nvme0/nvme0n1/nvme0n1p3", s + "/class/block/nvme0n1p3"));
        QVERIFY(QFile::link(s + "/devices/pci/nvme/nvme0/nvme0n1/nvme0n1p3", s + "/devices/virtual/dm-0/slaves/nvme0n1p3"));
        QVERIFY(QFile::link(s + "/devices/virtual/dm-0", s + "/class/block/dm-0"));
        for (const char *x : {"/dev/nvme0n1p3", "/dev/dm-0"}) {
            const auto f = Armazenamento::fisico(s, x);
            QCOMPARE(f["tipo"].toString(), "nvme");
            QCOMPARE(f["modelo"].toString(), "KINGSTON SNV2S1000G");
            QCOMPARE(f["ligacao"].toString(), "PCIe 4.0 x4");
        }
    }
    void redesSemFio()
    {
        QCOMPARE(RedeLocal::campos("a\\:b:c:"), (QStringList{"a:b", "c", ""}));
        const auto l = RedeLocal::lerRedes(" :Casa:40:WPA2:/ap/1\n*:Casa:35:WPA2:/ap/2\n :Forte:90::/ap/3\n :Salva:20:WPA2:/ap/4\n ::70:WPA2:/ap/5\n :Uni:50:WPA2 802.1X:/ap/6\n", {"Salva"});
        QCOMPARE(l.size(), 4);
        QCOMPARE(l[0].toMap()["caminho"].toString(), "/ap/2");   // o mesmo nome duas vezes: vale o conectado
        QCOMPARE(l[1].toMap()["nome"].toString(), "Salva");
        QVERIFY(!l[2].toMap()["protegida"].toBool());
        QVERIFY(l[3].toMap()["empresa"].toBool());
    }
    void saidasDeSom()
    {
        Som s;
        QVERIFY(s.ler(js("[{'name':'hdmi','description':'TV','mute':false,'volume':{'front-left':{'value_percent':'65%'},'front-right':{'value_percent':'70%'}}},{'name':'usb','description':'Fone','mute':true,'volume':{}}]"), "hdmi\n"));
        QCOMPARE(s.volume(), 70);
        QCOMPARE(s.saidas().size(), 2);
        QVERIFY(!s.mudo());
        QVERIFY(!s.ler("lixo", ""));
    }
    void terminalDeVerdade()
    {
        QTemporaryDir d;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert("SHELL", "/bin/sh");
        e.insert("PS1", "pronto> ");
        e.insert("HOME", d.path());
        Terminal t(e);
        t.redimensionar(80, 24);
        t.iniciar();
        QVERIFY(t.ativo());
        QVERIFY(t.executar("stty size; printf '\\033[31mverm\\033[0m\\303\\247\\n'"));
        QTRY_VERIFY_WITH_TIMEOUT(t.tela().contains("24 80") && t.tela().contains(QString::fromUtf8("verm\u00e7\n")), 5000);
        int linha = -1;
        const auto linhas = t.tela().split('\n');
        for (int i = 0; i < linhas.size(); ++i) if (linhas[i].startsWith(QString::fromUtf8("verm\u00e7"))) linha = i;
        QCOMPARE(t.celula(linha, 0).cor, QColor("#ff7b7b"));
        // Programa rodando: outro comando não é misturado com ele.
        QVERIFY(t.executar("sleep 30"));
        QTRY_VERIFY_WITH_TIMEOUT(t.ocupado(), 3000);
        QVERIFY(!t.executar("echo nao"));
        t.escrever("\x03");
        QTRY_VERIFY_WITH_TIMEOUT(!t.ocupado(), 3000);
        // Pedido de senha é reconhecido.
        QVERIFY(t.executar("stty -echo; read x; stty echo; echo li-$x"));
        QTRY_VERIFY_WITH_TIMEOUT(t.semEco(), 3000);
        t.escrever("abc");
        t.enter();
        QTRY_VERIFY_WITH_TIMEOUT(t.tela().contains("li-abc") && !t.semEco(), 3000);
        // Histórico e rolagem.
        QVERIFY(t.executar("i=0; while [ $i -lt 100 ]; do i=$((i+1)); echo linha-$i; done"));
        QTRY_VERIFY_WITH_TIMEOUT(t.tela().contains("linha-100"), 5000);
        QVERIFY(!t.tela().contains("linha-50\n"));
        t.rolar(50);
        QVERIFY(t.tela().contains("linha-50\n"));
        QSignalSpy fim(&t, &Terminal::acabou);
        QVERIFY(t.executar("exit"));
        QTRY_COMPARE_WITH_TIMEOUT(fim.count(), 1, 3000);
        QVERIFY(!t.ativo());
    }
    void variosAplicativosAbertos()
    {
        QTemporaryDir d;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        Steam steam(d.path());
        Biblioteca b(d.path());
        Executor ex(&steam, e, d.path(), d.path() + "/estado");
        Aplicativos a(&b, &ex, &steam, d.path() + "/estado");
        const QVariantMap um{{"id", "app-um"}, {"nome", "Um"}, {"acao", "app"}, {"categoria", "app"}, {"comando", QStringList{"sleep", "60"}}};
        QVariantMap dois = um;
        dois["id"] = "app-dois";
        QCOMPARE(a.abrir(um), "");
        QCOMPARE(a.abrir(dois), "");
        QCOMPARE(a.abertos().size(), 2);
        QCOMPARE(ex.abrir({{"id", "j"}, {"nome", "J"}, {"arquivo", "/bin/sleep"}, {"argumentos", "60"}, {"execucao", "nativo"}}), "");  // um jogo não fecha os aplicativos
        QTRY_COMPARE(ex.estado(), "rodando");
        QTRY_COMPARE(a.pids("app-um").size(), 1);
        QCOMPARE(a.dono(a.pids("app-dois").first().toLongLong())["id"].toString(), "app-dois");
        QVERIFY(a.dono(ex.pids().value(0).toLongLong()).isEmpty());
        a.fechar("app-um");
        QTRY_VERIFY_WITH_TIMEOUT(!a.aberto("app-um"), 9000);
        QVERIFY(a.aberto("app-dois"));
        // O launcher reiniciou: continua sabendo o que está aberto.
        Aplicativos outro(&b, &ex, &steam, d.path() + "/estado");
        QVERIFY(outro.aberto("app-dois"));
        outro.fechar("app-dois");
        QTRY_VERIFY_WITH_TIMEOUT(!outro.aberto("app-dois"), 9000);
        ex.fechar();
        QTRY_VERIFY_WITH_TIMEOUT(!ex.ativo(), 9000);
        QCOMPARE(a.abrir({{"id", "x"}, {"nome", "X"}, {"acao", "app"}, {"comando", QStringList{}}}), "Este aplicativo não está instalado.");
    }


    void otimizacaoDuranteOJogo()
    {
        QTemporaryDir d;
        QDir(d.path()).mkpath("run/cronos");
        const QString sock = d.path() + "/run/cronos/ajudante.sock";
        {
            Otimizacao o(d.path() + "/e", d.path());
            o.situacao(true, false);
            QTRY_COMPARE(o.estado(), "ausente");           // sem o serviço, o jogo abre do mesmo jeito
        }
        QLocalServer s;
        QVERIFY(s.listen(sock));
        QLocalSocket *c = nullptr;
        QByteArray lido;
        connect(&s, &QLocalServer::newConnection, this, [&] { c = s.nextPendingConnection(); lido += c->readAll(); connect(c, &QLocalSocket::readyRead, c, [&lido, e = c] { lido += e->readAll(); }); });
        Otimizacao o(d.path() + "/e", d.path());
        o.definirEspera(60);
        QList<qint64> manter{10, 20};
        o.definirManter([&] { return manter; });
        o.situacao(true, false);
        QTRY_VERIFY(lido.contains("\"op\":\"jogo\"") && lido.contains("[10,20]"));
        c->write("{\"t\":\"jogo\",\"ativo\":false,\"pausados\":[],\"parados\":[\"cups.service\"],\"liberado\":0}\n");
        QTRY_COMPARE(o.estado(), "espera");
        QTest::qWait(150);
        QVERIFY(!lido.contains("frente"));                  // o jogo ainda está abrindo: ninguém é pausado
        manter = {30};
        o.situacao(true, true);
        o.situacao(true, false);                            // piscou: não conta
        QTest::qWait(150);
        QVERIFY(!lido.contains("frente"));
        o.situacao(true, true);
        QTRY_VERIFY(lido.contains("\"frente\":true,\"manter\":[30]"));
        c->write("{\"t\":\"jogo\",\"ativo\":true,\"pausados\":[\"firefox\",\"kate\"],\"parados\":[\"cups.service\"],\"liberado\":314572800}\n");
        QTRY_COMPARE(o.estado(), "ativa");
        lido.clear();
        o.situacao(true, false);
        QTRY_VERIFY(lido.contains("\"frente\":false"));      // na hora, sem espera
        c->write("{\"t\":\"jogo\",\"ativo\":false,\"pausados\":[],\"parados\":[\"cups.service\"],\"liberado\":314572800}\n");
        QTRY_COMPARE(o.estado(), "espera");
        QCOMPARE(o.ultima()["pausados"].toList().size(), 2);
        o.situacao(false, false);
        QTRY_VERIFY(lido.contains("cancelar"));
        QTRY_COMPARE(c->state(), QLocalSocket::UnconnectedState);
        QTRY_COMPARE(o.estado(), "parada");
        // Um jogo logo depois do outro
        lido.clear();
        o.situacao(true, false);
        o.situacao(false, false);
        o.situacao(true, true);
        QTRY_VERIFY(lido.contains("\"op\":\"jogo\""));
        // O serviço caiu no meio: tenta de novo
        lido.clear();
        QTRY_VERIFY(c->state() == QLocalSocket::ConnectedState);
        c->abort();
        QTRY_VERIFY(lido.contains("\"op\":\"jogo\""));
        // A pessoa desligou a opção com o jogo aberto
        o.definirLigada(false);
        QTRY_COMPARE(c->state(), QLocalSocket::UnconnectedState);
        lido.clear();
        QTest::qWait(400);
        QVERIFY(lido.isEmpty());
        // Um serviço de antes desta versão
        Otimizacao v(d.path() + "/e2", d.path());
        lido.clear();
        v.situacao(true, true);
        QTRY_VERIFY(!lido.isEmpty());
        c->write("{\"t\":\"fim\",\"ok\":false,\"x\":\"Pedido desconhecido.\"}\n");
        QTRY_COMPARE(v.estado(), "antiga");
        Otimizacao z(d.path() + "/e");
        QCOMPARE(z.ultima()["parados"].toList().size(), 1);
    }

    void protonsListas()
    {
        auto f = [](const char *id) { for (const auto &x : Protons::todas()) if (x.id == id) return x; return Protons::Fonte{}; };
        auto arq = [](const QString &repo, const QString &tag, const QString &nome, const char *soma = "") {
            return "{\"name\":\"" + nome + "\",\"size\":500,\"digest\":\"" + soma + "\",\"browser_download_url\":\"https://github.com/" + repo + "/releases/download/" + tag + '/' + nome + "\"}"; };
        const QString c = "CachyOS/proton-cachyos", t = "cachyos-11.0-20261201-base";
        const QByteArray somas = "sha256:" + QByteArray(64, 'a');
        const QByteArray j = QString(R"([{"tag_name":"%1","name":"","prerelease":false,"published_at":"2026-12-01T10:00:00Z","assets":[%2,%3,%4,%5,%6]},{"tag_name":"rascunho","draft":true,"assets":[]},{"tag_name":"so-arm","assets":[%4]}])")
            .arg(t, arq(c, t, "proton-" + t + "-x86_64.tar.xz"), arq(c, t, "proton-" + t + "-x86_64_v3.tar.xz", somas), arq(c, t, "proton-" + t + "-arm64.tar.xz"), arq(c, t, "proton-" + t + "-x86_64_v3-llvm.tar.xz"), arq(c, t, "proton-" + t + "-x86_64_v4.tar.xz")).toUtf8();
        auto l = Protons::ler(f("proton-cachyos"), j, true);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].arquivo.nome, "proton-" + t + "-x86_64_v3.tar.xz");
        QCOMPARE(l[0].arquivo.soma, QString::fromLatin1(somas));
        QCOMPARE(l[0].nome, t);
        QCOMPARE(l[0].data, "2026-12-01");
        QCOMPARE(Protons::ler(f("proton-cachyos"), j, false)[0].arquivo.nome, "proton-" + t + "-x86_64.tar.xz");    // processador antigo
        // GE: as novas têm dois processadores no nome; as antigas, nenhum, e a soma vem ao lado
        const QString g = "GloriousEggroll/proton-ge-custom";
        const QByteArray k = QString("[{\"tag_name\":\"GE-Proton11-7\",\"assets\":[%1,%2]},{\"tag_name\":\"GE-Proton9-1\",\"assets\":[%3,%4]}]")
            .arg(arq(g, "GE-Proton11-7", "GE-Proton11-7-aarch64.tar.gz"), arq(g, "GE-Proton11-7", "GE-Proton11-7-x86_64.tar.gz"), arq(g, "GE-Proton9-1", "GE-Proton9-1.sha512sum"), arq(g, "GE-Proton9-1", "GE-Proton9-1.tar.gz")).toUtf8();
        l = Protons::ler(f("proton-ge"), k, true);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0].arquivo.nome, "GE-Proton11-7-x86_64.tar.gz");
        QVERIFY(l[1].arquivo.soma.startsWith("sha512:https://github.com/") && l[1].arquivo.soma.endsWith("GE-Proton9-1.sha512sum"));
        // O código-fonte ao lado não é o pacote
        const QString w = "SHORiN-KiWATA/we-proton";
        QCOMPARE(Protons::ler(f("we-proton"), ("[{\"tag_name\":\"w1\",\"assets\":[" + arq(w, "w1", "w1-source.tar.xz") + "," + arq(w, "w1", "w1.tar.xz") + "]}]").toUtf8(), true)[0].arquivo.nome, "w1.tar.xz");
        QVERIFY(Protons::ler(f("proton-cachyos-wineland"), ("[{\"tag_name\":\"x-beta1\",\"assets\":[" + arq("nanomatters/proton-cachyos", "x-beta1", "p-x86_64.tar.xz") + "]}]").toUtf8(), true).isEmpty());
        // Montagem diária: só as que terminaram bem
        l = Protons::ler(f("proton-tkg"), R"({"workflow_runs":[{"id":5001,"run_number":73,"status":"completed","conclusion":"success","created_at":"2026-07-25T12:34:56Z"},{"id":5002,"run_number":74,"status":"completed","conclusion":"failure"}]})", true);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].arquivo.url, "https://nightly.link/Frogging-Family/wine-tkg-git/actions/runs/5001/proton-tkg-build.zip");
        // Endereços de fora do lugar certo não entram
        for (const char *u : {"http://github.com/CachyOS/proton-cachyos/releases/download/a/b.tar.xz", "https://github.com/outro/proton-cachyos/releases/download/a/b.tar.xz", "https://github.com.mal.com/CachyOS/proton-cachyos/releases/download/a/b.tar.xz",
                              "https://github.com/CachyOS/proton-cachyos/releases/download/../../../outro/x/releases/download/a/b.tar.xz"}) QVERIFY2(!Protons::enderecoCerto(f("proton-cachyos"), u), u);
        QVERIFY(Protons::ler(f("proton-ge"), "{\"message\":\"limite\"}", true).isEmpty());
        QCOMPARE(Protons::todas().size(), 13);
    }

    void protonPadraoERemover()
    {
        QTemporaryDir d;
        const QString steam = d.path() + "/steam", ct = steam + "/compatibilitytools.d", apps = d.path() + "/ssd/steamapps", comum = apps + "/common";
        auto proton = [](const QString &p) { criar(p + "/proton", "x"); criar(p + "/toolmanifest.vdf", "x"); };
        proton(ct + "/GE-Proton11-1");
        proton(ct + "/GE-Proton10-2");
        proton(comum + "/Proton 9.0");
        proton(comum + "/Proton Solto");
        criar(comum + "/Jogo/save", "não apague");
        criar(apps + "/appmanifest_2805730.acf", "\"AppState\" { \"appid\" \"2805730\" \"installdir\" \"Proton 9.0\" }");
        criar(apps + "/appmanifest_10.acf", "\"AppState\" { \"appid\" \"10\" \"installdir\" \"Jogo\" }");
        bool aberta = true;
        QStringList pedidos, avisos;
        Rede rede;
        Protons p(&rede, d.path() + "/cache", [&] { return steam; }, [&] { return QStringList{comum}; });
        p.definirSteam([&] { return aberta; }, [&](const QString &u) { pedidos << u; });
        connect(&p, &Protons::avisou, this, [&](const QString &t) { avisos << t; });
        auto ids = [&] { QStringList l; p.atualizar(); for (const QVariant &v : p.instalados()) l << v.toMap()["id"].toString(); return l; };
        QCOMPARE(ids().first(), "GE-Proton11-1");
        QVERIFY(p.instalados()[0].toMap()["padrao"].toBool() && !p.instalados()[1].toMap()["padrao"].toBool());
        p.remover("GE-Proton11-1");                       // a padrão não sai
        QVERIFY(QFile::exists(ct + "/GE-Proton11-1/proton") && avisos.last().contains("padrão"));
        Proton::definirPadrao("GE-Proton10-2");
        QCOMPARE(ids().first(), "GE-Proton10-2");
        QCOMPARE(Proton::escolher(Proton::versoes({steam}, {comum}, {}), "").id, "GE-Proton10-2");
        QCOMPARE(Proton::escolher(Proton::versoes({steam}, {comum}, {}), "GE-Proton11-1").id, "GE-Proton11-1");
        p.remover("GE-Proton10-2");
        p.remover("GE-Proton11-1");
        QVERIFY(QFile::exists(ct + "/GE-Proton10-2/proton") && !QFile::exists(ct + "/GE-Proton11-1"));
        // Da Steam: com ela aberta, quem apaga é ela
        p.remover("Proton 9.0");
        QCOMPARE(pedidos, QStringList{"steam://uninstall/2805730"});
        QVERIFY(QFile::exists(comum + "/Proton 9.0/proton"));
        aberta = false;
        p.remover("Proton 9.0");
        QVERIFY(!QFile::exists(comum + "/Proton 9.0") && !QFile::exists(apps + "/appmanifest_2805730.acf"));
        QVERIFY(QFile::exists(apps + "/appmanifest_10.acf") && QFile::exists(comum + "/Jogo/save"));
        p.remover("Proton Solto");                        // sem registro na Steam, não mexe
        QVERIFY(QFile::exists(comum + "/Proton Solto/proton"));
        // A padrão sumiu por fora: volta a escolha automática
        Proton::definirPadrao("nao-existe");
        QCOMPARE(ids().first(), "GE-Proton10-2");
        Proton::definirPadrao({});
    }
    void easyAntiCheat()
    {
        QTemporaryDir d;
        const QString j = d.path() + "/jogos", comum = d.path() + "/common";
        criar(j + "/a/EasyAntiCheat/EasyAntiCheat_EOS_Setup.exe", "x");
        criar(j + "/b/start_protected_game.exe", "x");
        criar(j + "/c/Jogo/Binaries/Win64/EasyAntiCheat_x64.dll", "x");
        criar(j + "/e/jogo.exe", "x");
        criar(j + "/f/1/2/3/4/5/6/EasyAntiCheat/x", "x");
        for (const char *x : {"a", "b", "c"}) QVERIFY2(AntiCheat::usa(j + '/' + x), x);
        for (const char *x : {"e", "f", "nada"}) QVERIFY2(!AntiCheat::usa(j + '/' + x), x);
        const QJsonArray l = QJsonDocument::fromJson(R"([{"name":"Jogo: Bom™","status":"Supported","storeIds":{"steam":"77"}},{"name":"Fortnite","status":"Denied","storeIds":{"epic":{"namespace":"fn"}}},{"name":"Blindado","status":"Running","notes":[["Requires Secure & Measured Boot, TPM 2.0","x"]]},{"name":"Talvez","status":"Planned","storeIds":[]}])").array();
        QCOMPARE(AntiCheat::aceita(l, "outro nome", 77), "sim");
        QCOMPARE(AntiCheat::aceita(l, "JOGO BOM", 0), "sim");
        QCOMPARE(AntiCheat::aceita(l, "Fortnite", 0), "nao");
        QCOMPARE(AntiCheat::aceita(l, "Talvez", 0), "");
        QCOMPARE(AntiCheat::aceita(l, "Blindado", 0), "exige");
        // O que o anti-cheat novo pede do PC
        const QString r = d.path() + "/pc";
        QCOMPARE(AntiCheat::faltaEm(r).size(), 4);
        criar(r + "/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c", QByteArray("\x06\0\0\0\x01", 5));
        criar(r + "/sys/class/tpm/tpm0/tpm_version_major", "2\n");
        criar(r + "/sys/class/iommu/ivhd0", "");
        criar(r + "/sys/kernel/security/lockdown", "[none] integrity confidentiality\n");
        QCOMPARE(AntiCheat::faltaEm(r).size(), 1);
        criar(r + "/sys/kernel/security/lockdown", "none [integrity] confidentiality\n");
        QVERIFY(AntiCheat::faltaEm(r).isEmpty());
        // O que já se sabia vale logo ao abrir o launcher
        criar(d.path() + "/outro/anticheat/achados.json", js("[{'id':'a','nome':'A','linux':'nao'},{'id':'b','nome':'B','linux':'sim'},{'id':'c','nome':'C','linux':''}]"));
        {
            Rede rd;
            AntiCheat k(&rd, d.path() + "/outro", [] { return QStringList(); });
            QCOMPARE(k.problema("a"), "nao");
            QVERIFY(k.problema("b").isEmpty() && k.problema("c").isEmpty() && k.problema("nenhum").isEmpty());
        }
        QCOMPARE(AntiCheat::aceita(l, "Desconhecido", 5), "");
        const QByteArray catalogo = "[{\"name\":\"x\",\"url\":\"https://a/b\"},{\"name\":\"eac_runtime\",\"url\":\"https://c/eac.tar.xz\"}]";
        QCOMPARE(AntiCheat::enderecoDe(catalogo), "https://c/eac.tar.xz");
        for (const char *u : {"http://c/eac.tar.xz", "file:///etc/passwd", "https://eu:senha@c/x"}) QVERIFY2(AntiCheat::enderecoDe(QByteArray(catalogo).replace("https://c/eac.tar.xz", u)).isEmpty(), u);
        Rede rede;
        AntiCheat a(&rede, d.path() + "/dados", [&] { return QStringList{comum}; });
        QVERIFY(a.estado().isEmpty() && a.runtime().isEmpty());
        // O pacote do catálogo tem uma pasta por cima.
        criar(d.path() + "/dados/anticheat/eac/v2/lib64/easyanticheat_x64.so", "não é um programa");
        QVERIFY(a.estado().isEmpty());
        criar(d.path() + "/dados/anticheat/eac/v2/lib64/easyanticheat_x64.so", "\x7f" "ELF...");
        QCOMPARE(a.estado(), "nosso");
        QCOMPARE(a.runtime(), d.path() + "/dados/anticheat/eac");
        criar(d.path() + "/p/eac_runtime/v2/lib64/easyanticheat_x64.so", "\x7f" "ELF...");
        QCOMPARE(AntiCheat::conferir(d.path() + "/p"), d.path() + "/p/eac_runtime");
        // O pacote baixado: um errado não tira o que já havia, e o certo entra no lugar.
        auto pacote = [&](const QString &pasta) { QProcess t; t.start("tar", {"cJf", d.path() + "/x.tar.xz", "-C", pasta, "."}); t.waitForFinished(); QFile f(d.path() + "/x.tar.xz"); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        QSignalSpy s(&a, &AntiCheat::avisou);
        a.receber(pacote(j), true);
        QTRY_COMPARE(s.size(), 1);
        QVERIFY(s[0][1].toBool() && a.estado() == "nosso");
        criar(d.path() + "/p/eac_runtime/v2/lib64/easyanticheat_x64.so", "\x7f" "ELF novo");
        a.receber(pacote(d.path() + "/p"), true);
        QTRY_COMPARE(s.size(), 2);
        QVERIFY2(!s[1][1].toBool(), qPrintable(s[1][0].toString()));
        QFile novo(d.path() + "/dados/anticheat/eac/v2/lib64/easyanticheat_x64.so");
        QVERIFY(novo.open(QIODevice::ReadOnly) && novo.readAll() == "\x7f" "ELF novo");
        QCOMPARE(QDir(d.path() + "/dados/anticheat").entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"eac"});
        // O da Steam vale mais: é ela que o mantém atualizado.
        criar(comum + "/Proton EasyAntiCheat Runtime/v2/lib64/easyanticheat_x64.so", "\x7f" "ELF...");
        QCOMPARE(a.estado(), "steam");
        QCOMPARE(a.runtime(), comum + "/Proton EasyAntiCheat Runtime");
    }

    void protonsInstalar()
    {
        QTemporaryDir d;
        const QString steam = d.path() + "/steam", ct = steam + "/compatibilitytools.d", fora = d.path() + "/fora";
        QDir().mkpath(ct);
        QDir().mkpath(fora);
        criar(fora + "/importante", "não apague");
        auto rodar = [&](const QString &c) { QProcess p; p.setWorkingDirectory(d.path()); p.start("bash", {"-c", c}); return p.waitForFinished(20000) && p.exitCode() == 0; };
        QVERIFY(rodar("mkdir -p a/GE-Proton99-1/files/lib a/GE-Proton99-1/files/dosdevices && cd a/GE-Proton99-1 && echo x > proton && chmod 755 proton && echo '1700 GE-Proton99-1' > version && echo '\"manifest\" { }' > toolmanifest.vdf"
                      " && echo '\"compatibilitytools\" { \"compat_tools\" { \"GE-Proton99-1\" { \"display_name\" \"GE-Proton99-1\" } } }' > compatibilitytool.vdf && head -c 3000000 /dev/urandom > files/lib/grande && ln -s / 'files/dosdevices/z:' && ln -s ../../../../../fora files/saida && ln files/lib/grande files/lib/outro"
                      " && cd ../.. && tar czf p.tar.gz -C a GE-Proton99-1 && tar cJf plano.tar.xz -C a/GE-Proton99-1 . && mkdir n && cp p.tar.gz n/ && (cd n && bsdtar -a -cf ../tkg.zip p.tar.gz 2>/dev/null || python3 -m zipfile -c ../tkg.zip p.tar.gz)"
                      " && mkdir v && echo oi > v/oi && tar czf vazio.tar.gz -C v . && ln -s ../../fora m && tar cf mau.tar m && rm m && mkdir m && echo mal > m/importante && tar rf mau.tar m/importante && gzip mau.tar && tar czPf sobe.tar.gz ../$(basename $PWD)/v/oi"));
        auto f = [](const char *id) { for (const auto &x : Protons::todas()) if (x.id == id) return x; return Protons::Fonte{}; };
        QString nome;
        QCOMPARE(Protons::montar(d.path() + "/plano.tar.xz", ct, f("proton-ge"), "solto-1", &nome), QString());
        QCOMPARE(nome, "solto-1");
        QCOMPARE(Protons::montar(d.path() + "/tkg.zip", ct, f("proton-tkg"), "73", &nome), QString());
        QCOMPARE(nome, "GE-Proton99-1");
        QVERIFY(QFileInfo(ct + "/GE-Proton99-1/proton").isExecutable());
        QVERIFY(!Protons::montar(d.path() + "/p.tar.gz", ct, f("proton-ge"), "x", &nome).isEmpty());          // já existe
        for (const char *m : {"vazio.tar.gz", "mau.tar.gz", "sobe.tar.gz"}) QVERIFY2(!Protons::montar(d.path() + '/' + m, ct, f("proton-ge"), "x", &nome).isEmpty(), m);
        QFile imp(fora + "/importante");
        QVERIFY(imp.open(QIODevice::ReadOnly) && imp.readAll() == "não apague");
        QCOMPARE(QDir(ct).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), (QStringList{"GE-Proton99-1", "solto-1"}));      // sem sobras

        // Remover não passa pelos atalhos
        Rede rede;
        Protons p(&rede, d.path() + "/cache", [&] { return steam; }, [&] { return QStringList{steam + "/steamapps/common"}; });
        QStringList avisos;
        connect(&p, &Protons::avisou, this, [&](const QString &t) { avisos << t; });
        p.atualizar();
        QCOMPARE(p.instalados().size(), 2);
        QTRY_VERIFY(p.instalados()[0].toMap()["bytes"].toLongLong() > 2900000 && p.instalados()[0].toMap()["bytes"].toLongLong() < 9000000);
        p.remover("../fora");
        p.remover("solto-1");
        p.remover("GE-Proton99-1");
        QTRY_COMPARE(QDir(ct).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"GE-Proton99-1"});     // a última é a padrão
        criar(ct + "/proton-cachyos-1/proton", "x");                 // agora há outra padrão
        criar(ct + "/proton-cachyos-1/toolmanifest.vdf", "x");
        p.atualizar();
        p.remover("GE-Proton99-1");
        QTRY_COMPARE(QDir(ct).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"proton-cachyos-1"});
        QVERIFY(QFile::exists(fora + "/importante") && QFile::exists("/usr"));

        // Baixar: conexão que cai, pausa durante um jogo, soma errada, cancelar
        QFile pac(d.path() + "/p.tar.gz");
        QVERIFY(pac.open(QIODevice::ReadOnly));
        const QByteArray bytes = pac.readAll();
        QTcpServer s;
        QVERIFY(s.listen(QHostAddress::LocalHost));
        int pedidos = 0, cortar = 1;
        bool devagar = false;
        connect(&s, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *c = s.nextPendingConnection();
            connect(c, &QTcpSocket::readyRead, c, [&, c] {
                const QByteArray q = c->readAll();
                ++pedidos;
                static const QRegularExpression r("Range: bytes=(\\d+)-", QRegularExpression::CaseInsensitiveOption);
                const qint64 de = r.match(QString::fromLatin1(q)).captured(1).toLongLong();
                QByteArray corpo = bytes.mid(de);
                c->write((de ? "HTTP/1.1 206 Partial\r\n" : "HTTP/1.1 200 OK\r\n") + QByteArray("Connection: close\r\nContent-Length: ") + QByteArray::number(corpo.size()) + "\r\n\r\n");
                if (devagar) { c->write(corpo.left(400000)); return; }
                if (cortar-- > 0) { c->write(corpo.left(1000000)); c->flush(); c->disconnectFromHost(); return; }
                c->write(corpo);
                c->disconnectFromHost();
            });
        });
        p.definirEndereco([&](const QString &) { return QString("http://127.0.0.1:%1/x").arg(s.serverPort()); });
        auto lista = [&](const QByteArray &soma) {
            QDir().mkpath(d.path() + "/cache/protons");
            criar(d.path() + "/cache/protons/proton-ge.json", "[{\"tag_name\":\"GE-Proton99-1\",\"assets\":[{\"name\":\"GE-Proton99-1.tar.gz\",\"size\":" + QByteArray::number(bytes.size()) + ",\"digest\":\"sha256:" + soma
                  + "\",\"browser_download_url\":\"https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton99-1/GE-Proton99-1.tar.gz\"}]}]");
        };
        lista(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        p.carregar("proton-ge");
        QCOMPARE(p.lista("proton-ge")["versoes"].toList().size(), 1);
        QVERIFY(!p.lista("proton-ge")["versoes"].toList()[0].toMap()["instalada"].toBool());
        avisos.clear();
        p.instalar("proton-ge", "GE-Proton99-1");
        QCOMPARE(p.baixa()["fase"].toString(), "baixando");
        QTRY_VERIFY_WITH_TIMEOUT(p.baixa().isEmpty(), 15000);
        QVERIFY2(QFile::exists(ct + "/GE-Proton99-1/proton"), qPrintable(avisos.join('|')));
        QCOMPARE(pedidos, 2);                              // caiu uma vez e continuou de onde estava
        QVERIFY(p.lista("proton-ge")["versoes"].toList()[0].toMap()["instalada"].toBool());
        p.remover("GE-Proton99-1");
        // Um jogo abriu no meio
        devagar = true;
        p.instalar("proton-ge", "GE-Proton99-1");
        QTRY_VERIFY(p.baixa()["feito"].toLongLong() > 100000);
        p.pausar(true);
        QCOMPARE(p.baixa()["fase"].toString(), "pausado");
        const int antes = pedidos;
        QTest::qWait(300);
        QCOMPARE(pedidos, antes);
        devagar = false;
        p.pausar(false);
        QTRY_VERIFY_WITH_TIMEOUT(p.baixa().isEmpty(), 15000);
        QVERIFY(QFile::exists(ct + "/GE-Proton99-1/proton"));
        p.remover("GE-Proton99-1");
        // Cancelar não deixa nada
        devagar = true;
        p.instalar("proton-ge", "GE-Proton99-1");
        QTRY_VERIFY(p.baixa()["feito"].toLongLong() > 100000);
        p.cancelar();
        QVERIFY(p.baixa().isEmpty());
        QTRY_COMPARE(QDir(ct).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"proton-cachyos-1"});
        // Pacote trocado no caminho
        devagar = false;
        lista(QByteArray(64, 'b'));
        Protons q(&rede, d.path() + "/cache", [&] { return steam; }, [] { return QStringList(); });
        q.definirEndereco([&](const QString &) { return QString("http://127.0.0.1:%1/x").arg(s.serverPort()); });
        QString aviso;
        connect(&q, &Protons::avisou, this, [&](const QString &t) { aviso = t; });
        q.carregar("proton-ge");
        q.instalar("proton-ge", "GE-Proton99-1");
        QTRY_VERIFY_WITH_TIMEOUT(q.baixa().isEmpty(), 15000);
        QVERIFY2(aviso.contains("diferente do original"), qPrintable(aviso));
        QCOMPARE(QDir(ct).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"proton-cachyos-1"});
    }
};
QTEST_MAIN(Testes)
#include "testes.moc"
