#include "capas.h"
#include "biblioteca.h"
#include "rede.h"
#include "segredos.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#include <algorithm>

static const QString SGDB = QStringLiteral("https://www.steamgriddb.com/api/v2");
static const QString CDN = QStringLiteral("https://shared.cloudflare.steamstatic.com/store_item_assets/");

Capas::Capas(Rede *rede, Imagens *imagens, Biblioteca *biblioteca, const QString &dados, QObject *pai)
    : QObject(pai), m_rede(rede), m_imagens(imagens), m_biblioteca(biblioteca), m_dados(dados)
{
    m_chave = QString::fromLatin1(Segredos::ler(m_dados + "/contas/steamgriddb")).trimmed();
}

// Só as palavras, sem acento, marca registrada ou pontuação.
static QStringList palavras(const QString &nome)
{
    QString s;
    for (QChar c : nome.normalized(QString::NormalizationForm_KD)) {
        if (c.category() == QChar::Mark_NonSpacing || c == QChar(0x2122) || c == QChar(0xae) || c == QChar(0xa9) || c == '\'' || c == QChar(0x2019)) continue;
        s += c.isLetterOrNumber() ? c.toCaseFolded() : QChar(' ');
    }
    // "™" vira "TM" na normalização: retira antes, pelo texto original.
    if (nome.contains(QChar(0x2122))) return palavras(QString(nome).remove(QChar(0x2122)));
    return s.split(' ', Qt::SkipEmptyParts);
}

double Capas::semelhanca(const QString &a, const QString &b)
{
    const QStringList x = palavras(a), y = palavras(b);
    if (x.isEmpty() || y.isEmpty()) return 0;
    if (x.join("") == y.join("")) return 1;
    // Número diferente é outro jogo: "Portal" não é "Portal 2".
    auto numeros = [](const QStringList &l) {
        static const QSet<QString> romanos{"ii", "iii", "iv", "v", "vi", "vii", "viii", "ix", "x"};
        QSet<QString> s;
        for (const QString &p : l) if (p[0].isDigit() || romanos.contains(p)) s.insert(p);
        return s;
    };
    const QSet<QString> sx(x.begin(), x.end()), sy(y.begin(), y.end());
    const double comuns = double((sx & sy).size());
    const double j = comuns / double((sx | sy).size());
    return numeros(x) == numeros(y) ? j : j * 0.5;
}

Capas::Achado Capas::melhor(const QList<Achado> &l, const QString &nome, double minimo)
{
    Achado m;
    double nota = minimo;
    for (const Achado &a : l)
        if (const double s = semelhanca(a.nome, nome); s > nota || (s == nota && !m.id)) { nota = s; m = a; }
    return m;
}

void Capas::doSteamGridDB(const QString &nome, const QString &tipo, bool escolher, Lista pronto)
{
    const QUrl busca(SGDB + "/search/autocomplete/" + QString::fromLatin1(QUrl::toPercentEncoding(nome)));
    m_rede->obter(busca, this, [=, this](const Rede::Resposta &r) {
        if (!r.ok()) { pronto({}, r.semInternet() || r.status >= 500 || r.status == 429); return; }
        QList<Achado> l;
        for (const QJsonValue &v : r.json()["data"].toArray()) l.append({v["name"].toString(), v["id"].toInt()});
        Achado a = melhor(l, nome, escolher ? 0 : 0.7);
        if (escolher && !a.id && !l.isEmpty()) a = l.first();
        if (!a.id) { pronto({}, false); return; }
        QUrl u(SGDB + (tipo == "heroi" ? "/heroes/game/" : "/grids/game/") + QString::number(a.id));
        QUrlQuery q{{"types", "static"}, {"nsfw", "false"}, {"humor", "false"}, {"epilepsy", "false"}};
        q.addQueryItem("dimensions", tipo == "heroi" ? "1920x620,3840x1240,1600x650" : "600x900,342x482,660x930");
        u.setQuery(q);
        m_rede->obter(u, this, [=](const Rede::Resposta &r2) {
            QVariantList s;
            for (const QJsonValue &v : r2.json()["data"].toArray())
                s.append(QVariantMap{{"miniatura", v["thumb"].toString()}, {"url", v["url"].toString()}, {"fonte", "SteamGridDB"}, {"jogo", a.nome}});
            pronto(s, r2.semInternet() || r2.status >= 500);
        }, m_chave);
    }, m_chave);
}

void Capas::daSteam(const QString &nome, const QString &tipo, bool escolher, Lista pronto)
{
    QUrl u("https://store.steampowered.com/api/storesearch/");
    u.setQuery(QUrlQuery{{"term", QString::fromLatin1(QUrl::toPercentEncoding(nome))}, {"l", "english"}, {"cc", "BR"}});
    m_rede->obter(u, this, [=, this](const Rede::Resposta &r) {
        if (!r.ok()) { pronto({}, r.semInternet() || r.status >= 500 || r.status == 429); return; }
        QList<Achado> l;
        for (const QJsonValue &v : r.json()["items"].toArray()) l.append({v["name"].toString(), v["id"].toInt()});
        if (!escolher) {
            const Achado a = melhor(l, nome, 0.7);
            l = a.id ? QList<Achado>{a} : QList<Achado>{};
        }
        l = l.mid(0, 6);
        if (l.isEmpty()) { pronto({}, false); return; }
        artesDaSteam(l, tipo, pronto);
    });
}

// Pergunta à loja o endereço exato de cada arte. Se ela não responder, usa os endereços antigos,
// que continuam valendo para a maioria dos jogos.
void Capas::artesDaSteam(const QList<Achado> &jogos, const QString &tipo, Lista pronto)
{
    QJsonArray ids;
    for (const Achado &a : jogos) ids.append(QJsonObject{{"appid", a.id}});
    const QJsonObject p{{"ids", ids}, {"context", QJsonObject{{"language", "english"}, {"country_code", "BR"}}},
                        {"data_request", QJsonObject{{"include_assets", true}}}};
    QUrl u("https://api.steampowered.com/IStoreBrowseService/GetItems/v1/");
    u.setQuery(QUrlQuery{{"input_json", QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact))))}});
    m_rede->obter(u, this, [=](const Rede::Resposta &r) {
        QHash<int, QJsonObject> artes;
        if (r.ok())
            for (const QJsonValue &v : r.json()["response"]["store_items"].toArray()) artes.insert(v["appid"].toInt(), v["assets"].toObject());
        QVariantList s;
        for (const Achado &a : jogos) {
            const QJsonObject o = artes.value(a.id);
            const QString campo = tipo == "heroi" ? "library_hero" : "library_capsule";
            QString grande, pequena;
            if (const QString f = o["asset_url_format"].toString(); !f.isEmpty()) {
                const QString n1 = o[campo].toString(), n2 = o[campo + "_2x"].toString(n1);
                if (n1.isEmpty()) continue;  // este jogo não tem a arte
                pequena = CDN + QString(f).replace("${FILENAME}", n1);
                grande = CDN + QString(f).replace("${FILENAME}", n2);
            } else {
                const QString base = CDN + "steam/apps/" + QString::number(a.id);
                pequena = base + (tipo == "heroi" ? "/library_hero.jpg" : "/library_600x900.jpg");
                grande = tipo == "heroi" ? pequena : base + "/library_600x900_2x.jpg";
            }
            s.append(QVariantMap{{"miniatura", pequena}, {"url", grande}, {"fonte", "Steam"}, {"jogo", a.nome}});
        }
        pronto(s, false);
    });
}

void Capas::procurar(const QString &nome, const QString &tipo)
{
    const int busca = ++m_busca;
    m_resultados.clear();
    m_aviso.clear();
    m_pendentes = 0;
    if (nome.trimmed().isEmpty()) { emit mudou(); return; }
    auto recebe = [this, busca](bool primeiro) {
        return [this, busca, primeiro](const QVariantList &l, bool falha) {
            if (busca != m_busca) return;  // o usuário já pediu outra coisa
            --m_pendentes;
            m_resultados = primeiro ? l + m_resultados : m_resultados + l;
            if (falha) m_aviso = tr("Não foi possível falar com o servidor. Confira a internet.");
            else if (m_resultados.isEmpty() && !m_pendentes) m_aviso = tr("Nenhuma arte encontrada. Tente outro nome.");
            if (!m_resultados.isEmpty()) m_aviso.clear();
            emit mudou();
        };
    };
    m_pendentes = temChave() ? 2 : 1;
    emit mudou();
    if (temChave()) doSteamGridDB(nome, tipo, true, recebe(true));
    daSteam(nome, tipo, true, recebe(false));
}

void Capas::baixar(const QString &url, const QString &tipo)
{
    m_imagens->salvar(url, m_dados + "/capas/" + QUuid::createUuid().toString(QUuid::WithoutBraces), this,
                      [this, tipo](const QString &arq) { emit baixada(tipo, arq); });
}

void Capas::conferirChave(const QString &texto)
{
    const QString chave = texto.trimmed();
    m_rede->obter(QUrl(SGDB + "/search/autocomplete/portal"), this, [this, chave](const Rede::Resposta &r) {
        if (r.status == 401 || r.status == 403) { emit chaveConferida(false, tr("O SteamGridDB não aceitou esta chave.")); return; }
        if (!r.ok()) { emit chaveConferida(false, tr("Não foi possível falar com o SteamGridDB. Confira a internet.")); return; }
        if (!Segredos::gravar(m_dados + "/contas/steamgriddb", chave.toLatin1())) { emit chaveConferida(false, tr("Não foi possível salvar a chave.")); return; }
        m_chave = chave;
        emit mudou();
        emit chaveConferida(true, tr("SteamGridDB conectado."));
        m_biblioteca->esquecerBuscasDeArte();  // com o acervo novo, vale procurar de novo o que não foi achado
        completar();
    }, chave);
}

void Capas::removerChave()
{
    Segredos::apagar(m_dados + "/contas/steamgriddb");
    m_chave.clear();
    emit mudou();
}

void Capas::procurarUma(const QString &nome, const QString &tipo, std::function<void(const QString &, bool)> pronto)
{
    auto naSteam = [=, this](bool falhaAntes) {
        daSteam(nome, tipo, false, [=](const QVariantList &l, bool falha) {
            pronto(l.isEmpty() ? QString() : l.first().toMap()["url"].toString(), l.isEmpty() && (falha || falhaAntes));
        });
    };
    if (!temChave()) { naSteam(false); return; }
    doSteamGridDB(nome, tipo, false, [=](const QVariantList &l, bool falha) {
        if (!l.isEmpty()) pronto(l.first().toMap()["url"].toString(), false);
        else naSteam(falha);
    });
}

void Capas::completar()
{
    const QStringList l = m_biblioteca->semArte();
    for (const QString &id : l)
        if (!m_fila.contains(id)) m_fila.append(id);
    if (!m_completando) proximo();
}

void Capas::proximo()
{
    m_completando = !m_fila.isEmpty();
    if (!m_completando) return;
    const QString id = m_fila.takeFirst();
    const QVariantMap item = m_biblioteca->item(id);
    if (item.isEmpty()) { proximo(); return; }
    const QString nome = item["nome"].toString();

    struct Estado { int faltam = 0; bool falha = false; QString capa, heroi; };
    auto e = std::make_shared<Estado>();
    auto terminar = [=, this] {
        if (--e->faltam > 0) return;
        m_biblioteca->definirArte(id, nome, e->capa, e->heroi, !e->falha);
        // Um de cada vez e com folga: não sobrecarrega os servidores.
        QTimer::singleShot(400, this, &Capas::proximo);
    };
    QStringList tipos;
    if (item["capa"].toString().isEmpty()) tipos << "capa";
    if (item["heroi"].toString().isEmpty()) tipos << "heroi";
    e->faltam = int(tipos.size());
    if (tipos.isEmpty()) { proximo(); return; }
    for (const QString &tipo : std::as_const(tipos))
        procurarUma(nome, tipo, [=, this](const QString &url, bool falha) {
            if (url.isEmpty()) { e->falha |= falha; terminar(); return; }
            m_imagens->salvar(url, m_dados + "/capas/" + id + (tipo == "heroi" ? "-fundo" : "-capa"), this, [=](const QString &arq) {
                (tipo == "heroi" ? e->heroi : e->capa) = arq;
                terminar();
            });
        });
}
