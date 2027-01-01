// Roda uma vez para cada usuário, quando o Plasma abre: põe o papel de parede do CronOS, se a pessoa ainda não escolheu outro.
var lista = desktops();
for (var i = 0; i < lista.length; i++) {
    var d = lista[i];
    if (d.wallpaperPlugin !== "org.kde.image") continue;
    d.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
    var atual = String(d.readConfig("Image", ""));
    if (atual === "" || /\/wallpapers\/Next(\/|$)/.test(atual)) d.writeConfig("Image", "file:///usr/share/wallpapers/CronOS/");
}
