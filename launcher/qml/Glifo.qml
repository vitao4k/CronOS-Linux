import QtQuick

Image {
    property string nome
    property color cor: Tema.texto
    property int tamanho: 28
    width: tamanho; height: tamanho
    sourceSize: Tema.nitido(tamanho, tamanho)
    source: nome ? "image://glifo/" + nome + "/" + Tema.hex(cor) : ""
}
