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
    readonly property real contentArea: Math.min(1200, availableWidth - 2 * gutter)
    readonly property real boardSize: wide
        ? Math.min(contentArea - (shortLandscape ? 236 : 290),
                   shortLandscape ? Math.max(228, height - 112) : Math.max(420, height - 160), 740)
        : Math.min(contentArea, height < 520 ? 420 : 620)

    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component PlayerStrip: Rectangle {
        id: bar
        required property bool black
        required property bool opponent
        readonly property bool myTurn: page.game.blackTurn === black && !page.game.finished
        implicitHeight: page.shortLandscape ? 40 : 48
        radius: 10
        color: myTurn ? page.colors.raised : page.colors.panel
        border.color: myTurn ? "#627f68" : page.colors.rule
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 8

            Image {
                Layout.preferredWidth: 27
                Layout.preferredHeight: 27
                source: "qrc:/assets/pieces/staunton/" + (bar.black ? "bk.png" : "wk.png")
                fillMode: Image.PreserveAspectFit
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
                    Image {
                        required property string modelData
                        width: 14
                        height: 14
                        source: modelData
                        fillMode: Image.PreserveAspectFit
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
        width: page.wide ? page.contentArea : page.boardSize
        x: (page.availableWidth - width) / 2
        columns: page.wide ? 2 : 1
        columnSpacing: 20
        rowSpacing: 12

        Item { Layout.columnSpan: match.columns; Layout.preferredHeight: 4 }

        ColumnLayout {
            Layout.alignment: Qt.AlignTop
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
                objectName: "matchBoard"
                Layout.preferredWidth: page.boardSize
                Layout.preferredHeight: page.boardSize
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
            Layout.preferredWidth: page.shortLandscape ? 216 : 270
            Layout.preferredHeight: page.wide ? page.boardSize + (page.shortLandscape ? 94 : 110)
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
