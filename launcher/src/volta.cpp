#include "volta.h"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace Volta {
static QByteArray ler(const QString &arq)
{
    QFile f(arq);
    return f.size() < 64 << 20 && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool gravar(const QString &arq, const QByteArray &t)
{
    QSaveFile f(arq);
    return f.open(QIODevice::WriteOnly) && f.write(t) == t.size() && f.commit();
}

static bool igual(const QByteArray &valor, double nosso) { bool ok; const double v = valor.trimmed().toDouble(&ok); return ok && std::abs(v - nosso) < 0.01; }

QByteArray unreal(const QByteArray &agora, const QByteArray &original, const QVariantMap &aplicado)
{
    const double nivel = aplicado["nivel"].toDouble(), escala = aplicado["escala"].toDouble();
    const double texturas = aplicado.value("texturas", -1).toDouble() >= 0 ? aplicado["texturas"].toDouble() : std::max(2.0, nivel);
    const auto nosso = [&](const QByteArray &secao, const QByteArray &chave) -> double {
        if (chave == "frameratelimit") return 60;
        if (secao != "[scalabilitygroups]") return -1;
        static const QList<QByteArray> grupos{"sg.viewdistancequality", "sg.antialiasingquality", "sg.shadowquality", "sg.globalilluminationquality", "sg.reflectionquality", "sg.postprocessquality", "sg.effectsquality", "sg.foliagequality", "sg.shadingquality"};
        return chave == "sg.resolutionquality" ? escala : chave == "sg.texturequality" ? texturas : grupos.contains(chave) ? nivel : -1;
    };
    // Passa por cada "chave=valor", dizendo em que seção está.
    const auto percorrer = [](QList<QByteArray> &linhas, const auto &f) {
        QByteArray secao;
        for (qsizetype i = 0; i < linhas.size(); ++i) {
            const QByteArray l = linhas[i].trimmed();
            const qsizetype s = l.indexOf('=');
            if (l.startsWith('[')) secao = l.toLower();
            else if (s > 0 && !f(secao, l.left(s).trimmed().toLower(), l.mid(s + 1), linhas[i])) linhas.removeAt(i--);
        }
    };
    QHash<QByteArray, QByteArray> antes;
    QList<QByteArray> velhas = original.split('\n'), linhas = agora.split('\n');
    percorrer(velhas, [&](const QByteArray &s, const QByteArray &c, const QByteArray &v, QByteArray &) { antes[s + c] = v; return true; });
    percorrer(linhas, [&](const QByteArray &s, const QByteArray &c, const QByteArray &v, QByteArray &linha) {
        const double n = nosso(s, c);
        if (n < 0 || !igual(v, n)) return true;
        if (!antes.contains(s + c)) return false;
        linha = linha.left(linha.indexOf('=') + 1) + antes[s + c] + (linha.endsWith('\r') ? "\r" : "");
        return true;
    });
    return linhas.join('\n');
}

QByteArray registro(const QByteArray &reg, const QByteArray &antes)
{
    if (antes.isEmpty()) return reg;
    const qsizetype i = reg.indexOf(antes.left(antes.indexOf(']') + 1));
    if (i < 0) return reg;
    const qsizetype f = reg.indexOf("\n[", i), fim = f < 0 ? reg.size() : f;
    QList<QByteArray> linhas = reg.mid(i, fim - i).split('\n');
    const QList<QByteArray> velhas = antes.split('\n');
    for (QByteArray &l : linhas)
        for (const auto &[nome, nosso] : {std::pair{"RTReflections", '0'}, {"RTShadows", '0'}, {"RTAO", '0'}, {"VSync", '1'}, {"EnableVSync", '1'}}) {
            const QByteArray chave = '"' + QByteArray(nome) + "\"=";
            if (l.trimmed() != chave + "dword:0000000" + nosso) continue;
            for (const QByteArray &v : velhas) if (v.startsWith(chave)) l = v.trimmed() + (l.endsWith('\r') ? "\r" : "");
        }
    return reg.left(i) + linhas.join('\n') + reg.mid(fim);
}

bool desfazer(const QString &dados, const std::function<LocalDoJogo(const QString &)> &local)
{
    const QString lista = dados + "/recomendadas.json";
    if (!QFile::exists(lista)) return true;
    QJsonObject feitos = QJsonDocument::fromJson(ler(lista)).object();
    for (const QString &id : feitos.keys()) {
        const QVariantMap f = feitos[id].toObject().toVariantMap();
        bool ok = true;
        if (const QByteArray velha = f["graficosAntes"].toString().toUtf8(); !velha.isEmpty()) {
            // Jogo desinstalado: sem pasta, não há o que desfazer.
            const LocalDoJogo l = local(id);
            for (const char *p : {"/pfx/user.reg", "/user.reg"}) {
                const QString arq = l.windows + p;
                if (l.windows.isEmpty() || !QFile::exists(arq)) continue;
                const QByteArray t = ler(arq), novo = registro(t, velha);
                if (novo != t) ok = gravar(arq, novo);
                break;
            }
        }
        const QString arq = f["arquivo"].toString(), copia = arq + ".antes-do-cronos";
        if (!arq.isEmpty() && QFile::exists(arq) && (QFile::exists(copia) || f["criado"].toBool())) {
            const QByteArray t = ler(arq), novo = unreal(t, ler(copia), f);
            if (f["criado"].toBool() && f["conferir"].toBool()) ok = QFile::remove(arq) && ok;       // o jogo nunca abriu: o arquivo é só nosso
            else if (!t.isEmpty() && novo != t) ok = gravar(arq, novo) && ok;
        }
        if (!ok) continue;
        if (!arq.isEmpty()) QFile::remove(copia);
        feitos.remove(id);
    }
    if (feitos.isEmpty()) return QFile::remove(lista);
    gravar(lista, QJsonDocument(feitos).toJson());
    return false;
}

void limpar(const QString &dados, const QString &config)
{
    QFile::remove(config + "/bc250-force-vsync");
    QDir jogos(dados + "/steam/jogos");
    for (const QString &a : jogos.entryList(QDir::Files)) jogos.remove(a);
    QDir().rmdir(jogos.path());
}
}
