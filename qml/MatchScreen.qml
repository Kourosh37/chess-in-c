import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var game
    required property var colors
    required property int gutter
    signal playAgain()
    readonly property bool shortLandscape: width >= 620 && height < 490
    readonly property bool wide: width >= 800 || shortLandscape
    readonly property int columnGap: 16
    readonly property real contentArea: Math.max(0, availableWidth - 2 * gutter)
    readonly property int stripHeight: shortLandscape ? 34 : wide ? 38 : 48
    readonly property real detailsWidth: Math.max(182, Math.min(256, Math.round(contentArea * 0.22)))
    readonly property real boardSize: Math.floor(wide
        ? Math.min(contentArea - detailsWidth - columnGap,
                   Math.max(224, height - 2 * stripHeight - 34))
        : Math.min(contentArea, height < 520 ? 420 : 740))

    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component PlayerStrip: Rectangle {
        id: bar
        required property bool black
        required property bool opponent
        readonly property bool myTurn: page.game.blackTurn === black && !page.game.finished
        implicitHeight: page.stripHeight
        radius: 10
        color: myTurn ? page.colors.raised : page.colors.panel
        border.color: myTurn ? "#627f68" : page.colors.rule
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 8

            PieceImage {
                Layout.preferredWidth: 27
                Layout.preferredHeight: 27
                pieceSet: page.game.settings.pieceSet
                piece: bar.black ? "bk" : "wk"
            }
            Label {
                text: page.game.local ? (bar.black ? qsTr("Black") : qsTr("White"))
                    : bar.opponent ? qsTr("Computer") : qsTr("You")
                font.weight: Font.DemiBold
            }
            Flow {
                Layout.fillWidth: true
                Layout.preferredHeight: 27
                clip: true
                Repeater {
                    model: bar.black ? page.game.blackCaptures : page.game.whiteCaptures
                    PieceImage {
                        objectName: "capturedPiece"
                        required property string modelData
                        width: 14
                        height: 14
                        pieceSet: page.game.settings.pieceSet
                        piece: modelData
                    }
                }
            }
            Label {
                visible: page.game.clock.length > 0
                text: page.game.blackTurn === bar.black ? page.game.clock : "—"
                color: bar.myTurn ? page.colors.accent : page.colors.muted
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }
        }
    }

    GridLayout {
        id: match
        width: page.boardSize + (page.wide ? page.columnGap + page.detailsWidth : 0)
        x: (page.availableWidth - width) / 2
        columns: page.wide ? 2 : 1
        columnSpacing: page.columnGap
        rowSpacing: 8

        Item { Layout.columnSpan: match.columns; Layout.preferredHeight: 4 }

        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.minimumWidth: page.boardSize
            Layout.preferredWidth: page.boardSize
            Layout.maximumWidth: page.boardSize
            spacing: 7

            Label {
                Layout.fillWidth: true
                visible: !page.wide
                text: page.game.status
                color: page.colors.accent
                font.pixelSize: 17
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }
            PlayerStrip { Layout.fillWidth: true; black: !page.game.flipped; opponent: true }
            ChessBoard {
                pieceSet: page.game.settings.pieceSet
                objectName: "matchBoard"
                Layout.preferredWidth: page.boardSize
                Layout.minimumHeight: page.boardSize
                Layout.preferredHeight: page.boardSize
                Layout.maximumHeight: page.boardSize
                paletteColors: page.colors
                cells: page.game.squares
                lastMove: page.game.lastMove
                playable: !page.game.thinking && !page.game.finished && !page.game.promotionPending
                onSquareChosen: function(square) { page.game.selectSquare(square) }
            }
            PlayerStrip { Layout.fillWidth: true; black: page.game.flipped; opponent: false }
        }

        Rectangle {
            objectName: "matchDetails"
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.preferredWidth: page.wide ? page.detailsWidth : page.boardSize
            Layout.maximumWidth: Layout.preferredWidth
            Layout.preferredHeight: page.wide ? page.boardSize + 2 * page.stripHeight + 14
                : page.game.finished ? 290 : 220
            radius: 15
            color: page.colors.panel
            border.color: page.colors.rule

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Label {
                    visible: page.wide
                    Layout.fillWidth: true
                    text: page.game.status
                    color: page.colors.accent
                    wrapMode: Text.WordWrap
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                }
                RowLayout {
                    visible: !page.game.local
                    Layout.fillWidth: true
                    spacing: 6
                    ActionButton {
                        objectName: "undoButton"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        enabled: page.game.canUndo
                        text: qsTr("Undo")
                        onClicked: page.game.undo()
                    }
                    ActionButton {
                        objectName: "redoButton"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        enabled: page.game.canRedo
                        text: qsTr("Redo")
                        onClicked: page.game.redo()
                    }
                }
                ActionButton {
                    objectName: "claimDrawButton"
                    visible: page.game.canClaimDraw
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    text: qsTr("Claim draw")
                    onClicked: page.game.claimDraw()
                }
                Label {
                    text: qsTr("Move history")
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                Label {
                    visible: page.game.history.length === 0
                    Layout.fillWidth: true
                    text: qsTr("Moves appear here as you play.")
                    color: page.colors.muted
                    wrapMode: Text.WordWrap
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: page.game.history
                    onCountChanged: positionViewAtEnd()
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        id: entry
                        required property int index
                        required property string modelData
                        width: ListView.view.width
                        height: 34
                        radius: 6
                        color: index % 2 === 0 ? page.colors.raised : "transparent"
                        Label {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 14
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            text: (entry.index + 1) + "   " + entry.modelData
                        }
                    }
                }
                ActionButton {
                    visible: page.game.finished
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    primary: true
                    text: qsTr("New game")
                    onClicked: page.playAgain()
                }
            }
        }

        Item { Layout.columnSpan: match.columns; Layout.preferredHeight: 12 }
    }
}
