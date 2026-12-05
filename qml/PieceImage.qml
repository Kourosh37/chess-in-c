import QtQuick

Image {
    required property int pieceSet
    required property string piece
    readonly property string directory: ["staunton", "studio", "medallion", "legacy"][pieceSet]
    source: piece.length ? "qrc:/assets/pieces/" + directory + "/" + piece + ".png" : ""
    fillMode: Image.PreserveAspectFit
    mipmap: true
}
