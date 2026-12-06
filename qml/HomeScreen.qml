import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var game
    required property var colors
    required property int gutter
    signal openLan(bool resume)
    signal playComputer(bool practice)
    signal playLocal()
    signal openSettings()
    signal openStudy(string section)
    readonly property bool wide: width >= 820 && height >= 410
    readonly property bool shortPage: height < 460
    objectName: "homeViewport"

    component ComputerModeButton: ActionButton {
        id: mode
        required property string detail
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        implicitWidth: 120
        implicitHeight: 52
        leftPadding: 10
        rightPadding: 10
        topPadding: 6
        bottomPadding: 6
        Accessible.description: detail
        contentItem: Column {
            spacing: 4
            RowLayout {
                width: parent.width
                spacing: 5
                Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
                MenuIcon { glyph: mode.glyph; ink: mode.foreground }
                Label {
                    Layout.minimumWidth: 0
                    text: mode.text
                    font: mode.font
                    color: mode.foreground
                    renderType: Text.NativeRendering
                    elide: Text.ElideRight
                }
                Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
            }
            Label {
                width: parent.width
                text: mode.detail
                font.pixelSize: 13
                renderType: Text.NativeRendering
                color: mode.primary ? page.colors.ink : page.colors.muted
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }
        }
    }

    RowLayout {
        width: Math.min(1020, page.width - 2 * page.gutter)
        anchors.centerIn: parent
        spacing: 40

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: page.shortPage ? 6 : 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Play chess")
                font.pixelSize: page.shortPage ? 25 : page.wide ? 52 : 38
                font.weight: Font.DemiBold
            }
            RowLayout {
                Layout.fillWidth: true
                visible: page.game.canContinue || page.game.lan.canResume
                ActionButton {
                    objectName: "continueButton"
                    glyph: "play"
                    visible: page.game.canContinue
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    paletteColors: page.colors
                    primary: true
                    text: page.width < 500 && page.game.lan.canResume ? qsTr("Resume game") : qsTr("Continue saved game")
                    onClicked: page.game.resume()
                }
                ActionButton {
                    objectName: "continueLanButton"
                    glyph: "network"
                    visible: page.game.lan.canResume
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    paletteColors: page.colors
                    primary: true
                    text: qsTr("Resume LAN")
                    onClicked: page.openLan(true)
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Play the computer")
                color: page.colors.muted
            }
            RowLayout {
                Layout.fillWidth: true
                uniformCellSizes: true
                ComputerModeButton {
                    objectName: "practiceButton"
                    glyph: "practice"
                    paletteColors: page.colors
                    primary: true
                    text: qsTr("Practice")
                    detail: qsTr("Undo and redo")
                    onClicked: page.playComputer(true)
                }
                ComputerModeButton {
                    objectName: "seriousButton"
                    glyph: "shield"
                    paletteColors: page.colors
                    text: qsTr("Serious game")
                    detail: qsTr("No takebacks")
                    onClicked: page.playComputer(false)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                uniformCellSizes: true
                ActionButton {
                    objectName: "localButton"
                    glyph: "people"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    leftPadding: 7
                    rightPadding: 7
                    paletteColors: page.colors
                    text: qsTr("Two players")
                    Accessible.description: qsTr("Play on this device")
                    onClicked: page.playLocal()
                }
                ActionButton {
                    objectName: "lanButton"
                    glyph: "network"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    leftPadding: 7
                    rightPadding: 7
                    paletteColors: page.colors
                    text: qsTr("Local network")
                    onClicked: page.openLan(false)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                uniformCellSizes: true
                Repeater {
                    model: [{ page: "library", title: qsTr("Library"), name: "openLibraryButton", glyph: "book" },
                            { page: "analysis", title: qsTr("Analysis"), name: "openAnalysisButton", glyph: "search" },
                            { page: "puzzles", title: qsTr("Puzzles"), name: "openPuzzlesButton", glyph: "puzzle" }]
                    ActionButton {
                        required property var modelData
                        objectName: modelData.name
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        leftPadding: 6
                        rightPadding: 6
                        paletteColors: page.colors
                        glyph: modelData.glyph
                        text: modelData.title
                        onClicked: page.openStudy(modelData.page)
                    }
                }
                ActionButton {
                    objectName: page.width >= 720 ? "settingsButton" : ""
                    visible: page.width >= 720
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    leftPadding: 6
                    rightPadding: 6
                    paletteColors: page.colors
                    glyph: "settings"
                    text: qsTr("Settings")
                    onClicked: page.openSettings()
                }
            }
            Label {
                Layout.fillWidth: true
                text: page.game.storageMessage || page.game.settings.message
                    || qsTr("%1 · %2 wins · %3 losses").arg(page.game.playerName).arg(page.game.wins).arg(page.game.losses)
                color: page.game.storageMessage || page.game.settings.message ? page.colors.warning : page.colors.muted
                elide: Text.ElideRight
            }
        }

        ChessBoard {
            visible: page.wide
            readonly property int side: Math.min(430, page.height - 44, page.width * 0.41)
            Layout.preferredWidth: side
            Layout.preferredHeight: side
            paletteColors: page.colors
            cells: page.game.squares
            pieceSet: page.game.settings.pieceSet
            playable: false
        }
    }
}
