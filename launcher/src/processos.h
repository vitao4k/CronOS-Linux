#pragma once
#include <QHash>
#include <QList>
#include <QString>

// Leitura de /proc. É assim que o launcher sabe quais processos pertencem a um jogo,
// mesmo quando o jogo abre outros programas ou se solta do processo que o iniciou.
namespace Processos {
using Pid = qint64;

// Processos do usuário que têm VARIAVEL=valor no ambiente (a marca é herdada pelos filhos).
QList<Pid> comMarca(const QByteArray &variavel, const QByteArray &valor);
// Uma leitura só para várias marcas: valor -> processos.
QHash<QByteArray, QList<Pid>> porMarca(const QByteArray &variavel);
// O processo e todos os seus descendentes.
QList<Pid> arvore(Pid raiz);
// "reaper SteamLaunch AppId=N": é como a Steam embrulha cada jogo. 0 = não está aberto.
Pid jogoSteam(quint32 appid);
// Todos os jogos que a Steam tem abertos agora.
QList<quint32> jogosSteam();
QByteArray nome(Pid pid);
bool rodando(const QByteArray &nome);     // algum programa do usuário com este nome
bool vivo(Pid pid);  // zumbis não contam
void sinal(const QList<Pid> &pids, int sinal);

// Para os testes.
void definirProc(const QString &pasta);
}
