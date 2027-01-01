#include "atalhos.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStandardPaths>

QStringList Atalhos::pastasPadrao()
{
    QStringList l = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    l << QDir::homePath() + "/.local/share/flatpak/exports/share/applications"
      << "/var/lib/flatpak/exports/share/applications" << "/usr/local/share/applications" << "/usr/share/applications";
    l.removeDuplicates();
    return l;
}

// Separa o campo Exec como manda a especificação: aspas duplas e "\" como escape.
static QStringList separarExec(const QString &exec)
{
    QStringList l;
    QString atual;
    bool aspas = false, tem = false;
    for (qsizetype i = 0; i < exec.size(); ++i) {
        const QChar c = exec[i];
        if (c == '\\' && i + 1 < exec.size()) { atual += exec[++i]; tem = true; }
        else if (c == '"') { aspas = !aspas; tem = true; }
        else if (c.isSpace() && !aspas) { if (tem) l << atual; atual.clear(); tem = false; }
        else { atual += c; tem = true; }
    }
    if (tem) l << atual;
    QStringList s;
    for (QString p : std::as_const(l)) {
        if (p.size() == 2 && p[0] == '%' && p[1] != '%') continue;  // %U, %f...
        if (p.startsWith("@@")) continue;                          // marcas do Flatpak
        s << p.replace("%%", "%");
    }
    return s;
}

// Desfaz os escapes de texto dos arquivos .desktop (espaço, quebra de linha, tabulação e barra).
static QString texto(QString v)
{
    return v.replace("\\s", " ").replace("\\n", " ").replace("\\t", " ").replace("\\\\", "\\").simplified();
}

Atalhos::Atalho Atalhos::ler(const QString &arquivo, const QString &idioma)
{
    QFile f(arquivo);
    if (!f.open(QIODevice::ReadOnly)) return {};
    Atalho a;
    a.id = QFileInfo(arquivo).completeBaseName();
    bool secao = false, removido = false;
    QString exec, tentar, so, menos, generico, comentario;
    QHash<QString, int> peso;  // Nome[pt_BR] vale mais que Nome[pt], que vale mais que Nome
    auto localizado = [&](const QString &chave, const QString &base, const QString &valor, QString &onde) {
        const int p = chave == base ? 1 : chave == base + '[' + idioma.section('_', 0, 0) + ']' ? 2 : chave == base + '[' + idioma + ']' ? 3 : 0;
        if (p > peso.value(base)) { peso[base] = p; onde = texto(valor); }
    };
    while (!f.atEnd()) {
        const QString linha = QString::fromUtf8(f.readLine()).trimmed();
        if (linha.startsWith('[')) { secao = linha == "[Desktop Entry]"; continue; }
        if (!secao || linha.startsWith('#')) continue;
        const QString chave = linha.section('=', 0, 0).trimmed(), valor = linha.section('=', 1).trimmed();
        if (chave == "Exec") exec = valor;
        else if (chave == "TryExec") tentar = valor;
        else if (chave == "Icon") a.icone = valor;
        else if (chave == "Categories") a.categorias = valor;
        else if (chave == "StartupWMClass") a.janela = valor;
        else if (chave == "Terminal") a.terminal = valor == "true";
        else if (chave == "Hidden") removido = valor == "true";
        else if (chave == "NoDisplay") a.escondido = valor == "true";
        else if (chave == "Type") removido |= valor != "Application";
        else if (chave == "OnlyShowIn") so = valor;
        else if (chave == "NotShowIn") menos = valor;
        else if (chave.startsWith("Name")) localizado(chave, "Name", valor, a.nome);
        else if (chave.startsWith("GenericName")) localizado(chave, "GenericName", valor, generico);
        else if (chave.startsWith("Comment")) localizado(chave, "Comment", valor, comentario);
    }
    if (removido) return {};
    // O modo desktop é o KDE: itens de outros ambientes não aparecem lá, nem aqui.
    if (!so.isEmpty() && !so.split(';').contains("KDE")) a.escondido = true;
    if (menos.split(';').contains("KDE")) a.escondido = true;
    a.descricao = generico.isEmpty() ? comentario : generico;
    a.comando = separarExec(exec);
    if (a.comando.isEmpty()) return {};
    auto existe = [](const QString &p) { return p.startsWith('/') ? QFileInfo(p).isExecutable() : !QStandardPaths::findExecutable(p).isEmpty(); };
    const QString prog = a.comando.first();
    // O atalho pode ter sobrado de um programa já removido.
    if ((prog != "env" && !existe(prog)) || (!tentar.isEmpty() && !existe(tentar))) return {};
    return a;
}

QList<Atalhos::Atalho> Atalhos::todos(const QStringList &pastas, const QString &idioma)
{
    QSet<QString> vistos;
    QList<Atalho> l;
    for (const QString &p : pastas) {
        QDirIterator it(p, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString arq = it.next();
            // Pela especificação, "kde/x.desktop" tem o id "kde-x", e a primeira pasta vence.
            const QString id = QDir(p).relativeFilePath(arq).replace('/', '-').chopped(8);
            if (vistos.contains(id)) continue;
            vistos.insert(id);
            Atalho a = ler(arq, idioma);
            if (!a.valido() || a.escondido || a.nome.isEmpty()) continue;
            a.id = id;
            l.append(a);
        }
    }
    return l;
}

Atalhos::Atalho Atalhos::achar(const QStringList &ids, const QStringList &programas, const QStringList &pastas)
{
    for (const QString &p : pastas)
        for (const QString &id : ids)
            if (const Atalho a = ler(p + '/' + id + ".desktop"); a.valido()) return a;
    for (const QString &b : programas) {
        const QString c = QStandardPaths::findExecutable(b);
        if (!c.isEmpty()) { Atalho a; a.comando = QStringList{c}; a.icone = b; a.id = b; return a; }
    }
    return {};
}
