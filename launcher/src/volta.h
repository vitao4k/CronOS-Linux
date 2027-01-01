#pragma once
#include <QString>
#include <QVariantMap>
#include <functional>

// Onde um jogo está neste PC. "windows" é a pasta com o drive_c.
struct LocalDoJogo { QString nome, pasta, windows; quint32 appid = 0; bool nativo = false; };

// Até a 0.11, o launcher aplicava "configurações recomendadas" e V-Sync forçado nos jogos. A partir da 1.0.2 isso não existe mais,
// e aqui os jogos voltam ao que eram. Só volta o que ainda está com o valor que o launcher escreveu: o que a pessoa mudou depois,
// no menu do jogo, fica como ela deixou.
namespace Volta {
// Texto do GameUserSettings.ini (Unreal). "original" vazio = o arquivo não existia: as nossas linhas saem e o jogo usa o padrão dele.
QByteArray unreal(const QByteArray &agora, const QByteArray &original, const QVariantMap &aplicado);
// user.reg do jogo, com a parte dos gráficos guardada antes de mexer.
QByteArray registro(const QByteArray &agora, const QByteArray &graficosAntes);
// Desfaz tudo o que está em recomendadas.json. false = sobrou algo, e fica para a próxima vez.
bool desfazer(const QString &dados, const std::function<LocalDoJogo(const QString &id)> &local);
// O arquivo do V-Sync e as linhas de cada jogo da Steam.
void limpar(const QString &dados, const QString &config);
}
