#include "contasteam.h"
#include "rede.h"
#include "steam.h"
#include "vdf.h"
#include "vitrine.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrlQuery>
#include <QtEndian>

static constexpr int LOTE = 100;
static constexpr qint64 DIA = 24 * 3600;

ContaSteam::ContaSteam(Rede *rede, Steam *steam, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai)
    : Loja("steam", "Steam", {}, rede, ambiente, dados, pai), m_steam(steam)
{
    carregarLista();
    carregarConta();
    m_usuario = m_steam->usuario();
    marcarInstalados();
    connect(m_steam, &Steam::mudou, this, [this] {
        m_usuario = m_steam->usuario();
        marcarInstalados();
        atualizar();      // jogo comprado ou instalado agora
    });
    // Jogo comprado sem instalar não mexe na pasta dos jogos, mas aparece nos arquivos quando a Steam fecha.
    connect(m_steam, &Steam::abertaMudou, this, [this] { if (m_steam->aberta()) m_olhar.start(15000); else { m_olhar.stop(); atualizar(); } });
    // Logo depois de entrar na conta, a lista aparece aqui sem precisar fechar a Steam.
    connect(&m_olhar, &QTimer::timeout, this, [this] {
        if (m_steam->conta().isEmpty()) return;
        const qint64 q = QFileInfo(m_steam->raiz() + "/appcache/packageinfo.vdf").lastModified().toMSecsSinceEpoch() + QFileInfo(m_steam->raiz() + "/appcache/librarycache").lastModified().toMSecsSinceEpoch();
        if (q != std::exchange(m_vistoEm, q)) atualizar();
    });
    connect(m_steam, &Steam::baixandoMudou, this, [this] { alterado(); });
}

bool ContaSteam::conectada() const { return m_steam->instalada() || completa(); }

// ---- De onde vem a lista ----
QSet<quint32> ContaSteam::locais(const QString &raiz, const QString &conta)
{
    QSet<quint32> r;
    auto por = [&](const QString &t) { bool ok; if (const uint n = t.toUInt(&ok); ok && n > 0 && n < 0x80000000u) r.insert(n); };   // acima disso são atalhos de outros programas
    if (raiz.isEmpty()) return r;
    const QString u = raiz + "/userdata/" + conta + "/config";
    if (!conta.isEmpty()) {
        const QVariantMap apps = Vdf::ler(u + "/localconfig.vdf")["userlocalconfigstore"].toMap()["software"].toMap()["valve"].toMap()["steam"].toMap()["apps"].toMap();
        for (auto it = apps.begin(); it != apps.end(); ++it) por(it.key());
        for (const QString &f : QDir(u + "/librarycache").entryList({"*.json"}, QDir::Files)) por(f.section('.', 0, 0));
    }
    // A Steam guarda aqui as artes de tudo que aparece na biblioteca. Já foi "123_header.jpg" e hoje é uma pasta "123".
    for (const QString &f : QDir(raiz + "/appcache/librarycache").entryList(QDir::AllEntries | QDir::NoDotAndDotDot)) por(f.section('_', 0, 0));
    // Só com uma conta neste PC: com mais de uma, o arquivo mistura as licenças de todas.
    if (!conta.isEmpty() && QDir(raiz + "/userdata").entryList(QDir::Dirs | QDir::NoDotAndDotDot).filter(QRegularExpression("^[1-9]\\d*$")).size() == 1)
        if (QFile f(raiz + "/appcache/packageinfo.vdf"); f.size() < 256 << 20 && f.open(QIODevice::ReadOnly)) r += lerLicencas(f.readAll());
    return r;
}

QString ContaSteam::codigoDe(const QUrl &url) const
{
    // Endereço inventado pela nossa janela de login, só com os números dos jogos.
    if (url.scheme() != "https" || url.host() != "localhost" || url.path() != "/steam") return {};
    const QString t = QUrlQuery(url).queryItemValue("jogos");
    // Sem expressão regular: listas com milhares de jogos passariam do limite dela.
    const bool so = std::all_of(t.begin(), t.end(), [](QChar c) { return c == ',' || (c >= '0' && c <= '9'); });
    return so && t.contains(QRegularExpression("[1-9]")) ? t : QString();
}

void ContaSteam::entrar(const QString &codigo)
{
    m_daConta.clear();
    for (const QString &x : codigo.split(',')) if (const uint n = x.toUInt()) m_daConta.insert(n);
    gravarConta();
    emit loginTerminou(completa(), completa() ? QString() : tr("A Steam não informou nenhum jogo nesta conta."));
    atualizar();
}

void ContaSteam::esquecerLogin()
{
    m_daConta.clear();
    gravarConta();
    // O que os arquivos da Steam mostram volta na próxima atualização.
    const QSet<quint32> ficam = m_steam->instalada() ? locais(m_steam->raiz(), m_steam->conta()) : QSet<quint32>();
    for (auto it = m_jogos.begin(); it != m_jogos.end();) it = it->instalado || ficam.contains(it.key().toUInt()) ? std::next(it) : m_jogos.erase(it);
    gravarLista();
    alterado();
}

void ContaSteam::marcarInstalados()
{
    QSet<QString> agora;
    bool mudou = false, novidade = false;
    for (const JogoSteam &s : m_steam->jogos()) {
        const QString id = QString::number(s.appid);
        agora.insert(id);
        JogoLoja &j = m_jogos[id];
        if (j.id.isEmpty()) { j.id = id; j.titulo = s.nome; j.heroi = "https://shared.cloudflare.steamstatic.com/store_item_assets/steam/apps/" + id + "/header.jpg"; mudou = true; }
        if (!j.instalado || j.pasta != s.pasta) { j.instalado = true; j.pasta = s.pasta; mudou = true; }
        j.plataforma = s.proton ? "windows" : "linux";
        novidade |= j.pendente != s.atualizar;
        j.pendente = s.atualizar;
    }
    for (JogoLoja &j : m_jogos) if (j.instalado && !agora.contains(j.id)) { j.instalado = false; j.pasta.clear(); mudou = true; }
    if (mudou) gravarLista();
    if (mudou || novidade || m_visto != m_steam->baixando()) { m_visto = m_steam->baixando(); alterado(); }
}

void ContaSteam::atualizar()
{
    if (!conectada() || !m_fila.isEmpty() || !m_pedindo.isEmpty()) return;
    const qint64 agora = QDateTime::currentSecsSinceEpoch();
    QSet<quint32> todos = m_daConta;
    if (m_steam->instalada()) todos += locais(m_steam->raiz(), m_steam->conta());
    // Uma vez por mês confere tudo: jogos mudam de nome e de capa.
    const bool refazer = agora - m_refeito > 30 * DIA;
    if (refazer) { m_refeito = agora; m_ignorados.clear(); m_ausentes.clear(); }
    for (const JogoSteam &s : m_steam->jogos()) todos.insert(s.appid);
    for (quint32 id : std::as_const(todos)) {
        const QString k = QString::number(id);
        const bool pronto = m_jogos.contains(k) && m_jogos[k].versao == "loja" && !refazer;
        if (!pronto && !m_ignorados.contains(id) && m_ausentes.value(id) < agora) m_fila << id;
    }
    // Saiu da conta (reembolso, por exemplo): some da lista.
    bool tirou = false;
    for (auto it = m_jogos.begin(); it != m_jogos.end();) {
        if (it->instalado || todos.contains(it.key().toUInt())) { ++it; continue; }
        it = m_jogos.erase(it);
        tirou = true;
    }
    if (tirou) { gravarLista(); alterado(); }
    if (m_fila.isEmpty()) { gravarConta(); return; }
    std::sort(m_fila.begin(), m_fila.end());
    m_falhou = false;
    ocupar(1);
    consultar();
}

void ContaSteam::consultar()
{
    if (m_fila.isEmpty()) { terminar(); return; }
    QJsonArray ids;
    while (!m_fila.isEmpty() && ids.size() < LOTE) { const quint32 id = m_fila.takeFirst(); m_pedindo.insert(id); ids.append(QJsonObject{{"appid", qint64(id)}}); }
    const QJsonObject p{{"ids", ids}, {"context", QJsonObject{{"language", "brazilian"}, {"country_code", "BR"}}}, {"data_request", QJsonObject{{"include_assets", true}, {"include_platforms", true}}}};
    QUrl u("https://api.steampowered.com/IStoreBrowseService/GetItems/v1/");
    u.setQuery(QUrlQuery{{"input_json", QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact))))}});
    m_rede->obter(u, this, [this](const Rede::Resposta &r) {
        const QJsonArray itens = r.json()["response"]["store_items"].toArray();
        if (!r.ok() || itens.isEmpty()) {
            m_falhou = true;      // fica com o que já tem e tenta de novo na próxima vez
            m_fila.clear();
            m_pedindo.clear();
            terminar();
            return;
        }
        for (const QJsonValue &v : itens) {
            const quint32 id = quint32(v["id"].toInteger());
            if (v["success"].toInt() != 1 || !m_pedindo.remove(id)) continue;   // sem resposta: fica para o appinfo
            if (v["type"].toInt() != 0) { m_ignorados.insert(id); if (auto it = m_jogos.find(QString::number(id)); it != m_jogos.end() && !it->instalado) m_jogos.erase(it); continue; }
            JogoLoja &j = m_jogos[QString::number(id)];
            j.id = QString::number(id);
            j.titulo = v["name"].toString();
            j.versao = "loja";    // nome e capas conferidos
            j.nativo = v["platforms"]["steamos_linux"].toBool();
            if (!j.instalado) j.plataforma = j.nativo ? "linux" : "windows";
            const QJsonObject a = v["assets"].toObject();
            const QStringList em = Vitrine::enderecosDaSteam(a, {"library_capsule", "hero_capsule", "header"}), deitada = Vitrine::enderecosDaSteam(a, {"header", "main_capsule"});
            j.capa = em.value(0);
            j.heroi = deitada.value(0);
        }
        // Os que a loja não descreve continuam em m_pedindo: o appinfo da Steam pode saber o nome.
        if (!m_pedindo.isEmpty()) {
            QFile f(m_steam->raiz() + "/appcache/appinfo.vdf");
            const auto info = !m_steam->raiz().isEmpty() && f.open(QIODevice::ReadOnly) ? lerAppinfo(f.readAll(), m_pedindo) : QHash<quint32, QPair<QString, QString>>();
            for (quint32 id : std::as_const(m_pedindo)) {
                const auto [nome, tipo] = info.value(id);
                const QString k = QString::number(id);
                if (!nome.isEmpty() && tipo.toLower() == "game") {
                    JogoLoja &j = m_jogos[k];
                    j.id = k;
                    j.titulo = nome;
                    j.versao = "loja";
                    j.capa = "https://shared.cloudflare.steamstatic.com/store_item_assets/steam/apps/" + k + "/library_600x900.jpg";
                    j.heroi = "https://shared.cloudflare.steamstatic.com/store_item_assets/steam/apps/" + k + "/header.jpg";
                } else if (!tipo.isEmpty()) m_ignorados.insert(id);
                else m_ausentes[id] = QDateTime::currentSecsSinceEpoch() + 7 * DIA;
            }
            m_pedindo.clear();
        }
        alterado();
        consultar();
    });
}

void ContaSteam::terminar()
{
    m_semDados = int(m_ausentes.size());
    gravarLista();
    gravarConta();
    ocupar(-1);
    definirErro(m_falhou && m_jogos.isEmpty() ? tr("A loja da Steam não respondeu. Confira a internet.") : QString());
    alterado();
}

void ContaSteam::detalhar(const QString &id, const QString &)
{
    QTimer::singleShot(0, this, [this, id] { emit detalhesProntos(id, {}); });
}

int ContaSteam::progresso(const QString &id) const { return m_steam->baixando().value(id.toUInt(), -1); }

// ---- Guardado em disco: só números de jogos ----
void ContaSteam::carregarConta()
{
    QFile f(m_dados + "/lojas/steam-conta.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (const QJsonValue &v : o["jogos"].toArray()) m_daConta.insert(quint32(v.toInteger()));
    for (const QJsonValue &v : o["ignorados"].toArray()) m_ignorados.insert(quint32(v.toInteger()));
    const QJsonObject a = o["ausentes"].toObject();
    for (auto it = a.begin(); it != a.end(); ++it) m_ausentes.insert(it.key().toUInt(), it->toInteger());
    m_semDados = int(m_ausentes.size());
    m_refeito = o["refeito"].toInteger();
}

void ContaSteam::gravarConta() const
{
    auto lista = [](const QSet<quint32> &s) { QJsonArray a; QList<quint32> l(s.begin(), s.end()); std::sort(l.begin(), l.end()); for (quint32 x : l) a.append(qint64(x)); return a; };
    QJsonObject a;
    for (auto it = m_ausentes.cbegin(); it != m_ausentes.cend(); ++it) a.insert(QString::number(it.key()), it.value());
    QDir().mkpath(m_dados + "/lojas");
    QSaveFile f(m_dados + "/lojas/steam-conta.json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    f.write(QJsonDocument(QJsonObject{{"jogos", lista(m_daConta)}, {"ignorados", lista(m_ignorados)}, {"ausentes", a}, {"refeito", m_refeito}}).toJson(QJsonDocument::Compact));
    f.commit();
}

// ---- appinfo.vdf ----
// Cabeçalho, depois um bloco por aplicativo. Nas versões novas (0x29) os nomes das chaves ficam em uma tabela no fim.
// Cada licença: número, 20 bytes de conferência, número da mudança, (código, nas versões novas) e uma árvore de chaves. Qualquer
// coisa fora do esperado encerra a leitura: fica o que já foi lido.
QSet<quint32> ContaSteam::lerLicencas(const QByteArray &d)
{
    QSet<quint32> r;
    const char *p = d.constData();
    const qint64 n = d.size();
    auto u32 = [&](qint64 i) { return i >= 0 && i + 4 <= n ? qFromLittleEndian<quint32>(p + i) : 0u; };
    const quint32 versao = u32(0) & 0xff;
    if ((u32(0) >> 8) != 0x065655 || versao < 0x27 || versao > 0x28) return r;
    qint64 i = 8;
    while (i + 4 <= n) {
        const quint32 licenca = u32(i);
        if (licenca == 0xffffffff) break;
        i += 4 + 20 + 4 + (versao == 0x28 ? 8 : 0);
        int nivel = 0;
        QList<QByteArray> caminho;
        QSet<quint32> jogos;
        auto texto = [&](QByteArray *t) { const qsizetype z = d.indexOf('\0', i); if (z < 0) return false; if (t) *t = d.mid(i, z - i); i = z + 1; return true; };
        for (;;) {
            if (i >= n) return r;
            const quint8 tag = quint8(p[i++]);
            if (tag == 0x08 || tag == 0x0b) { if (--nivel < 0) break; if (!caminho.isEmpty()) caminho.removeLast(); continue; }
            QByteArray chave;
            if (!texto(&chave)) return r;
            if (tag == 0x00) { if (++nivel > 32) return r; caminho << chave.toLower(); }
            else if (tag == 0x01) { if (!texto(nullptr)) return r; }
            else if (tag == 0x02) { if (caminho.size() == 2 && caminho[1] == "appids") jogos.insert(u32(i)); i += 4; }
            else if (tag == 0x03 || tag == 0x04 || tag == 0x06) i += 4;
            else if (tag == 0x07 || tag == 0x0a) i += 8;
            else return r;
        }
        if (licenca) r += jogos;          // a licença 0 é a da própria Steam, igual para todo mundo
    }
    r.remove(0);
    return r;
}

QHash<quint32, QPair<QString, QString>> ContaSteam::lerAppinfo(const QByteArray &d, const QSet<quint32> &quais)
{
    QHash<quint32, QPair<QString, QString>> r;
    const char *p = d.constData();
    const qint64 n = d.size();
    auto u32 = [&](qint64 i) { return i >= 0 && i + 4 <= n ? qFromLittleEndian<quint32>(p + i) : 0u; };
    const quint32 versao = u32(0) & 0xff;
    if ((u32(0) >> 8) != 0x075644 || versao < 0x27 || versao > 0x29) return r;
    QList<QByteArray> tabela;
    qint64 i = 8, fim = n;
    if (versao == 0x29) {
        if (n < 20) return r;
        const qint64 t = qFromLittleEndian<qint64>(p + 8);
        i = 16;
        if (t < 16 || t + 4 > n) return r;
        fim = t;
        qint64 q = t + 4;
        for (quint32 k = u32(t); k && q < n; --k) { const qsizetype z = d.indexOf('\0', q); if (z < 0) break; tabela << d.mid(q, z - q); q = z + 1; }
    }
    const qint64 cabeca = versao >= 0x28 ? 60 : 40;    // o que vem depois de "número" e "tamanho", até os dados
    while (i + 8 <= fim) {
        const quint32 id = u32(i);
        if (!id) break;
        const qint64 tam = u32(i + 4), depois = i + 8 + tam;
        if (tam < cabeca || depois > fim) break;
        if (quais.contains(id)) {
            qint64 k = i + 8 + cabeca;
            int nivel = 0;
            QStringList caminho;
            QString nome, tipo;
            auto texto = [&]() { const qsizetype z = d.indexOf('\0', k); const QByteArray t = z >= 0 && z < depois ? d.mid(k, z - k) : QByteArray(); k = z >= 0 ? z + 1 : depois; return t; };
            while (k < depois) {
                const quint8 tag = quint8(p[k++]);
                if (tag == 0x08 || tag == 0x0b) { if (--nivel < 0) break; if (!caminho.isEmpty()) caminho.removeLast(); continue; }
                QByteArray chave;
                if (versao == 0x29) { chave = tabela.value(u32(k)); k += 4; } else chave = texto();
                if (tag == 0x00) { ++nivel; caminho << QString::fromUtf8(chave).toLower(); }
                else if (tag == 0x01) {
                    const QByteArray v = texto();
                    if (caminho.size() == 2 && caminho[1] == "common") { if (chave == "name") nome = QString::fromUtf8(v); else if (chave == "type") tipo = QString::fromUtf8(v); }
                } else if (tag == 0x02 || tag == 0x03 || tag == 0x04 || tag == 0x06) k += 4;
                else if (tag == 0x07 || tag == 0x0a) k += 8;
                else break;    // tipo desconhecido: não arrisca
                if (!nome.isEmpty() && !tipo.isEmpty()) break;
            }
            r.insert(id, {nome, tipo});
        }
        i = depois;
    }
    return r;
}

bool ContaSteam::baixandoAlgo() const { return m_steam->baixandoAgora(); }
