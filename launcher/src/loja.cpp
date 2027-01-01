#include "loja.h"
#include "rede.h"
#include "segredos.h"
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

Loja::Loja(const QString &id, const QString &nome, const QString &ferramenta, Rede *rede, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai)
    : QObject(pai), m_id(id), m_nome(nome), m_ferramenta(ferramenta), m_dados(dados), m_rede(rede), m_ambiente(ambiente)
{
    Segredos::criarPasta(m_dados + "/contas");
    QDir().mkpath(m_dados + "/lojas");
}

QString Loja::acharFerramenta(const QString &nome)
{
    // A que vem junto foi a testada; no sistema final ela é um pacote e está no PATH.
    const QString junto = QCoreApplication::applicationDirPath() + "/../share/cronos-launcher/ferramentas/" + nome;
    if (QFileInfo(junto).isExecutable()) return QFileInfo(junto).canonicalFilePath();
    return QStandardPaths::findExecutable(nome);
}

QProcess *Loja::rodarPrograma(const QStringList &partes, const QProcessEnvironment &e, Retorno r, int limiteMs, const QString &pasta)
{
    auto *p = new QProcess(this);
    p->setProcessEnvironment(e);
    p->setStandardInputFile(QProcess::nullDevice());
    if (!pasta.isEmpty()) p->setWorkingDirectory(pasta);
    // Grupo próprio, para poder encerrar tudo; e nada do que for criado é legível por outros usuários.
    p->setChildProcessModifier([] { ::setsid(); ::umask(077); });
    auto terminou = std::make_shared<bool>(false);
    auto fim = [p, r, terminou](int codigo) {
        if (std::exchange(*terminou, true)) return;
        const Saida s{codigo, p->readAllStandardOutput(), p->readAllStandardError()};
        p->deleteLater();
        r(s);
    };
    connect(p, &QProcess::finished, this, [fim](int c, QProcess::ExitStatus st) { fim(st == QProcess::CrashExit ? 128 : c); });
    connect(p, &QProcess::errorOccurred, this, [fim](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) fim(127); });
    if (limiteMs > 0)
        QTimer::singleShot(limiteMs, p, [p] { if (p->processId() > 0) ::kill(-pid_t(p->processId()), SIGKILL); });
    p->start(partes.first(), partes.mid(1));
    return p;
}

void Loja::rodar(const QStringList &args, Retorno r, int limiteMs, const QHash<QString, QString> &extra)
{
    const QString f = acharFerramenta(m_ferramenta);
    if (f.isEmpty()) { r({127, {}, "ferramenta ausente"}); return; }
    QProcessEnvironment e = ambienteFerramenta();
    for (auto it = extra.cbegin(); it != extra.cend(); ++it) e.insert(it.key(), it.value());
    QProcess *p = rodarPrograma(QStringList{f} + argumentosFixos() + args, e, std::move(r), limiteMs);
    if (m_noPreparo) m_passo = p;
}

void Loja::rodarNoWindows(const QString &idItem, const Executor &ex, const QString &versaoProton, const QStringList &partes, Retorno r, const QString &pasta)
{
    const Executor::Comando c = ex.proton(idItem, versaoProton);
    if (!c.erro.isEmpty()) { r({127, {}, c.erro.toUtf8()}); return; }
    QProcessEnvironment e = ex.ambiente();
    for (const auto &[k, v] : c.ambiente) e.insert(k, v);
    QDir().mkpath(c.prefixo);
    QStringList p = partes;
    // Só o umu entende "createprefix"; no Proton direto, qualquer comando cria o prefixo.
    if (p == QStringList{"createprefix"} && c.partes.size() > 1) p = {"wineboot", "-u"};
    QProcess *x = rodarPrograma(c.partes + p, e, std::move(r), 15 * 60 * 1000, pasta);
    if (m_noPreparo) m_passo = x;
}

void Loja::alterado() { ++m_revisao; emit mudou(); }

// ---- Lista guardada em disco: a biblioteca abre na hora e funciona sem internet ----
void Loja::gravarLista() const
{
    QJsonArray a;
    for (const JogoLoja &j : m_jogos)
        a.append(QJsonObject{{"id", j.id}, {"titulo", j.titulo}, {"capa", j.capa}, {"heroi", j.heroi}, {"versao", j.versao}, {"impedimento", j.impedimento},
                             {"nativo", j.nativo}, {"nuvem", j.nuvem}, {"instalado", j.instalado}, {"pasta", j.pasta}, {"versaoInstalada", j.versaoInstalada},
                             {"plataforma", j.plataforma}, {"idioma", j.idioma}, {"tamanho", j.tamanho}});
    QJsonObject umu;
    for (auto it = m_umu.cbegin(); it != m_umu.cend(); ++it) umu.insert(it.key(), it.value());
    QSaveFile f(m_dados + "/lojas/" + m_id + ".json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{"usuario", m_usuario}, {"jogos", a}, {"umu", umu}}).toJson());
    f.commit();
}

void Loja::carregarLista()
{
    QFile f(m_dados + "/lojas/" + m_id + ".json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_usuario = o["usuario"].toString();
    const QJsonObject umu = o["umu"].toObject();
    for (auto it = umu.begin(); it != umu.end(); ++it) m_umu.insert(it.key(), it->toString());
    for (const QJsonValue &v : o["jogos"].toArray()) {
        JogoLoja j;
        j.id = v["id"].toString(); j.titulo = v["titulo"].toString(); j.capa = v["capa"].toString(); j.heroi = v["heroi"].toString();
        j.versao = v["versao"].toString(); j.impedimento = v["impedimento"].toString(); j.nativo = v["nativo"].toBool(); j.nuvem = v["nuvem"].toBool();
        j.instalado = v["instalado"].toBool(); j.pasta = v["pasta"].toString(); j.versaoInstalada = v["versaoInstalada"].toString();
        j.plataforma = v["plataforma"].toString("windows"); j.idioma = v["idioma"].toString(); j.tamanho = v["tamanho"].toInteger();
        if (!j.id.isEmpty()) m_jogos.insert(j.id, j);
    }
}

QVariantMap Loja::paraMapa(const JogoLoja &j) const
{
    return {{"acao", "loja"}, {"loja", m_id}, {"lojaNome", m_nome}, {"id", j.id}, {"itemId", m_id + '-' + j.id}, {"nome", j.titulo}, {"capaUrl", j.capa}, {"heroiUrl", j.heroi},
            {"instalado", j.instalado}, {"atualizar", j.desatualizado()}, {"impedimento", j.impedimento}, {"nativo", j.nativo}, {"nuvem", m_id == "epic" && j.nuvem},
            {"versao", j.versao}, {"pasta", j.pasta}, {"tamanho", j.tamanho}, {"plataforma", j.plataforma}};
}

QVariantList Loja::jogos(const QString &filtro, const QString &busca) const
{
    QList<JogoLoja> l;
    for (const JogoLoja &j : m_jogos) {
        if (filtro == "instalados" ? !j.instalado : filtro == "instalar" ? j.instalado : false) continue;
        // Quem saiu da conta só vê o que já está instalado.
        if (!conectada() && !j.instalado) continue;
        if (!Biblioteca::combina(j.titulo, busca)) continue;
        l << j;
    }
    std::sort(l.begin(), l.end(), [](const JogoLoja &x, const JogoLoja &y) { return QString::localeAwareCompare(x.titulo.toLower(), y.titulo.toLower()) < 0; });
    QVariantList s;
    for (const JogoLoja &j : l) s << paraMapa(j);
    return s;
}

QVariantMap Loja::jogo(const QString &id) const { return m_jogos.contains(id) ? paraMapa(m_jogos[id]) : QVariantMap(); }

QList<Item> Loja::instalados() const
{
    QList<Item> l;
    for (const JogoLoja &j : m_jogos) {
        if (!j.instalado) continue;
        Item i;
        i.id = m_id + '-' + j.id;
        i.nome = j.titulo;
        i.origem = m_id;
        i.execucao = j.plataforma == "linux" ? "nativo" : "proton";
        i.arquivo = j.pasta;
        i.loja = paraMapa(j);
        l << i;
    }
    return l;
}

// ---- Conta ----
bool Loja::sessaoVencida() const
{
    const QFileInfo f(pastaNavegador() + "/.conectada");
    return !f.exists() || f.lastModified().secsTo(QDateTime::currentDateTime()) > 6 * 3600;
}

void Loja::sessaoAberta() { Segredos::gravar(pastaNavegador() + "/.conectada", "1"); }

void Loja::sair()
{
    apagarConta();
    if (const QString p = pastaNavegador(); !p.isEmpty()) QDir(p).removeRecursively();
    m_usuario.clear();
    m_erro.clear();
    // A lista do que a pessoa tem também é dela: some junto. Os jogos instalados ficam.
    for (auto it = m_jogos.begin(); it != m_jogos.end();) it = it->instalado ? std::next(it) : m_jogos.erase(it);
    gravarLista();
    alterado();
}

void Loja::remover(const QString &id)
{
    const QString nome = m_jogos.value(id).titulo;
    desinstalar(id, [this, nome](const QString &erro) { emit aviso(erro.isEmpty() ? tr("%1 foi desinstalado.").arg(nome) : erro); });
}

void Loja::umuId(const QString &loja, const QString &codigo)
{
    if (m_umu.contains(codigo)) return;
    QUrl u("https://umu.openwinecomponents.org/umu_api.php");
    u.setQuery(QUrlQuery{{"codename", codigo.toLower()}, {"store", loja}});
    m_rede->obter(u, this, [this, codigo](const Rede::Resposta &r) {
        if (!r.ok()) return;
        const QString id = r.json().array().at(0)["umu_id"].toString();
        m_umu.insert(codigo, id.startsWith("umu-") ? id : "umu-default");
        gravarLista();
    });
}

// ---- Abrir e fechar ----
// As duas pastas têm os mesmos arquivos, com o mesmo conteúdo?
static bool iguais(const QString &a, const QString &b)
{
    auto resumo = [](const QString &p) {
        QMap<QString, QByteArray> m;
        QDirIterator it(p, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            QCryptographicHash h(QCryptographicHash::Sha256);
            if (!f.open(QIODevice::ReadOnly) || !h.addData(&f)) return QMap<QString, QByteArray>{{QString(), p.toUtf8()}};
            m[QDir(p).relativeFilePath(f.fileName())] = h.result();
        }
        return m;
    };
    return resumo(a) == resumo(b);
}

bool Loja::guardarCopia(const QString &idItem, const QStringList &pastas) const
{
    const QString raiz = m_dados + "/copias-de-saves/" + idItem;
    const QString destino = raiz + '/' + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    bool copiou = false;
    for (qsizetype n = 0; n < pastas.size(); ++n) {
        const QDir origem(pastas[n]);
        if (!origem.exists()) continue;
        QDirIterator it(origem.path(), QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString arq = it.next();
            const QString alvo = destino + '/' + QString::number(n) + '/' + origem.relativeFilePath(arq);
            if (!QDir().mkpath(QFileInfo(alvo).path()) || !QFile::copy(arq, alvo)) return false;
            copiou = true;
        }
    }
    if (copiou) {
        QStringList antigas = QDir(raiz).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
        // Uma cópia igual à anterior não conta: senão, repetições empurrariam para fora as que importam.
        if (antigas.size() > 1 && iguais(raiz + '/' + antigas[0], raiz + '/' + antigas[1])) {
            QDir(raiz + '/' + antigas[0]).removeRecursively();
            antigas.removeFirst();
        }
        // Guarda as cinco mais novas.
        for (const QString &a : antigas.mid(5)) QDir(raiz + '/' + a).removeRecursively();
    }
    return true;
}

void Loja::preparar(const QVariantMap &item, const Executor &ex, Texto texto, Pronto pronto)
{
    const int vez = ++m_preparo;
    m_noPreparo = true;
    const QString idItem = item["id"].toString();
    const JogoLoja j = m_jogos.value(item["loja"].toMap()["id"].toString());
    const QString versao = item["versaoProton"].toString();
    auto continuar = [this, vez] { return vez == m_preparo; };
    auto fim = [this, continuar, pronto](const QString &m) { if (!continuar()) return; m_noPreparo = false; pronto(m); };
    if (j.pasta.isEmpty() || !QFileInfo(j.pasta).isDir()) {
        emit aviso(tr("A pasta de %1 não foi encontrada. O disco pode estar desconectado.").arg(j.titulo));
        fim("cancelado");
        return;
    }

    auto saves = [=, this, &ex] {
        if (!continuar()) return;
        const QString escolha = item["saves"].toString();  // depois de um conflito
        if (!m_sincroniza || !j.nuvem || !conectada() || escolha == "pular") { fim({}); return; }
        texto(tr("Conferindo os saves na nuvem..."));
        sincronizar(j, idItem, ex, escolha.isEmpty() ? "antes" : escolha, [=, this](Saves r) {
            if (r == Saves::Conflito) { fim("saves"); return; }
            if (r == Saves::Falhou) emit aviso(tr("Não foi possível conferir os saves na nuvem. Os deste computador foram mantidos."));
            else m_baixou.insert(idItem);
            fim({});
        });
    };
    if (j.plataforma == "linux") { saves(); return; }

    const QString marca = m_dados + "/prefixos/" + idItem + "/.cronos-pronto-" + (j.versaoInstalada.isEmpty() ? QString("1") : QString::number(qHash(j.versaoInstalada), 16));
    if (QFile::exists(marca)) { saves(); return; }
    // O Windows do jogo precisa existir antes: é dentro dele que ficam os saves.
    texto(tr("Preparando o Windows deste jogo..."));
    rodarNoWindows(idItem, ex, versao, {"createprefix"}, [=, this, &ex](const Saida &) {
        if (!continuar()) return;
        primeiraVez(j, idItem, ex, texto, [=, &ex] {
            if (!continuar()) return;
            QFile f(marca);
            if (QFileInfo::exists(ex.pastaWindows(idItem) + "/drive_c") && f.open(QIODevice::WriteOnly)) f.close();
            saves();
        });
    });
}

void Loja::cancelarPreparo()
{
    ++m_preparo;
    m_noPreparo = false;
    if (m_passo && m_passo->processId() > 0) ::kill(-pid_t(m_passo->processId()), SIGTERM);
}

void Loja::depoisDeJogar(const QVariantMap &item, const Executor &ex)
{
    const QString idItem = item["id"].toString();
    const JogoLoja j = m_jogos.value(item["loja"].toMap()["id"].toString());
    if (!m_sincroniza || !j.nuvem || !conectada()) return;
    // Sem ter conferido antes de jogar, enviar poderia apagar um progresso mais novo feito em outro computador.
    if (!m_baixou.remove(idItem)) return;
    sincronizar(j, idItem, ex, "depois", [this, j](Saves r) {
        if (r == Saves::Feito) emit aviso(tr("Saves de %1 enviados para a nuvem.").arg(j.titulo));
        else if (r != Saves::Igual) emit aviso(tr("Os saves de %1 não foram enviados para a nuvem. Eles continuam neste computador.").arg(j.titulo));
    });
}
