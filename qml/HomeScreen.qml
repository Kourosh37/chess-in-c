import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var game
    required property var colors
    required property int gutter
    signal openLan(bool resume)
    signal playComputer(bool practice)
    signal playLocal()
    signal openStudy(string section)
    readonly property bool wide: width >= 820
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component ComputerModeButton: ActionButton {
        id: mode
        required property string detail
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        implicitHeight: Math.max(70, contentItem.implicitHeight + 20)
        leftPadding: 10
        rightPadding: 10
        topPadding: 10
        bottomPadding: 10
        Accessible.description: detail
        contentItem: Column {
            spacing: 4
            Label {
                width: parent.width
                text: mode.text
                font: mode.font
                color: mode.primary ? page.colors.ink : page.colors.text
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
            Label {
                width: parent.width
                text: mode.detail
                font.pixelSize: 13
                color: mode.primary ? page.colors.ink : page.colors.muted
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }
    }

    ColumnLayout {
        width: Math.min(1160, page.availableWidth - 2 * page.gutter)
        x: (page.availableWidth - width) / 2
        spacing: 18

        Item { Layout.preferredHeight: page.wide ? 26 : 8 }

        ActionButton {
            objectName: "continueButton"
            visible: page.game.canContinue
            Layout.fillWidth: true
            paletteColors: page.colors
            primary: true
            text: qsTr("Continue saved game")
            onClicked: page.game.resume()
        }
        ActionButton {
            objectName: "continueLanButton"
            visible: page.game.lan.canResume
            Layout.fillWidth: true
            paletteColors: page.colors
            primary: true
            text: qsTr("Continue LAN game")
            onClicked: page.openLan(true)
        }
        Label {
            visible: text.length > 0
            Layout.fillWidth: true
            text: page.game.storageMessage
            color: "#ffb8a4"
            wrapMode: Text.WordWrap
        }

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
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Play the computer")
                        color: page.colors.muted
                        font.weight: Font.DemiBold
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.maximumWidth: page.wide ? 390 : 5000
                        spacing: 8
                        uniformCellSizes: true
                        ComputerModeButton {
                            objectName: "practiceButton"
                            paletteColors: page.colors
                            primary: true
                            text: qsTr("Practice")
                            detail: qsTr("Undo and redo")
                            onClicked: page.playComputer(true)
                        }
                        ComputerModeButton {
                            objectName: "seriousButton"
                            paletteColors: page.colors
                            text: qsTr("Serious game")
                            detail: qsTr("No takebacks")
                            onClicked: page.playComputer(false)
                        }
                    }
                    ActionButton {
                        objectName: "localButton"
                        Layout.fillWidth: true
                        Layout.maximumWidth: page.wide ? 390 : 5000
                        paletteColors: page.colors
                        text: qsTr("Two players on this device")
                        onClicked: page.playLocal()
                    }
                    ActionButton {
                        objectName: "lanButton"
                        Layout.fillWidth: true
                        Layout.maximumWidth: page.wide ? 390 : 5000
                        paletteColors: page.colors
                        text: qsTr("Play on local network")
                        onClicked: page.openLan(false)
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

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ActionButton {
                objectName: "openLibraryButton"
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Library")
                onClicked: page.openStudy("library")
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Analysis")
                onClicked: page.openStudy("analysis")
            }
            ActionButton {
                objectName: "openPuzzlesButton"
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Puzzles")
                onClicked: page.openStudy("puzzles")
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
