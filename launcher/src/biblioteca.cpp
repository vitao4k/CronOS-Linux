#include "biblioteca.h"
#include "arte.h"
#include "steam.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

static constexpr int VERSAO_ARQUIVO = 1;

QJsonObject Item::paraJson() const
{
    return {{"id", id}, {"nome", nome}, {"categoria", categoria}, {"origem", origem},
            {"execucao", execucao}, {"arquivo", arquivo}, {"argumentos", argumentos},
            {"capa", capa}, {"tema", tema}, {"descricao", descricao},
            {"adicionadoEm", adicionadoEm}, {"ultimoUso", ultimoUso}, {"segundos", segundos},
            {"favorito", favorito}, {"versaoProton", versaoProton},
            {"heroi", heroi}, {"arteBuscada", arteBuscada}};
}

Item Item::deJson(const QJsonObject &o)
{
    Item i;
    i.id = o["id"].toString();
    i.nome = o["nome"].toString();
    i.categoria = o["categoria"].toString("jogo");
    i.origem = o["origem"].toString("executavel");
    i.execucao = o["execucao"].toString("nativo");
    i.arquivo = o["arquivo"].toString();
    i.argumentos = o["argumentos"].toString();
    i.capa = o["capa"].toString();
    i.tema = o["tema"].toString();
    i.descricao = o["descricao"].toString();
    i.adicionadoEm = o["adicionadoEm"].toInteger();
    i.ultimoUso = o["ultimoUso"].toInteger();
    i.segundos = o.contains("segundos") ? o["segundos"].toInt() : o["minutos"].toInt() * 60;
    i.versaoProton = o["versaoProton"].toString();
    i.heroi = o["heroi"].toString();
    i.arteBuscada = o["arteBuscada"].toInteger();
    i.favorito = o["favorito"].toBool();
    return i;
}

Biblioteca::Biblioteca(const QString &pasta, Steam *steam, QObject *pai)
    : QObject(pai), m_arquivo(pasta + "/biblioteca.json"), m_steam(steam)
{
    QDir().mkpath(pasta);
    carregar();
    if (steam) connect(steam, &Steam::mudou, this, &Biblioteca::alterado);
}

void Biblioteca::alterado()
{
    ++m_revisao;
    emit mudou();
}

void Biblioteca::carregar()
{
    QFile f(m_arquivo);
    if (!f.exists()) return;
    QJsonParseError e{};
    QJsonDocument doc;
    if (f.open(QIODevice::ReadOnly)) {
        doc = QJsonDocument::fromJson(f.readAll(), &e);
        f.close();
    } else {
        // Sem leitura não dá para saber o que há ali: não sobrescreve nada.
        m_erro = tr("Não foi possível ler a biblioteca: %1").arg(f.errorString());
        m_arquivo.clear();
        return;
    }
    if (!doc.isObject()) {
        // Nunca descarta o arquivo do usuário: guarda uma cópia e recomeça.
        const QString copia = m_arquivo + ".corrompido-" + QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss");
        QFile::rename(m_arquivo, copia);
        m_erro = tr("A biblioteca estava danificada. Uma cópia foi guardada em %1").arg(copia);
        gravar();
        return;
    }
    for (const QJsonValue &v : doc["itens"].toArray()) {
        if (v["exemplo"].toBool()) continue;       // os jogos de exemplo das primeiras versões
        Item i = Item::deJson(v.toObject());
        if (!i.id.isEmpty() && !i.nome.isEmpty()) m_itens.append(i);
    }
    const QJsonObject ext = doc["externos"].toObject();
    for (auto it = ext.begin(); it != ext.end(); ++it)
        m_externos.insert(it.key(), {it->toObject()["favorito"].toBool(), it->toObject()["ultimoUso"].toInteger(), it->toObject()["segundos"].toInt(),
                                     it->toObject()["argumentos"].toString(), it->toObject()["versaoProton"].toString(),
                                     it->toObject()["nome"].toString(), it->toObject()["capa"].toString(), it->toObject()["heroi"].toString()});
}

bool Biblioteca::gravar()
{
    if (m_arquivo.isEmpty()) return false;
    QJsonArray a;
    for (const Item &i : std::as_const(m_itens)) a.append(i.paraJson());
    // QSaveFile troca o arquivo de uma vez: queda de energia não corrompe a biblioteca.
    QSaveFile f(m_arquivo);
    if (!f.open(QIODevice::WriteOnly)) {
        m_erro = tr("Não foi possível salvar a biblioteca: %1").arg(f.errorString());
        return false;
    }
    QJsonObject ext;
    for (auto it = m_externos.cbegin(); it != m_externos.cend(); ++it)
        ext.insert(it.key(), QJsonObject{{"favorito", it->favorito}, {"ultimoUso", it->ultimoUso}, {"segundos", it->segundos},
                                            {"argumentos", it->argumentos}, {"versaoProton", it->versaoProton},
                                            {"nome", it->nome}, {"capa", it->capa}, {"heroi", it->heroi}});
    f.write(QJsonDocument(QJsonObject{{"versao", VERSAO_ARQUIVO}, {"itens", a}, {"externos", ext}}).toJson());
    if (!f.commit()) {
        m_erro = tr("Não foi possível salvar a biblioteca: %1").arg(f.errorString());
        return false;
    }
    return true;
}

int Biblioteca::indice(const QString &id) const
{
    for (int n = 0; n < m_itens.size(); ++n)
        if (m_itens[n].id == id) return n;
    return -1;
}

QList<Item> Biblioteca::todos() const
{
    QList<Item> l = m_itens;
    if (m_lojas) {
        const auto daqui = m_lojas();
        for (Item i : daqui) {
            const Externo e = m_externos.value(i.id);
            i.favorito = e.favorito;
            i.ultimoUso = std::max(i.ultimoUso, e.ultimoUso);
            i.nomeOriginal = i.nome;
            // Um nome igual ao do projeto não foi escolhido: foi guardado quando o do jogo ainda não era conhecido.
            if (!e.nome.isEmpty() && (i.projeto.isEmpty() || e.nome.compare(i.projeto, Qt::CaseInsensitive) != 0)) i.nome = e.nome;
            if (!e.capa.isEmpty()) i.capa = e.capa;
            if (!e.heroi.isEmpty()) i.heroi = e.heroi;
            if (i.origem == "recomp") { l.append(i); continue; }   // tempo e argumentos são do RecompLauncher
            i.segundos = e.segundos;
            i.argumentos = e.argumentos;
            i.versaoProton = e.versaoProton;
            l.append(i);
        }
    }
    if (!m_steam) return l;
    for (const JogoSteam &j : m_steam->jogos()) {
        Item i;
        i.id = "steam-" + QString::number(j.appid);
        i.appid = j.appid;
        i.nome = j.nome;
        i.origem = "steam";
        i.execucao = j.proton ? "proton" : "nativo";
        i.capa = j.capa;
        i.heroi = j.heroi;
        const Externo e = m_externos.value(i.id);
        i.favorito = e.favorito;
        i.ultimoUso = std::max(j.ultimoUso, e.ultimoUso);
        i.segundos = j.minutos * 60;
        i.atualizar = j.atualizar;
        l.append(i);
    }
    return l;
}

bool Biblioteca::registrarUso(const QString &id, qint64 inicioMs, int segundos)
{
    const int n = indice(id);
    if (n >= 0) {
        m_itens[n].ultimoUso = inicioMs;
        m_itens[n].segundos += segundos;
    } else if (id.startsWith("steam-")) {
        m_externos[id].ultimoUso = inicioMs;  // o tempo de jogo quem conta é a Steam
    } else if (id.startsWith("recomp-")) {
        m_externos[id].ultimoUso = inicioMs;  // o tempo de jogo quem conta é o RecompLauncher
    } else if (id.startsWith("epic-") || id.startsWith("gog-")) {
        m_externos[id].ultimoUso = inicioMs;
        m_externos[id].segundos += segundos;
    } else {
        return false;
    }
    const bool ok = gravar();
    alterado();
    return ok;
}

bool Biblioteca::jaAbriu(const QString &id) const
{
    const int n = indice(id);
    return n >= 0 ? m_itens[n].ultimoUso > 0 : m_externos.value(id).ultimoUso > 0;
}

static QString nomeOrigem(const QString &o)
{
    if (o == "steam") return "Steam";
    if (o == "epic") return "Epic Games";
    if (o == "gog") return "GOG";
    if (o == "recomp") return "Recomp";
    return Biblioteca::tr("Executável");
}

QVariantMap Biblioteca::paraMapa(const Item &i) const
{
    QVariantMap m = i.paraJson().toVariantMap();
    m["acao"] = "item";
    m["origemNome"] = nomeOrigem(i.origem);
    m["arte"] = Arte::codificar(i.tema, i.nome, i.capa, i.heroi);
    m["appid"] = i.appid;
    m["nomeOriginal"] = i.nomeOriginal.isEmpty() ? i.nome : i.nomeOriginal;
    const bool capaExiste = !i.capa.isEmpty() && QFileInfo::exists(i.capa);
    m["semArte"] = i.tema.isEmpty() && !capaExiste;
    m["temCapa"] = capaExiste;
    m["loja"] = i.loja;
    m["atualizar"] = i.atualizar || i.loja["atualizar"].toBool();
    m["sumiu"] = !i.appid && !i.arquivo.isEmpty() && !QFileInfo::exists(i.arquivo);
    return m;
}

QVariantMap Biblioteca::desatualizados() const
{
    QVariantMap m;
    for (const Item &i : todos()) if (i.atualizar || i.loja["atualizar"].toBool()) m[i.id] = i.nome;
    return m;
}

QVariantList Biblioteca::recentes(int limite) const
{
    QList<Item> l;
    const auto itens = todos();
    for (const Item &i : itens)
        if (i.categoria == "jogo") l.append(i);
    std::stable_sort(l.begin(), l.end(), [](const Item &a, const Item &b) {
        return std::max(a.ultimoUso, a.adicionadoEm) > std::max(b.ultimoUso, b.adicionadoEm);
    });
    QVariantList s;
    for (const Item &i : l.mid(0, limite)) s.append(paraMapa(i));
    return s;
}

QString Biblioteca::normal(const QString &t)
{
    QString s;
    for (QChar c : t.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing) s.append(c.toCaseFolded());
    return s;
}

// Palavras de um nome, sem acento nem pontuação; números romanos viram algarismos ("IV" = "4").
static QStringList palavras(const QString &t, bool trocar = true)
{
    static const QHash<QString, QString> romanos{{"ii", "2"}, {"iii", "3"}, {"iv", "4"}, {"v", "5"}, {"vi", "6"}, {"vii", "7"}, {"viii", "8"}, {"ix", "9"}, {"xi", "11"}, {"xii", "12"}, {"xiii", "13"}, {"xiv", "14"}, {"xv", "15"}, {"xvi", "16"}};
    QString s;
    for (QChar c : Biblioteca::normal(t)) {
        if (c.isLetterOrNumber()) s.append(c);
        else if (c != '\'' && c != QChar(0x2019) && c != QChar(0x00ae) && c != QChar(0x2122) && c != '.') s.append(' ');
    }
    QStringList l = s.split(' ', Qt::SkipEmptyParts);
    if (trocar) for (QString &p : l) p = romanos.value(p, p);
    return l;
}

bool Biblioteca::combina(const QString &nome, const QString &busca)
{
    const QStringList b = palavras(busca);
    if (b.isEmpty()) return true;
    // "vi" pode ser o começo de "Vidro", e não o número 6.
    if (const QStringList cru = palavras(busca, false); cru != b && cru.last().size() > 1) {
        const QStringList n = palavras(nome, false);
        if (std::all_of(cru.cbegin(), cru.cend(), [&](const QString &p) { return std::any_of(n.cbegin(), n.cend(), [&](const QString &q) { return p.size() == 1 ? q == p : q.startsWith(p); }); })) return true;
    }
    const QStringList n = palavras(nome);
    // "spiderman" e "spider man" acham "Spider-Man".
    if (n.join(QString()).contains(b.join(QString()))) return true;
    return std::all_of(b.cbegin(), b.cend(), [&](const QString &p) {
        return std::any_of(n.cbegin(), n.cend(), [&](const QString &q) { return p.size() == 1 ? q == p : q.startsWith(p); });
    });
}

QVariantList Biblioteca::jogos(const QString &filtro, const QString &busca) const
{
    QList<Item> l;
    const auto itens = todos();
    for (const Item &i : itens) {
        if (i.categoria != "jogo") continue;
        if (filtro == "favoritos" ? !i.favorito : (filtro != "todos" && i.origem != filtro)) continue;
        if (!combina(i.nome, busca)) continue;
        l.append(i);
    }
    std::stable_sort(l.begin(), l.end(), [](const Item &a, const Item &b) {
        return std::max(a.ultimoUso, a.adicionadoEm) > std::max(b.ultimoUso, b.adicionadoEm);
    });
    QVariantList s;
    for (const Item &i : l) s.append(paraMapa(i));
    return s;
}

QVariantList Biblioteca::apps() const
{
    QVariantList s;
    for (const Item &i : m_itens) {
        if (i.categoria != "app") continue;
        QVariantMap m = paraMapa(i);
        m["descricao"] = i.execucao == "proton" ? tr("Adicionado · Proton") : tr("Adicionado · Nativo");
        m["glifo"] = "janela";
        m["icone"] = QString();
        s.append(m);
    }
    return s;
}

QStringList Biblioteca::semArte() const
{
    // Quem não foi encontrado é procurado de novo depois de um mês.
    const qint64 limite = QDateTime::currentMSecsSinceEpoch() - 30LL * 24 * 3600 * 1000;
    QStringList l;
    for (const Item &i : m_itens)
        if (i.categoria == "jogo" && i.arteBuscada < limite && (i.capa.isEmpty() || i.heroi.isEmpty())) l.append(i.id);
    return l;
}

void Biblioteca::definirArte(const QString &id, const QString &nome, const QString &capa, const QString &heroi, bool concluida)
{
    const int n = indice(id);
    // Se o nome mudou no meio da busca, o resultado não serve mais.
    if (n < 0 || m_itens[n].nome != nome) return;
    Item &i = m_itens[n];
    if (i.capa.isEmpty()) i.capa = capa;
    if (i.heroi.isEmpty()) i.heroi = heroi;
    if (concluida) i.arteBuscada = QDateTime::currentMSecsSinceEpoch();
    gravar();
    alterado();
}

void Biblioteca::esquecerBuscasDeArte()
{
    for (Item &i : m_itens) i.arteBuscada = 0;
    gravar();
}

bool Biblioteca::ajustar(const QString &id, const QVariantMap &d)
{
    if (indice(id) >= 0 || item(id).isEmpty()) return false;
    const Externo antes = m_externos.value(id);
    Externo &e = m_externos[id];
    if (d.contains("argumentos")) e.argumentos = d["argumentos"].toString().trimmed();
    if (d.contains("versaoProton")) e.versaoProton = d["versaoProton"].toString();
    if (d.contains("nome")) e.nome = d["nome"].toString().simplified();
    if (d.contains("capa")) e.capa = d["capa"].toString();
    if (d.contains("heroi")) e.heroi = d["heroi"].toString();
    const bool ok = gravar();
    if (!ok) m_externos[id] = antes;
    alterado();
    return ok;
}

QString Biblioteca::arteDe(const QString &nome, const QString &capa, const QString &heroi) const { return Arte::codificar({}, nome, capa, heroi); }

QVariantMap Biblioteca::item(const QString &id) const
{
    const auto itens = todos();
    for (const Item &i : itens)
        if (i.id == id) return paraMapa(i);
    return {};
}

QString Biblioteca::salvar(const QVariantMap &d)
{
    const QString nome = d["nome"].toString().simplified();
    if (nome.isEmpty()) return {};
    const QList<Item> antes = m_itens;
    int n = indice(d["id"].toString());
    if (n < 0) {
        Item i;
        i.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        i.adicionadoEm = QDateTime::currentMSecsSinceEpoch();
        m_itens.append(i);
        n = m_itens.size() - 1;
    }
    Item &i = m_itens[n];
    if (i.nome != nome) i.arteBuscada = 0;
    i.nome = nome;
    if (d.contains("categoria")) i.categoria = d["categoria"].toString();
    i.arquivo = d["arquivo"].toString();
    i.argumentos = d["argumentos"].toString().trimmed();
    i.capa = d["capa"].toString();
    i.heroi = d["heroi"].toString();
    // Quem apagou uma arte de propósito não quer que ela volte sozinha.
    if (d["semBusca"].toBool()) i.arteBuscada = QDateTime::currentMSecsSinceEpoch();
    i.execucao = d["execucao"].toString() == "proton" ? "proton" : "nativo";
    i.versaoProton = d["versaoProton"].toString();
    const QString id = i.id;
    if (!gravar()) {
        m_itens = antes;
        emit mudou();
        return {};
    }
    alterado();
    emit salvou();
    return id;
}

bool Biblioteca::remover(const QString &id)
{
    const int n = indice(id);
    if (n < 0) return false;
    const Item i = m_itens.takeAt(n);
    const bool ok = gravar();
    if (!ok) m_itens.insert(n, i);
    ++m_revisao;
    emit mudou();
    return ok;
}

bool Biblioteca::alternarFavorito(const QString &id)
{
    const int n = indice(id);
    if (n < 0 && (id.startsWith("steam-") || id.startsWith("epic-") || id.startsWith("gog-") || id.startsWith("recomp-"))) {
        m_externos[id].favorito = !m_externos[id].favorito;
        const bool ok = gravar();
        if (!ok) m_externos[id].favorito = !m_externos[id].favorito;
        alterado();
        return ok;
    }
    if (n < 0) return false;
    m_itens[n].favorito = !m_itens[n].favorito;
    const bool ok = gravar();
    if (!ok) m_itens[n].favorito = !m_itens[n].favorito;
    ++m_revisao;
    emit mudou();
    return ok;
}
