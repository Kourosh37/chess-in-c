import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var game
    required property var colors
    required property int gutter
    readonly property bool wide: width >= 820
    readonly property bool inMatch: game.active
    readonly property var timerOptions: [0, 10, 30, 60, 120].includes(game.settings.turnTime)
        ? [0, 10, 30, 60, 120] : [0, 10, 30, 60, 120, game.settings.turnTime]

    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component SettingsCard: Rectangle {
        id: card
        default property alias entries: contents.data
        required property string heading
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        implicitHeight: contents.implicitHeight + 36
        radius: 16
        color: page.colors.panel
        border.color: page.colors.rule
        ColumnLayout {
            id: contents
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12
            Label {
                text: card.heading
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
        }
    }

    component SettingSlider: ColumnLayout {
        id: setting
        required property string label
        required property string key
        property int limit: 1
        property real step: limit === 1 ? 0.01 : 1
        Layout.fillWidth: true
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: setting.label
                wrapMode: Text.WordWrap
            }
            Label {
                text: Math.round(slider.value / setting.limit * 100) + "%"
                color: page.colors.accent
            }
        }
        Slider {
            id: slider
            objectName: setting.key + "Slider"
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            from: 0
            to: setting.limit
            stepSize: setting.step
            value: page.game.settings[setting.key]
            Accessible.name: setting.label
            background: Rectangle {
                x: slider.leftPadding
                y: (slider.height - height) / 2
                width: slider.availableWidth
                height: 6
                radius: 3
                color: page.colors.rule
                Rectangle {
                    width: parent.width * slider.visualPosition
                    height: parent.height
                    radius: parent.radius
                    color: slider.enabled ? page.colors.accent : page.colors.muted
                }
            }
            handle: Rectangle {
                x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
                y: (slider.height - height) / 2
                width: 21
                height: width
                radius: width / 2
                color: slider.enabled ? page.colors.accent : page.colors.muted
                border.width: slider.visualFocus ? 3 : 1
                border.color: page.colors.ink
            }
            onMoved: page.game.setSetting(setting.key, value)
        }
    }

    GridLayout {
        id: cards
        width: Math.min(1050, page.availableWidth - 2 * page.gutter)
        x: (page.availableWidth - width) / 2
        columns: page.wide ? 2 : 1
        columnSpacing: 16
        rowSpacing: 16

        Item { Layout.columnSpan: cards.columns; Layout.preferredHeight: 8 }

        Label {
            Layout.columnSpan: cards.columns
            Layout.fillWidth: true
            text: qsTr("Settings")
            font.pixelSize: page.wide ? 44 : 34
            font.weight: Font.DemiBold
        }

        Label {
            visible: text.length > 0
            Layout.columnSpan: cards.columns
            Layout.fillWidth: true
            text: page.game.settings.message
            color: "#ffb8a4"
            wrapMode: Text.WordWrap
        }

        Label {
            visible: page.inMatch
            Layout.columnSpan: cards.columns
            Layout.fillWidth: true
            color: page.colors.muted
            wrapMode: Text.WordWrap
            text: page.game.clock.length > 0 && !page.game.finished
                ? qsTr("The game clock keeps running while settings are open.")
                : qsTr("Changes apply to this game.")
        }

        SettingsCard {
            visible: !page.inMatch || !page.game.local
            heading: qsTr("Gameplay")
            Label { text: qsTr("Computer opponent"); color: page.colors.muted }
            ComboBox {
                id: difficultyPicker
                objectName: "difficultySetting"
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                model: [qsTr("Beginner"), qsTr("Casual"), qsTr("Challenging"), qsTr("Expert")]
                currentIndex: page.game.settings.difficultyLevel
                Accessible.name: qsTr("Computer difficulty")
                onActivated: function(index) { page.game.setSetting("difficultyLevel", index) }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: page.colors.muted
                text: [qsTr("Quick moves for learning the game."),
                       qsTr("A relaxed game with a few more tactics."),
                       qsTr("Looks further ahead and punishes mistakes."),
                       qsTr("Uses the full search budget for the strongest play.")][difficultyPicker.currentIndex] ?? ""
            }
            Label { visible: !page.inMatch; text: qsTr("Time per turn"); color: page.colors.muted }
            ComboBox {
                objectName: "timerSetting"
                visible: !page.inMatch
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                model: page.timerOptions.map(function(seconds) {
                    return seconds ? qsTr("%1 seconds").arg(seconds) : qsTr("Off")
                })
                currentIndex: page.timerOptions.indexOf(page.game.settings.turnTime)
                Accessible.name: qsTr("Time per turn")
                onActivated: function(index) { page.game.setSetting("turnTime", page.timerOptions[index]) }
            }
            Switch {
                objectName: "touchMoveSetting"
                visible: !page.inMatch
                Layout.fillWidth: true
                Layout.minimumHeight: 44
                text: qsTr("Touch-move")
                checked: page.game.settings.touchMove
                onToggled: page.game.setSetting("touchMove", checked)
            }
            Label {
                visible: !page.inMatch
                Layout.fillWidth: true
                text: qsTr("Selecting a movable piece commits you to moving it.")
                color: page.colors.muted
                wrapMode: Text.WordWrap
            }
        }

        SettingsCard {
            heading: qsTr("Sound")
            Switch {
                objectName: "soundSetting"
                Layout.fillWidth: true
                Layout.minimumHeight: 44
                text: qsTr("Enable sound")
                checked: page.game.settings.sound
                onToggled: page.game.setSetting("sound", checked)
            }
            SettingSlider { label: qsTr("Sound effects"); key: "effects"; enabled: page.game.settings.sound }
            SettingSlider { label: qsTr("Menu music"); key: "menuMusic"; enabled: page.game.settings.sound }
            SettingSlider { label: qsTr("Game music"); key: "gameMusic"; enabled: page.game.settings.sound }
        }

        SettingsCard {
            heading: qsTr("Board appearance")
            RadioButton {
                Layout.minimumHeight: 44
                text: qsTr("Classic")
                checked: page.game.settings.theme === 0
                onClicked: page.game.setSetting("theme", 0)
            }
            RadioButton {
                objectName: "emeraldThemeSetting"
                Layout.minimumHeight: 44
                text: qsTr("Emerald")
                checked: page.game.settings.theme === 1
                onClicked: page.game.setSetting("theme", 1)
            }
            RadioButton {
                Layout.minimumHeight: 44
                text: qsTr("Ocean")
                checked: page.game.settings.theme === 2
                onClicked: page.game.setSetting("theme", 2)
            }
            RowLayout {
                spacing: 0
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        width: 42
                        height: 36
                        color: index % 2 ? page.colors.dark : page.colors.light
                        PieceImage {
                            anchors.centerIn: parent
                            width: 31
                            height: width
                            pieceSet: page.game.settings.pieceSet
                            piece: ["wn", "bq", "wb", "bk"][parent.index]
                        }
                    }
                }
            }
            Label { text: qsTr("Piece style"); color: page.colors.muted }
            ComboBox {
                objectName: "pieceStyleSetting"
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                model: [qsTr("Staunton"), qsTr("Studio"), qsTr("Medallion"), qsTr("Legacy")]
                currentIndex: page.game.settings.pieceSet
                Accessible.name: qsTr("Piece style")
                onActivated: function(index) { page.game.setSetting("pieceSet", index) }
            }
        }
        Item { Layout.columnSpan: cards.columns; Layout.preferredHeight: 12 }
    }
}
