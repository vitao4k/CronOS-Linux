#include "vdf.h"
#include <QFile>
#include <functional>

namespace {
struct Leitor {
    const QByteArray &t;
    qsizetype i = 0;

    // Devolve '{', '}', '"' (texto em valor) ou 0 no fim.
    char proximo(QByteArray &valor)
    {
        while (i < t.size()) {
            const char c = t[i];
            if (c == '/' && i + 1 < t.size() && t[i + 1] == '/') {
                while (i < t.size() && t[i] != '\n') ++i;
            } else if (c == '[') {  // condição de plataforma, ex.: [$WIN32]
                while (i < t.size() && t[i] != ']' && t[i] != '\n') ++i;
                ++i;
            } else if (c == '{' || c == '}') {
                ++i;
                return c;
            } else if (c == '"') {
                valor.clear();
                for (++i; i < t.size() && t[i] != '"'; ++i) {
                    if (t[i] == '\\' && i + 1 < t.size()) {
                        ++i;
                        valor += t[i] == 'n' ? '\n' : t[i] == 't' ? '\t' : t[i];
                    } else {
                        valor += t[i];
                    }
                }
                ++i;
                return '"';
            } else if (uchar(c) <= ' ') {
                ++i;
            } else {  // texto sem aspas
                valor.clear();
                while (i < t.size() && uchar(t[i]) > ' ' && t[i] != '{' && t[i] != '}' && t[i] != '"') valor += t[i++];
                return '"';
            }
        }
        return 0;
    }

    QVariantMap bloco(int nivel)
    {
        QVariantMap m;
        QByteArray chave, valor;
        while (true) {
            const char c = proximo(chave);
            if (c == 0 || c == '}') return m;
            if (c != '"') continue;
            const char d = proximo(valor);
            const QString k = QString::fromUtf8(chave).toLower();
            if (d == '{') {
                if (nivel > 64) return m;  // arquivo quebrado
                m.insert(k, bloco(nivel + 1));
            } else if (d == '"') {
                m.insert(k, QString::fromUtf8(valor));
            } else {
                return m;
            }
        }
    }
};
}

QVariantMap Vdf::analisar(const QByteArray &texto)
{
    Leitor l{texto};
    return l.bloco(0);
}

QVariantMap Vdf::ler(const QString &arquivo)
{
    QFile f(arquivo);
    return f.open(QIODevice::ReadOnly) ? analisar(f.readAll()) : QVariantMap();
}

QByteArray Vdf::definir(const QByteArray &texto, const QStringList &caminho, const QString &valor)
{
    if (caminho.size() < 2) return {};
    auto entre = [](const QString &t) { return '"' + QString(t).replace('\\', "\\\\").replace('"', "\\\"").toUtf8() + '"'; };
    Leitor l{texto};
    QByteArray chave, v;
    qsizetype nivel = 0, fundo = 0;                 // fundo: quantos blocos do caminho já foram achados
    qsizetype onde = -1, fim = -1;                  // o que será trocado
    // Anda pelo texto. Só entra em contas o bloco que está exatamente no caminho.
    while (onde < 0) {
        const char c = l.proximo(chave);
        if (c == 0) return {};
        if (c == '}') {
            // Fechou o bloco mais fundo do caminho sem achar o resto: é aqui que entra.
            if (nivel == fundo && fundo > 0) { onde = fim = l.i - 1; break; }
            if (--nivel < 0) return {};
            continue;
        }
        if (c != '"') { ++nivel; continue; }
        const bool aqui = nivel == fundo && QString::fromUtf8(chave).compare(caminho[fundo], Qt::CaseInsensitive) == 0;
        // Onde o valor começa: pula espaços e comentários.
        qsizetype i = l.i;
        const char d = l.proximo(v);
        if (d == 0 || d == '}') return {};
        if (d == '{') { ++nivel; if (aqui && fundo < caminho.size() - 1) ++fundo; continue; }
        if (!aqui || fundo != caminho.size() - 1) continue;
        while (i < l.i && texto[i] != '"') ++i;     // o valor, com as aspas
        if (i >= l.i) return {};
        onde = i;
        fim = l.i;
        QByteArray novo = texto.left(onde) + entre(valor) + texto.mid(fim);
        QVariantMap a = analisar(novo);
        for (const QString &p : caminho.mid(0, caminho.size() - 1)) a = a[p.toLower()].toMap();
        return a[caminho.last().toLower()].toString() == valor ? novo : QByteArray();
    }
    // Acrescenta antes da chave que fecha o bloco, no jeito que a Steam escreve.
    qsizetype linha = onde;
    while (linha > 0 && (texto[linha - 1] == '\t' || texto[linha - 1] == ' ')) --linha;
    const bool propria = linha == 0 || texto[linha - 1] == '\n';
    if (!propria) linha = onde;
    QByteArray bloco = propria ? QByteArray() : QByteArray("\n");
    const auto tabs = [](qsizetype n) { return QByteArray(n, '\t'); };
    for (qsizetype n = fundo; n < caminho.size() - 1; ++n) bloco += tabs(n) + entre(caminho[n]) + '\n' + tabs(n) + "{\n";
    bloco += tabs(caminho.size() - 1) + entre(caminho.last()) + "\t\t" + entre(valor) + '\n';
    for (qsizetype n = caminho.size() - 2; n >= fundo; --n) bloco += tabs(n) + "}\n";
    if (!propria) bloco += tabs(fundo - 1);
    const QByteArray novo = texto.left(linha) + bloco + texto.mid(linha);
    // Confere: tirando o que foi acrescentado, tudo continua igual.
    std::function<QVariantMap(QVariantMap, int, bool *)> tirar = [&](QVariantMap m, int n, bool *achou) {
        const QString k = caminho[n].toLower();
        if (n == caminho.size() - 1) { *achou = m.take(k).toString() == valor; return m; }
        QVariantMap dentro = tirar(m[k].toMap(), n + 1, achou);
        if (n >= fundo && dentro.isEmpty()) m.remove(k); else m[k] = dentro;
        return m;
    };
    bool achou = false;
    return tirar(analisar(novo), 0, &achou) == analisar(texto) && achou ? novo : QByteArray();
}
