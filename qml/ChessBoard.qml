import QtQuick
import QtQuick.Controls

Item {
    id: root
    required property var paletteColors
    required property var cells
    property bool playable: true
    signal squareChosen(int square)

    Grid {
        id: grid
        anchors.fill: parent
        columns: 8

        Repeater {
            model: 64

            delegate: AbstractButton {
                id: tile
                objectName: "square" + (cell ? cell.square : "")
                required property int index
                readonly property var cell: root.cells[index]
                readonly property bool darkSquare: (Math.floor(index / 8) + index % 8) % 2 !== 0
                width: grid.width / 8
                height: width
                enabled: root.playable
                activeFocusOnTab: root.playable && index === 0
                hoverEnabled: root.playable
                Accessible.name: cell ? cell.label : ""
                Accessible.description: cell && cell.legal ? qsTr("Legal destination") : ""
                onClicked: if (cell) root.squareChosen(cell.square)

                Keys.onLeftPressed: if (index % 8) grid.children[index - 1].forceActiveFocus()
                Keys.onRightPressed: if (index % 8 < 7) grid.children[index + 1].forceActiveFocus()
                Keys.onUpPressed: if (index >= 8) grid.children[index - 8].forceActiveFocus()
                Keys.onDownPressed: if (index < 56) grid.children[index + 8].forceActiveFocus()
                Keys.onReturnPressed: if (cell) root.squareChosen(cell.square)

                background: Rectangle {
                    color: !tile.cell ? root.paletteColors.light
                        : tile.cell.check ? "#c87873"
                        : tile.cell.selected ? root.paletteColors.selection
                        : tile.cell.last ? (tile.darkSquare ? root.paletteColors.lastDark : root.paletteColors.lastLight)
                        : tile.darkSquare ? root.paletteColors.dark : root.paletteColors.light
                    border.width: tile.visualFocus ? 3 : tile.hovered ? 1 : 0
                    border.color: root.paletteColors.ink
                }

                Image {
                    anchors.centerIn: parent
                    width: parent.width * 0.85
                    height: width
                    fillMode: Image.PreserveAspectFit
                    source: tile.cell ? tile.cell.source : ""
                    mipmap: true
                }

                Rectangle {
                    visible: !!tile.cell && tile.cell.legal
                    anchors.centerIn: parent
                    width: tile.cell && tile.cell.source ? parent.width * 0.88 : parent.width * 0.23
                    height: width
                    radius: width / 2
                    color: tile.cell && tile.cell.source ? "transparent" : "#660a2320"
                    border.width: tile.cell && tile.cell.source ? Math.max(2, parent.width * 0.055) : 0
                    border.color: "#660a2320"
                }

                Text {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: Math.max(2, parent.width * 0.08)
                    text: tile.cell ? tile.cell.rank : ""
                    color: tile.darkSquare ? root.paletteColors.light : root.paletteColors.ink
                    font.pixelSize: Math.max(9, Math.min(13, parent.width * 0.22))
                    font.bold: true
                }
                Text {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Math.max(2, parent.width * 0.08)
                    text: tile.cell ? tile.cell.file : ""
                    color: tile.darkSquare ? root.paletteColors.light : root.paletteColors.ink
                    font.pixelSize: Math.max(9, Math.min(13, parent.width * 0.22))
                    font.bold: true
                }
            }
        }
    }
}
