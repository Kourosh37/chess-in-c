import QtQuick
import QtQuick.Controls

Item {
    id: root
    required property var paletteColors
    required property var cells
    required property int pieceSet
    property bool playable: true
    property var lastMove: ({})
    property var review: ({})
    property string moveKey: ""
    property real moveProgress: 1

    onLastMoveChanged: {
        const key = lastMove.piece ? lastMove.from + ":" + lastMove.to + ":" + lastMove.piece : ""
        if (key === moveKey)
            return
        moveKey = key
        travel.stop()
        moveProgress = 1
        if (key)
            travel.start()
    }
    signal squareChosen(int square)

    property int lastFocusedTile: -1

    function restoreBoardFocus() {
        if (playable && visible && lastFocusedTile >= 0)
            tiles.itemAt(lastFocusedTile)?.forceActiveFocus()
    }

    Grid {
        id: grid
        anchors.fill: parent
        columns: 8

        Repeater {
            id: tiles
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
                onActiveFocusChanged: if (activeFocus) root.lastFocusedTile = index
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

                PieceImage {
                    objectName: "boardPiece"
                    anchors.centerIn: parent
                    width: parent.width * 0.85
                    height: width
                    pieceSet: root.pieceSet
                    piece: tile.cell ? tile.cell.piece : ""
                    opacity: travel.running && tile.index === root.lastMove.to ? 0 : 1
                }

                Rectangle {
                    visible: !!tile.cell && tile.cell.legal
                    anchors.centerIn: parent
                    width: tile.cell && tile.cell.piece ? parent.width * 0.88 : parent.width * 0.23
                    height: width
                    radius: width / 2
                    color: tile.cell && tile.cell.piece ? "transparent" : "#660a2320"
                    border.width: tile.cell && tile.cell.piece ? Math.max(2, parent.width * 0.055) : 0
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
                MoveBadge {
                    objectName: "boardMoveGrade"
                    visible: !!tile.cell && root.review.square === tile.cell.square
                    review: root.review
                    badgeSize: Math.round(Math.max(12, Math.min(23, tile.width * 0.42)))
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 2
                }
            }
        }
    }

    PieceImage {
        visible: travel.running
        readonly property real squareSize: root.width / 8
        readonly property int from: root.lastMove.from ?? 0
        readonly property int to: root.lastMove.to ?? 0
        width: squareSize * 0.85
        height: width
        x: ((from % 8) * (1 - root.moveProgress) + (to % 8) * root.moveProgress) * squareSize
            + (squareSize - width) / 2
        y: (Math.floor(from / 8) * (1 - root.moveProgress) + Math.floor(to / 8) * root.moveProgress) * squareSize
            + (squareSize - height) / 2
        pieceSet: root.pieceSet
        piece: root.lastMove.piece ?? ""
    }

    NumberAnimation {
        id: travel
        target: root
        property: "moveProgress"
        from: 0
        to: 1
        duration: 150
        easing.type: Easing.OutCubic
    }
}
