import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var game
    required property var colors
    required property int gutter
    signal playComputer()
    signal playLocal()
    readonly property bool wide: width >= 820
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        width: Math.min(1160, page.availableWidth - 2 * page.gutter)
        x: (page.availableWidth - width) / 2
        spacing: 18

        Item { Layout.preferredHeight: page.wide ? 26 : 8 }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: hero.implicitHeight + (page.wide ? 80 : 40)
            radius: 22
            border.color: page.colors.rule
            gradient: Gradient {
                GradientStop { position: 0; color: "#243834" }
                GradientStop { position: 1; color: "#182726" }
            }

            GridLayout {
                id: hero
                anchors.fill: parent
                anchors.margins: page.wide ? 40 : 20
                columns: page.wide ? 2 : 1
                columnSpacing: 30
                rowSpacing: 24

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Play chess")
                        font.pixelSize: page.wide ? 64 : 42
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                        color: page.colors.text
                    }
                    Label {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 390
                        text: qsTr("Challenge the computer or share the board with a friend.")
                        font.pixelSize: page.wide ? 20 : 16
                        lineHeight: 1.2
                        wrapMode: Text.WordWrap
                        color: page.colors.muted
                    }
                    Item { Layout.preferredHeight: 2 }
                    ActionButton {
                        objectName: "computerButton"
                        Layout.fillWidth: true
                        Layout.maximumWidth: page.wide ? 300 : 5000
                        paletteColors: page.colors
                        primary: true
                        text: qsTr("Play computer")
                        onClicked: page.playComputer()
                    }
                    ActionButton {
                        objectName: "localButton"
                        Layout.fillWidth: true
                        Layout.maximumWidth: page.wide ? 300 : 5000
                        paletteColors: page.colors
                        text: qsTr("Local two-player")
                        onClicked: page.playLocal()
                    }
                }

                Item {
                    visible: page.wide
                    Layout.preferredWidth: page.wide ? Math.min(410, page.width * 0.38) : 0
                    Layout.preferredHeight: width
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 5
                        anchors.topMargin: 13
                        radius: 12
                        color: "#111c1a"
                    }
                    Item {
                        anchors.fill: parent
                        anchors.margins: 12
                        rotation: -5
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -6
                            radius: 9
                            color: "#10211e"
                            border.color: "#587069"
                        }
                        ChessBoard {
                            pieceSet: page.game.settings.pieceSet
                            anchors.fill: parent
                            paletteColors: page.colors
                            playable: false
                            cells: page.game.squares
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: stats.implicitHeight + 32
            radius: 15
            color: page.colors.panel
            border.color: page.colors.rule
            GridLayout {
                id: stats
                anchors.fill: parent
                anchors.margins: 16
                columns: page.width < 500 ? 2 : 3
                columnSpacing: 14
                rowSpacing: 12
                ColumnLayout {
                    Layout.columnSpan: page.width < 500 ? 2 : 1
                    Layout.fillWidth: true
                    spacing: 3
                    Label {
                        Layout.fillWidth: true
                        text: page.game.playerName
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Label { text: qsTr("Computer matches"); color: page.colors.muted }
                }
                Repeater {
                    model: [{ "value": page.game.wins, "label": qsTr("Wins") },
                            { "value": page.game.losses, "label": qsTr("Losses") }]
                    ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 3
                        Label { text: parent.modelData.value; font.pixelSize: 24; color: page.colors.accent }
                        Label { text: parent.modelData.label; color: page.colors.muted }
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: page.game.settings.message
            color: "#ffb8a4"
            wrapMode: Text.WordWrap
        }
        Item { Layout.preferredHeight: 14 }
    }
}
