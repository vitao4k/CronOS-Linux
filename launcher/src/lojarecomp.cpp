#include "lojarecomp.h"
#include "recomp.h"
#include "rede.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

LojaRecomp::LojaRecomp(Rede *rede, Recomp *recomp, const QProcessEnvironment &ambiente, const QString &dados, QObject *pai)
    : Loja("recomp", "RecompLauncher", {}, rede, ambiente, dados, pai), m_recomp(recomp)
{
    m_recomp->definirCatalogo(m_dados + "/lojas/recomp-catalogo.json", m_dados + "/lojas/recomp-paginas.json");
    carregarLista();
    marcar();
    connect(recomp, &Recomp::mudou, this, &LojaRecomp::marcar);
}

bool LojaRecomp::conectada() const { return m_recomp->instalado(); }

QList<JogoLoja> LojaRecomp::lerCatalogo(const QByteArray &json, QHash<QString, QString> *sobre)
{
    static const QRegularExpression valido("^[A-Za-z0-9][A-Za-z0-9-]{0,79}$");
    const QJsonArray apps = Recomp::jogosDoCatalogo(json);
    QHash<QString, int> iguais;      // o mesmo jogo pode ter mais de um projeto
    auto nome = [](const QJsonValue &v) { const QString g = v["game"].toString().simplified(); return g.isEmpty() || g.startsWith("Multi Game", Qt::CaseInsensitive) ? v["name"].toString().simplified() : g; };
    for (const QJsonValue &v : apps) if (!v["soon"].toBool()) ++iguais[nome(v).toCaseFolded()];
    QList<JogoLoja> l;
    for (const QJsonValue &v : apps) {
        JogoLoja j;
        j.id = v["id"].toString();
        if (v["soon"].toBool() || !valido.match(j.id).hasMatch() || nome(v).isEmpty()) continue;
        auto tem = [&](const char *so) { return v["systems"].toArray().contains(QJsonValue(QLatin1String(so))) || v["assets"][QLatin1String(so)].isObject() || v["assets"][QLatin1String(so)].isString(); };
        j.nativo = tem("linux");
        if (!j.nativo && !tem("windows")) continue;
        const QString projeto = v["name"].toString().simplified();
        j.titulo = iguais[nome(v).toCaseFolded()] > 1 && projeto != nome(v) ? nome(v) + " (" + projeto + ')' : nome(v);
        j.plataforma = j.nativo ? "linux" : "windows";
        j.versao = v["version"].toString();
        auto arte = [&](const QString &c) {
            QString u = v[c].toString();
            if (u.isEmpty()) u = v["project_" + c].toString();
            return u.startsWith('/') ? "https://recomplauncher.com" + u : u.startsWith("https://") ? u : QString();
        };
        j.capa = arte("cover").isEmpty() ? arte("grid") : arte("cover");
        j.heroi = arte("hero");
        if (sobre) {
            QStringList t{projeto};
            if (const QString s = v["size"].toString(); !s.isEmpty()) t << s;
            (*sobre)[j.id] = t.join("  •  ");
        }
        l << j;
    }
    return l;
}

void LojaRecomp::atualizar()
{
    if (!conectada() || ocupada()) return;
    // O que o RecompLauncher já baixou serve, se for recente. Senão, pede ao mesmo endereço que ele usa, no máximo duas vezes por dia.
    const QString deles = m_recomp->pasta() + "/cache/pc-catalog.json", nosso = m_dados + "/lojas/recomp-catalogo.json";
    auto idade = [](const QString &a) { const QFileInfo f(a); return f.size() > 100 ? f.lastModified().secsTo(QDateTime::currentDateTime()) : qint64(1) << 40; };
    const QString melhor = idade(deles) <= idade(nosso) ? deles : nosso;
    auto doDisco = [this, melhor] { QFile f(melhor); if (f.open(QIODevice::ReadOnly) && f.size() < 64 << 20) receber(f.readAll()); };
    if (idade(melhor) < 12 * 3600) { doDisco(); return; }
    ocupar(1);
    m_rede->obter(QUrl("https://recomplauncher.com/pc-catalog.json"), this, [this, nosso, doDisco](const Rede::Resposta &r) {
        ocupar(-1);
        if (!r.ok() || !r.json()["apps"].isArray()) {
            doDisco();
            if (m_jogos.isEmpty()) definirErro(tr("O catálogo não respondeu. Confira a internet."));
            return;
        }
        QSaveFile f(nosso);
        if (f.open(QIODevice::WriteOnly)) { f.write(r.corpo); f.commit(); }
        m_recomp->atualizar();
        receber(r.corpo);
    });
}

void LojaRecomp::receber(const QByteArray &json)
{
    const QList<JogoLoja> l = lerCatalogo(json, &m_sobre);
    if (l.isEmpty()) return;
    m_jogos.clear();
    for (const JogoLoja &j : l) m_jogos.insert(j.id, j);
    m_erro.clear();
    marcar();
    gravarLista();
    lerPaginas();
}

// Jogos instalados que não estão em nenhuma lista: lê o nome e a capa na página de cada um, uma vez por dia no máximo.
void LojaRecomp::lerPaginas()
{
    const QString arquivo = m_dados + "/lojas/recomp-paginas.json";
    static const QRegularExpression valido("^[A-Za-z0-9][A-Za-z0-9-]{0,79}$");
    for (const QString &id : m_recomp->semFicha()) {
        if (!valido.match(id).hasMatch() || m_pedidas.contains(id)) continue;
        m_pedidas.insert(id);
        m_rede->obter(QUrl("https://recomplauncher.com/game/" + id), this, [this, id, arquivo](const Rede::Resposta &r) {
            const Recomp::Ficha f = r.ok() ? Recomp::lerPagina(QString::fromUtf8(r.corpo), id) : Recomp::Ficha();
            if (!r.ok()) m_pedidas.remove(id);      // sem internet agora: tenta na próxima atualização
            if (f.jogo.isEmpty()) return;
            QFile a(arquivo);
            QJsonArray l = a.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(a.readAll()).array() : QJsonArray();
            a.close();
            l.append(QJsonObject{{"id", id}, {"name", f.projeto}, {"game", f.jogo}, {"cover", f.capa}, {"hero", f.heroi}});
            QSaveFile s(arquivo);
            if (s.open(QIODevice::WriteOnly)) { s.write(QJsonDocument(l).toJson()); s.commit(); }
            m_recomp->atualizar();
        });
    }
}

void LojaRecomp::marcar()
{
    m_usuario = m_recomp->usuario();
    QSet<QString> tem;
    for (const Item &i : m_recomp->itens()) {
        const QString id = i.id.mid(7);
        tem.insert(id);
        if (!m_jogos.contains(id)) {       // saiu do catálogo, ou foi adicionado à mão
            JogoLoja j;
            j.id = id;
            j.titulo = i.nome;
            j.capa = i.capa;
            j.heroi = i.heroi;
            j.nativo = true;
            m_jogos.insert(id, j);
        }
    }
    QSet<QString> novas;
    for (const Item &i : m_recomp->itens()) if (i.atualizar) novas.insert(i.id.mid(7));
    for (JogoLoja &j : m_jogos) { j.instalado = tem.contains(j.id); j.pendente = novas.contains(j.id); }
    const bool primeira = std::exchange(m_primeira, false);
    if (!primeira) lerPaginas();
    if (!primeira)
        for (const QString &id : tem - m_tinha) emit aviso(tr("%1 está pronto para jogar.").arg(m_jogos[id].titulo));
    m_tinha = tem;
    alterado();
}
