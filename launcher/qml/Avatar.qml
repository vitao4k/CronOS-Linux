import QtQuick
import CronOS.Nucleo

// Foto ou inicial de quem usa o PC.
Rectangle {
    id: raiz
    property int tamanho: 48
    width: tamanho; height: tamanho; radius: tamanho / 2
    color: Tema.perfil
    border { width: 2; color: Tema.borda }
    Text {
        anchors.centerIn: parent
        visible: foto.status !== Image.Ready
        text: Sistema.usuario.charAt(0).toLocaleUpperCase(); textFormat: Text.PlainText
        color: Tema.textoSobre(Tema.perfil)
        font { family: Tema.fonte; pixelSize: raiz.tamanho * 0.5; weight: Font.Bold }
    }
    Image {
        id: foto
        anchors { fill: parent; margins: 2 }
        // A foto já vem recortada em círculo.
        source: { Sistema.revisaoFoto; const f = Tema.semFoto ? "" : Sistema.foto(); return f ? "image://arte/foto/" + Sistema.revisaoFoto + "/" + encodeURIComponent(f) : "" }
        sourceSize: Tema.nitido(width, height)
        asynchronous: true
    }
}
