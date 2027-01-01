#include "vitrine.h"
#include "biblioteca.h"
#include "capas.h"
#include "loja.h"
#include "rede.h"
#include <QJsonArray>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>
#include <algorithm>

Vitrine::Vitrine(Rede *rede, Biblioteca *biblioteca, Loja *epic, Loja *gog, Loja *steam, Loja *recomp, QObject *pai)
    : QObject(pai), m_rede(rede), m_biblioteca(biblioteca), m_epic(epic), m_gog(gog), m_contaSteam(steam), m_recomp(recomp) {}

static QString reais(double centavos)
{
    return centavos <= 0 ? Vitrine::tr("Grátis") : QLocale(QLocale::Portuguese, QLocale::Brazil).toCurrencyString(centavos / 100);
}

QVariantList Vitrine::lerSteam(const QJsonObject &o)
{
    QVariantList l;
    for (const QJsonValue &v : o["items"].toArray()) {
        if (v["type"].toString("app") != "app") continue;
        const QString id = QString::number(v["id"].toInteger());
        const QJsonObject p = v["price"].toObject();
        // Sem preço pode ser grátis ou ainda não lançado; só a página da loja diz qual.
        l << QVariantMap{{"acao", "vitrine"}, {"loja", "steam"}, {"lojaNome", "Steam"}, {"id", id}, {"nome", v["name"].toString()},
                         {"preco", p.isEmpty() ? tr("Ver na loja") : reais(p["final"].toDouble())},
                         {"cheio", p["initial"].toDouble() > p["final"].toDouble() ? reais(p["initial"].toDouble()) : QString()},
                         {"nativo", v["platforms"]["linux"].toBool()},
                         {"capaUrl", "https://shared.cloudflare.steamstatic.com/store_item_assets/steam/apps/" + id + "/header.jpg"},
                         {"capaReserva", v["tiny_image"].toString()},
                         {"url", "https://store.steampowered.com/app/" + id}};
    }
    return l;
}

static QString semHtml(QString t)
{
    static const QList<QPair<QString, QString>> e{{"&quot;", "\""}, {"&#39;", "'"}, {"&#039;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&nbsp;", " "}, {"&amp;", "&"}};
    for (const auto &[a, b] : e) t.replace(a, b);
    return t.simplified();
}

QVariantList Vitrine::lerSteamCompleta(const QJsonObject &o)
{
    static const QRegularExpression linha("<a\\s[^>]*data-ds-itemkey=\"App_(\\d+)\".*?</a>", QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression titulo("class=\"title\">(.*?)</span>", QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression imagem("<img src=\"(https://[^\"]+)\""), preco("data-price-final=\"(\\d+)\""), cheio("discount_original_price\">([^<]+)<");
    QVariantList l;
    for (auto it = linha.globalMatch(o["results_html"].toString()); it.hasNext();) {
        const auto m = it.next();
        const QString h = m.captured(0), id = m.captured(1), nome = semHtml(titulo.match(h).captured(1));
        if (nome.isEmpty()) continue;
        const double fim = preco.match(h).captured(1).toDouble();
        const QString base = semHtml(cheio.match(h).captured(1));
        const bool gratis = h.contains("discount_final_price free");
        const QString img = semHtml(imagem.match(h).captured(1));
        l << QVariantMap{{"acao", "vitrine"}, {"loja", "steam"}, {"lojaNome", "Steam"}, {"id", id}, {"nome", nome},
                         {"preco", fim > 0 ? reais(fim) : gratis ? tr("Grátis") : tr("Ver na loja")}, {"cheio", base},
                         {"nativo", h.contains("platform_img linux")}, {"capaUrl", QString()}, {"capaReserva", img},
                         {"url", "https://store.steampowered.com/app/" + id}};
    }
    return l;
}

// Todas as imagens que servem de capa deitada, da melhor para a pior. As da Epic vêm em 2560 px: pede reduzidas,
// e deixa a original como opção para o caso de o redutor falhar.
static QStringList capasDaEpic(const QJsonArray &imagens)
{
    QStringList l;
    for (const char *t : {"OfferImageWide", "DieselStoreFrontWide", "featuredMedia", "GalleryImage", "OfferImageTall", "DieselStoreFrontTall", "Thumbnail", ""}) {
        int doTipo = 0;
        for (const QJsonValue &i : imagens) {
            const QString u = i["url"].toString();
            if (!u.startsWith("https://") || (*t ? i["type"].toString() != t : l.contains(u)) || ++doTipo > 2) continue;
            l << u + "?w=854&resize=1" << u;
        }
    }
    l.removeDuplicates();
    return l.mid(0, 10);
}

QVariantList Vitrine::lerEpic(const QJsonObject &o)
{
    QVariantList l;
    for (const QJsonValue &v : o["data"]["Catalog"]["searchStore"]["elements"].toArray()) {
        const QStringList capas = capasDaEpic(v["keyImages"].toArray());
        QString pagina = v["catalogNs"]["mappings"][0]["pageSlug"].toString(v["productSlug"].toString(v["urlSlug"].toString()));
        pagina.remove("/home");
        const QJsonValue p = v["price"]["totalPrice"];
        const double fim = p["discountPrice"].toDouble(), base = p["originalPrice"].toDouble();
        // Preço em outra moeda não é convertido: a página da loja mostra o certo.
        const bool naoSaiu = QDateTime::fromString(v["effectiveDate"].toString(), Qt::ISODateWithMs) > QDateTime::currentDateTimeUtc();
        const bool real = p["currencyCode"].toString() == "BRL";
        l << QVariantMap{{"acao", "vitrine"}, {"loja", "epic"}, {"lojaNome", "Epic Games"}, {"id", v["id"].toString()}, {"nome", v["title"].toString()},
                         {"preco", base <= 0 && naoSaiu ? tr("Em breve") : real ? reais(fim) : tr("Ver na loja")}, {"cheio", real && base > fim ? reais(base) : QString()},
                         {"capaUrl", capas.value(0)}, {"capas", capas},
                         {"url", "https://store.epicgames.com/pt-BR/p/" + pagina}};
    }
    return l;
}

QVariantList Vitrine::lerGog(const QJsonObject &o)
{
    QVariantList l;
    for (const QJsonValue &v : o["products"].toArray()) {
        bool nativo = false;
        for (const QJsonValue &s : v["operatingSystems"].toArray()) nativo |= s.toString() == "linux";
        const double fim = v["price"]["finalMoney"]["amount"].toString().toDouble() * 100, base = v["price"]["baseMoney"]["amount"].toString().toDouble() * 100;
        const bool temPreco = v["price"].isObject();
        // A capa original é um PNG de vários MB; o servidor também entrega uma versão reduzida.
        QStringList capas;
        for (const QString &c : {v["coverHorizontal"].toString(), v["logo"].toString(), v["galaxyBackgroundImage"].toString()}) {
            if (c.isEmpty()) continue;
            if (const qsizetype p = c.lastIndexOf('.'); p > c.lastIndexOf('/')) capas << c.left(p) + "_product_tile_extended_432x243_2x.jpg";
            capas << c;
        }
        if (const QString s = v["screenshots"][0].toString(); !s.isEmpty()) capas << QString(s).replace("{formatter}", "product_card_v2_mobile_slider_639");
        if (const QString c = v["coverVertical"].toString(); !c.isEmpty()) capas << c;
        l << QVariantMap{{"acao", "vitrine"}, {"loja", "gog"}, {"lojaNome", "GOG"}, {"id", v["id"].toString()}, {"nome", v["title"].toString()},
                         {"preco", temPreco ? reais(fim) : tr("Ver na loja")}, {"cheio", base > fim ? reais(base) : QString()}, {"nativo", nativo},
                         {"capaUrl", capas.value(0)}, {"capas", capas}, {"url", v["storeLink"].toString()}};
    }
    return l;
}

QVariantList Vitrine::lerGratis(const QJsonObject &o, const QDateTime &agora)
{
    QVariantList agoraMesmo, depois;
    for (const QJsonValue &v : o["data"]["Catalog"]["searchStore"]["elements"].toArray()) {
        auto janela = [&](const char *campo) {
            for (const QJsonValue &g : v["promotions"][campo].toArray())
                for (const QJsonValue &p : g["promotionalOffers"].toArray())
                    if (p["discountSetting"]["discountPercentage"].toInt(100) == 0)
                        return qMakePair(QDateTime::fromString(p["startDate"].toString(), Qt::ISODate), QDateTime::fromString(p["endDate"].toString(), Qt::ISODate));
            return QPair<QDateTime, QDateTime>();
        };
        const auto a = janela("promotionalOffers"), b = janela("upcomingPromotionalOffers");
        const bool valeAgora = a.first.isValid() && a.first <= agora && agora < a.second;
        const bool vemAi = !valeAgora && b.first.isValid() && b.first > agora;
        if (!valeAgora && !vemAi) continue;
        const QStringList capas = capasDaEpic(v["keyImages"].toArray());
        QString pagina = v["catalogNs"]["mappings"][0]["pageSlug"].toString(v["offerMappings"][0]["pageSlug"].toString(v["productSlug"].toString()));
        pagina.remove("/home");
        const QDateTime quando = (valeAgora ? a.second : b.first).toLocalTime();
        (valeAgora ? agoraMesmo : depois)
            << QVariantMap{{"acao", "vitrine"}, {"loja", "epic"}, {"lojaNome", "Epic Games"}, {"nome", v["title"].toString()}, {"capaUrl", capas.value(0)}, {"capas", capas},
                           {"preco", valeAgora ? tr("Grátis até %1").arg(quando.toString("dd/MM, HH:mm")) : tr("Grátis a partir de %1").arg(quando.toString("dd/MM, HH:mm"))}, {"breve", vemAi},
                           {"url", pagina.isEmpty() ? QString("https://store.epicgames.com/pt-BR/free-games") : "https://store.epicgames.com/pt-BR/p/" + pagina}};
    }
    return agoraMesmo + depois;
}

void Vitrine::carregarGratis()
{
    if (m_gratisEm.isValid() && m_gratisEm.secsTo(QDateTime::currentDateTime()) < 3 * 3600) return;
    m_gratisEm = QDateTime::currentDateTime();
    m_rede->obter(QUrl("https://store-site-backend-static.ak.epicgames.com/freeGamesPromotions?locale=pt-BR&country=BR&allowCountries=BR"), this, [this](const Rede::Resposta &r) {
        if (!r.ok()) { m_gratisEm = {}; return; }
        m_gratis = lerGratis(r.json().object(), QDateTime::currentDateTimeUtc());
        emit mudou();
    });
}

void Vitrine::limpar()
{
    ++m_busca;
    m_pendentes = 0;
    m_texto.clear();
    m_aviso.clear();
    m_resultados.clear();
    emit mudou();
}

void Vitrine::buscar(const QString &t)
{
    limpar();
    m_texto = t.simplified();
    if (m_texto.size() < 2) { emit mudou(); return; }
    const int vez = m_busca;
    m_meus.clear();
    m_steam.clear();
    m_daGog.clear();
    m_daEpic.clear();
    m_falhas.clear();
    for (QVariant v : m_biblioteca->jogos("todos", m_texto)) {
        QVariantMap m = v.toMap();
        if (m["origem"] == "epic" || m["origem"] == "gog") continue;
        m_meus << QVariantMap{{"acao", "vitrine"}, {"loja", m["origem"]}, {"lojaNome", m["origemNome"]}, {"id", m["origem"] == "steam" ? m["appid"].toString() : m["id"].toString()}, {"nome", m["nome"]},
                              {"adquirido", true}, {"instalado", true}, {"itemId", m["id"]}, {"arte", m["arte"]}, {"nativo", m["execucao"] == "nativo"}};
    }
    for (Loja *l : {m_epic, m_gog, m_contaSteam})
        for (const QVariant &v : l ? l->jogos("todos", m_texto) : QVariantList()) {
            QVariantMap m = v.toMap();
            if (l == m_contaSteam && m["instalado"].toBool()) continue;   // já veio da biblioteca, com a arte local
            m["acao"] = "vitrine";
            m["adquirido"] = true;
            m["capaUrl"] = m["heroiUrl"];
            m_meus << m;
        }
    // Os do RecompLauncher são de graça: entram como oferta, e não como jogos que a pessoa já tem.
    m_doRecomp.clear();
    for (const QVariant &v : m_recomp ? m_recomp->jogos("instalar", m_texto) : QVariantList()) {
        QVariantMap m = v.toMap();
        m["acao"] = "vitrine";
        m["preco"] = tr("Grátis");
        m["capaUrl"] = m["heroiUrl"];
        m["capaReserva"] = v.toMap()["capaUrl"];
        m_doRecomp << m;
    }
    m_pendentes = 3;
    juntar();
    buscarSteam(vez);
    buscarEpic(vez, false);
    // O catálogo da GOG não tem português: com "pt-BR" ele responde vazio.
    QUrl g("https://catalog.gog.com/v1/catalog");
    g.setQuery(QUrlQuery{{"limit", "48"}, {"order", "desc:score"}, {"query", "like:" + QString::fromLatin1(QUrl::toPercentEncoding(m_texto))}, {"countryCode", "BR"}, {"currencyCode", "BRL"}, {"locale", "en-US"}, {"productType", "in:game,pack"}});
    m_rede->obter(g, this, [this, vez](const Rede::Resposta &r) {
        if (vez != m_busca) return;
        --m_pendentes;
        if (r.ok()) m_daGog = lerGog(r.json().object());
        else m_falhas << "GOG";
        juntar();
    });
}

// A consulta rápida da Steam devolve só 10 jogos. A da página da loja devolve todos, então é ela a principal.
void Vitrine::buscarSteam(int vez)
{
    const QString termo = QString::fromLatin1(QUrl::toPercentEncoding(m_texto));
    QUrl u("https://store.steampowered.com/search/results/");
    u.setQuery(QUrlQuery{{"term", termo}, {"start", "0"}, {"count", "50"}, {"infinite", "1"}, {"category1", "998"}, {"ignore_preferences", "1"}, {"l", "brazilian"}, {"cc", "BR"}});
    m_rede->obter(u, this, [this, vez, termo](const Rede::Resposta &r) {
        if (vez != m_busca) return;
        const QJsonObject o = r.json().object();
        if (r.ok() && o.contains("results_html")) {
            --m_pendentes;
            m_steam = lerSteamCompleta(o);
            capasDaSteam(vez);
            juntar();
            return;
        }
        QUrl s("https://store.steampowered.com/api/storesearch/");
        s.setQuery(QUrlQuery{{"term", termo}, {"l", "brazilian"}, {"cc", "BR"}});
        m_rede->obter(s, this, [this, vez](const Rede::Resposta &r) {
            if (vez != m_busca) return;
            --m_pendentes;
            if (r.ok()) m_steam = lerSteam(r.json().object());
            else m_falhas << "Steam";
            juntar();
        });
    });
}

QStringList Vitrine::enderecosDaSteam(const QJsonObject &arte, const QStringList &tipos)
{
    // Os mesmos arquivos em duas redes de distribuição: se uma estiver fora do ar, a outra atende.
    QStringList l;
    const QString f = arte["asset_url_format"].toString();
    for (const char *rede : {"https://shared.cloudflare.steamstatic.com/store_item_assets/", "https://shared.fastly.steamstatic.com/store_item_assets/"})
        for (const QString &t : tipos)
            if (const QString n = arte[t].toString(); !f.isEmpty() && !n.isEmpty()) l << rede + QString(f).replace("${FILENAME}", n);
    return l;
}

// A lista traz só miniaturas; a loja informa o endereço da arte grande de cada jogo.
void Vitrine::capasDaSteam(int vez)
{
    if (m_steam.isEmpty()) return;
    QJsonArray ids;
    for (const QVariant &v : std::as_const(m_steam)) ids.append(QJsonObject{{"appid", v.toMap()["id"].toInt()}});
    const QJsonObject p{{"ids", ids}, {"context", QJsonObject{{"language", "english"}, {"country_code", "BR"}}}, {"data_request", QJsonObject{{"include_assets", true}}}};
    QUrl u("https://api.steampowered.com/IStoreBrowseService/GetItems/v1/");
    u.setQuery(QUrlQuery{{"input_json", QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact))))}});
    m_rede->obter(u, this, [this, vez](const Rede::Resposta &r) {
        if (vez != m_busca || !r.ok()) return;
        QHash<QString, QStringList> capas;
        for (const QJsonValue &v : r.json()["response"]["store_items"].toArray()) {
            const QJsonObject a = v["assets"].toObject();
            capas[QString::number(v["appid"].toInt())] = enderecosDaSteam(a, {"header", "main_capsule", "library_hero", "small_capsule"});
        }
        for (QVariant &v : m_steam) {
            QVariantMap m = v.toMap();
            if (const QStringList c = capas.value(m["id"].toString()); !c.isEmpty()) { m["capaUrl"] = c.first(); m["capas"] = c; v = m; }
        }
        juntar();
    });
}

// O mesmo serviço que o site da Epic e o Legendary usam. São dois endereços: se um recusar, tenta o outro.
void Vitrine::buscarEpic(int vez, bool reserva)
{
    static const QString consulta = "query q($k:String!){Catalog{searchStore(keywords:$k,count:40,country:\"BR\",locale:\"pt-BR\",category:\"games/edition/base|bundles/games|games/demo\",sortBy:\"relevancy\",sortDir:\"DESC\"){"
        "elements{title id productSlug urlSlug effectiveDate keyImages{type url}catalogNs{mappings(pageType:\"productHome\"){pageSlug}}price(country:\"BR\"){totalPrice{discountPrice originalPrice currencyCode}}}}}}";
    QUrl u(reserva ? "https://launcher.store.epicgames.com/graphql" : "https://store.epicgames.com/graphql");
    const QString vars = QString::fromUtf8(QJsonDocument(QJsonObject{{"k", m_texto}}).toJson(QJsonDocument::Compact));
    u.setQuery(QUrlQuery{{"operationName", "q"}, {"query", QString::fromLatin1(QUrl::toPercentEncoding(consulta))}, {"variables", QString::fromLatin1(QUrl::toPercentEncoding(vars))}});
    m_rede->obter(u, this, [this, vez, reserva](const Rede::Resposta &r) {
        if (vez != m_busca) return;
        const QJsonObject o = r.json().object();
        const bool veio = r.ok() && o["data"]["Catalog"]["searchStore"]["elements"].isArray();
        if (!veio && !reserva) { buscarEpic(vez, true); return; }
        --m_pendentes;
        if (veio) m_daEpic = lerEpic(o);
        else m_falhas << "Epic";
        juntar();
    });
}

void Vitrine::juntar()
{
    // Já é seu? Compara pelo código da loja e também pelo nome, porque a Epic usa códigos diferentes no catálogo.
    auto chaves = [](const QVariantMap &m) {
        const QString l = m["loja"].toString() + '-';
        return QStringList{l + m["id"].toString(), l + "nome-" + Biblioteca::normal(m["nome"].toString()).remove(QRegularExpression("[^\\p{L}\\p{N}]"))};
    };
    QSet<QString> tenho;
    for (const QVariant &v : std::as_const(m_meus)) for (const QString &c : chaves(v.toMap())) tenho.insert(c);
    QVariantList loja;
    for (const QVariant &v : m_steam + m_daEpic + m_daGog + m_doRecomp) {
        const QStringList c = chaves(v.toMap());
        if (!tenho.contains(c[0]) && !tenho.contains(c[1])) loja << v;
    }
    std::stable_sort(loja.begin(), loja.end(), [this](const QVariant &a, const QVariant &b) {
        return Capas::semelhanca(a.toMap()["nome"].toString(), m_texto) > Capas::semelhanca(b.toMap()["nome"].toString(), m_texto);
    });
    m_resultados = m_meus + loja;
    // O mesmo jogo em outra loja empresta a capa, se todas as desta falharem.
    QHash<QString, QStringList> porNome;
    for (const QVariant &v : std::as_const(m_resultados)) {
        const QVariantMap m = v.toMap();
        porNome[chaves(m)[1].section("-nome-", 1)] << m["capaUrl"].toString() << m["capas"].toStringList();
    }
    for (QVariant &v : m_resultados) {
        QVariantMap m = v.toMap();
        if (m.contains("arte")) continue;
        QStringList c = QStringList{m["capaUrl"].toString()} + m["capas"].toStringList() + QStringList{m["capaReserva"].toString()} + porNome.value(chaves(m)[1].section("-nome-", 1));
        c.removeAll(QString());
        c.removeDuplicates();
        m["capas"] = c;
        v = m;
    }
    // Só se a Epic não responder: o caminho que sobra é a página dela.
    if (m_falhas.contains("Epic"))
        m_resultados << QVariantMap{{"acao", "vitrine"}, {"loja", "epic"}, {"lojaNome", "Epic Games"}, {"nome", tr("Procurar no site da Epic")}, {"preco", tr("Abre no navegador")}, {"atalho", true},
                                    {"url", "https://store.epicgames.com/pt-BR/browse?sortBy=relevancy&sortDir=DESC&q=" + QString::fromLatin1(QUrl::toPercentEncoding(m_texto))}};
    m_aviso = m_falhas.isEmpty() ? QString() : m_falhas.size() == 3 ? tr("Nenhuma loja respondeu. Confira a internet.") : tr("Sem resposta de: %1.").arg(m_falhas.join(", "));
    emit mudou();
}
