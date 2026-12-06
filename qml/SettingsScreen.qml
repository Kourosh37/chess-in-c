import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "settingsViewport"
    required property var game
    required property var colors
    required property int gutter
    readonly property bool wide: width >= 820
    readonly property bool inMatch: game.active
    readonly property var timerOptions: [0, 10, 30, 60, 120].includes(game.settings.turnTime)
        ? [0, 10, 30, 60, 120] : [0, 10, 30, 60, 120, game.settings.turnTime]

    readonly property bool shortPage: height < 460
    readonly property bool computer: !inMatch || (!game.local && !game.networkMatch)
    readonly property bool rules: !inMatch || game.local
    property string category: computer ? "level" : "board"

    component SettingsCard: Rectangle {
        id: card
        default property alias entries: contents.data
        required property string heading
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        implicitHeight: contents.implicitHeight + (page.shortPage ? 20 : 32)
        radius: 16
        color: page.colors.panel
        border.color: page.colors.rule
        ColumnLayout {
            id: contents
            anchors.fill: parent
            anchors.margins: page.shortPage ? 10 : 16
            spacing: page.shortPage ? 5 : 10
            Label {
                text: card.heading
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
        }
    }

    component Choice: RadioButton {
        id: choice
        property string description: ""
        property int previewSet: -1
        property int titleSize: 15
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        leftPadding: 11
        rightPadding: 11
        topPadding: page.shortPage ? 5 : 10
        bottomPadding: page.shortPage ? 5 : 10
        hoverEnabled: true
        Accessible.description: description
        indicator: Item {}
        background: Rectangle {
            radius: 10
            color: choice.checked ? page.colors.selectedSurface : choice.hovered ? page.colors.raised : page.colors.background
            border.width: choice.visualFocus ? 2 : 1
            border.color: choice.checked || choice.visualFocus ? page.colors.accent : page.colors.rule
        }
        contentItem: ColumnLayout {
            spacing: 5
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Label {
                    Layout.fillWidth: true
                    color: page.colors.text
                    text: choice.text
                    renderType: Text.NativeRendering
                    font.pixelSize: choice.titleSize
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                Label {
                    visible: choice.checked
                    text: "✓"
                    color: page.colors.accent
                    Accessible.ignored: true
                }
            }
            Label {
                visible: choice.description.length > 0
                Layout.fillWidth: true
                text: choice.description
                color: page.colors.muted
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
            Row {
                visible: choice.previewSet >= 0
                Layout.fillWidth: true
                readonly property int tileSize: Math.min(page.shortPage ? 28 : 38, Math.floor(width / 3))
                Repeater {
                    model: choice.previewSet < 0 ? [] : ["wn", "bq", "wr"]
                    Rectangle {
                        required property int index
                        required property string modelData
                        width: parent.tileSize
                        height: width
                        color: index === 1 ? page.colors.dark : page.colors.light
                        PieceImage {
                            objectName: "stylePreviewPiece" + parent.index
                            anchors.centerIn: parent
                            width: parent.width * 0.9
                            height: width
                            pieceSet: choice.previewSet
                            piece: parent.modelData
                        }
                    }
                }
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
            Layout.preferredHeight: page.shortPage ? 34 : 44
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

    ColumnLayout {
        width: Math.min(780, page.width - 2 * page.gutter)
        x: (page.width - width) / 2
        y: page.shortPage ? 8 : 20
        spacing: page.shortPage ? 7 : 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 5
            uniformCellSizes: true
            Repeater {
                model: [{ id: "level", title: qsTr("Level"), shown: page.computer },
                        { id: "board", title: qsTr("Board"), shown: true },
                        { id: "rules", title: qsTr("Rules"), shown: page.rules },
                        { id: "sound", title: qsTr("Sound"), shown: true }]
                ActionButton {
                    required property var modelData
                    visible: modelData.shown
                    objectName: "settingsTab-" + modelData.id
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    leftPadding: 4
                    rightPadding: 4
                    paletteColors: page.colors
                    primary: page.category === modelData.id
                    text: modelData.title
                    onClicked: page.category = modelData.id
                }
            }
        }

        Label {
            visible: text.length > 0
            Layout.fillWidth: true
            text: page.game.settings.message
            color: "#ffb8a4"
            elide: Text.ElideRight
        }

        SettingsCard {
            visible: page.computer && page.category === "level"
            heading: qsTr("Computer difficulty")
            GridLayout {
                objectName: "difficultySetting"
                Layout.fillWidth: true
                columns: 2
                uniformCellWidths: true
                uniformCellHeights: true
                columnSpacing: 8
                rowSpacing: 8
                ButtonGroup { id: difficultyGroup }
                Repeater {
                    model: [
                        { title: qsTr("Beginner"), detail: qsTr("Quick moves. Room to practise.") },
                        { title: qsTr("Casual"), detail: qsTr("Relaxed pace with simple tactics.") },
                        { title: qsTr("Challenging"), detail: qsTr("Plans ahead and spots mistakes.") },
                        { title: qsTr("Expert"), detail: qsTr("Thinks longer and plays its strongest.") }
                    ]
                    Choice {
                        required property int index
                        required property var modelData
                        objectName: "difficultyOption" + index
                        Layout.fillHeight: true
                        text: modelData.title
                        description: modelData.detail
                        checked: page.game.settings.difficultyLevel === index
                        ButtonGroup.group: difficultyGroup
                        onClicked: page.game.setSetting("difficultyLevel", index)
                    }
                }
            }
        }

        SettingsCard {
            visible: page.inMatch && page.game.local && page.category === "rules"
            heading: qsTr("Local game")
            Switch {
                objectName: "liveRotateBoardSetting"
                Layout.fillWidth: true
                Layout.minimumHeight: 44
                text: qsTr("Rotate after each turn")
                checked: page.game.rotateLocalBoard
                onToggled: page.game.setLocalBoardRotation(checked)
            }
            Label {
                Layout.fillWidth: true
                color: page.colors.muted
                wrapMode: Text.WordWrap
                text: page.game.rotateLocalBoard ? qsTr("The current player’s pieces face them.")
                                                : qsTr("White stays at the bottom.")
            }
        }

        SettingsCard {
            heading: qsTr("Board appearance")
            visible: page.category === "board"
            GridLayout {
                objectName: "pieceStyleSetting"
                Layout.fillWidth: true
                columns: 2
                uniformCellWidths: true
                uniformCellHeights: true
                columnSpacing: 8
                rowSpacing: 8
                ButtonGroup { id: piecesGroup }
                Repeater {
                    model: [qsTr("Staunton"), qsTr("Studio"), qsTr("Medallion"), qsTr("Legacy")]
                    Choice {
                        required property int index
                        required property string modelData
                        objectName: "pieceStyleOption" + index
                        Layout.fillHeight: true
                        text: modelData
                        previewSet: index
                        checked: page.game.settings.pieceSet === index
                        ButtonGroup.group: piecesGroup
                        onClicked: page.game.setSetting("pieceSet", index)
                    }
                }
            }
            Label { text: qsTr("Board colours"); color: page.colors.muted }
            GridLayout {
                Layout.fillWidth: true
                columns: 4
                uniformCellWidths: true
                uniformCellHeights: true
                columnSpacing: 6
                ButtonGroup { id: themesGroup }
                Repeater {
                    model: [qsTr("Classic"), qsTr("Emerald"), qsTr("Ocean"), qsTr("Light")]
                    Choice {
                        required property int index
                        required property string modelData
                        objectName: index === 1 ? "emeraldThemeSetting" : index === 3 ? "lightThemeSetting" : "boardThemeOption" + index
                        Layout.fillHeight: true
                        leftPadding: 6
                        rightPadding: 6
                        titleSize: 13
                        text: modelData
                        checked: page.game.settings.theme === index
                        ButtonGroup.group: themesGroup
                        onClicked: page.game.setSetting("theme", index)
                    }
                }
            }
        }

        SettingsCard {
            visible: !page.inMatch && page.category === "rules"
            heading: qsTr("Match rules")
            Label { text: qsTr("Time per turn"); color: page.colors.muted }
            ChoiceBox {
                colors: page.colors
                optionObjectName: "timerOption"
                objectName: "timerSetting"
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
                Layout.fillWidth: true
                Layout.minimumHeight: 44
                text: qsTr("Touch-move")
                checked: page.game.settings.touchMove
                onToggled: page.game.setSetting("touchMove", checked)
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Selecting a movable piece commits you to moving it.")
                color: page.colors.muted
                wrapMode: Text.WordWrap
            }
        }

        SettingsCard {
            visible: page.category === "sound"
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

        Label {
            visible: page.inMatch && page.game.clock.length > 0 && !page.game.finished
            Layout.fillWidth: true
            text: qsTr("The game clock keeps running.")
            color: page.colors.muted
            elide: Text.ElideRight
        }
    }
}
