import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    objectName: "chessWindow"
    required property var game
    width: 1240
    height: 860
    minimumWidth: 320
    minimumHeight: 420
    visible: true
    title: "Chess37"
    color: colors.background

    property bool settingsOpen: false
    property string workspace: ""
    property bool exitConfirmed: false
    readonly property bool compact: width < 720
    readonly property int gutter: width < 500 ? 14 : compact ? 24 : 36
    readonly property bool lightTheme: game.settings.theme === 3
    readonly property var colors: lightTheme ? ({
        background: "#f5f4ed", panel: "#fffefa", raised: "#e9eee2",
        selectedSurface: "#daead8", ink: "#ffffff", text: "#192921", muted: "#46594c", rule: "#c5cec0",
        accent: "#326347", accentPressed: "#224d35", warning: "#902f24", selection: "#d8cc78",
        lastLight: "#e3d47f", lastDark: "#a59b44", light: "#f2e7cd", dark: "#8d9f7b"
    }) : ({
        background: "#111919", panel: "#1a2525", raised: "#233332",
        selectedSurface: "#30463f", ink: "#132120", text: "#f4f4e9", muted: "#a9bfba", rule: "#314541",
        accent: "#c5e0a1", accentPressed: "#a9b985", warning: "#ffc4bc", selection: "#c7da83",
        lastLight: "#e1dd92", lastDark: "#a5b56d",
        light: ["#e6d9ba", "#e0e6cd", "#e3e6df"][game.settings.theme],
        dark: ["#8b624d", "#617e69", "#607b91"][game.settings.theme]
    })

    palette.window: colors.background
    palette.base: colors.panel
    palette.button: colors.raised
    palette.highlight: colors.accent
    palette.windowText: colors.text
    palette.text: colors.text
    palette.buttonText: colors.text
    palette.highlightedText: colors.ink
    font.pixelSize: 15

    function back() {
        if (!settingsOpen && !game.active && workspace.length && currentPage.item?.goBack
                && currentPage.item.goBack())
            return
        home()
    }

    function home() {
        if (settingsOpen) {
            game.saveSettings()
            settingsOpen = false
        } else if (game.active && !game.finished) {
            leaveDialog.open()
        } else if (game.active) {
            game.leave()
        } else if (workspace.length) {
            if (workspace === "lan") game.lan.leave()
            workspace = ""
        }
    }

    onClosing: function(event) {
        if (!exitConfirmed && game.active && !game.finished) {
            event.accepted = false
            exitDialog.open()
        }
    }

    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationSuspended)
                window.game.setSuspended(true)
            else if (Qt.application.state === Qt.ApplicationActive)
                window.game.setSuspended(false)
        }
    }

    header: Rectangle {
        color: window.colors.background
        implicitHeight: window.height < 500 ? 49 : window.compact || window.game.active ? 56 : 64

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: window.gutter
            anchors.rightMargin: window.gutter
            spacing: window.width < 460 ? 5 : 10

            ActionButton {
                objectName: "backButton"
                visible: window.settingsOpen || window.game.active || window.workspace.length > 0
                paletteColors: window.colors
                implicitWidth: window.width < 460 ? 44 : 80
                leftPadding: 7
                rightPadding: 7
                glyph: "back"
                text: window.width < 460 ? "" : qsTr("Back")
                Accessible.name: qsTr("Back")
                onClicked: window.back()
            }
            ActionButton {
                objectName: "homeButton"
                implicitWidth: window.width < 460 ? 108 : Math.max(112, contentItem.implicitWidth + 32)
                leftPadding: window.width < 460 ? 6 : 16
                rightPadding: leftPadding
                paletteColors: window.colors
                artwork: "qrc:/assets/icons/app_icon.png"
                text: "Chess37"
                font.pixelSize: window.compact ? 17 : 19
                Accessible.name: qsTr("Chess37 home")
                onClicked: window.home()
            }
            Item {
                Layout.fillWidth: true
                visible: window.compact || window.settingsOpen || window.game.active
            }
            ActionButton {
                objectName: visible ? "settingsButton" : ""
                implicitWidth: window.width < 460 ? 42 : Math.max(80, contentItem.implicitWidth + 32)
                leftPadding: window.width < 460 ? 6 : 16
                rightPadding: leftPadding
                visible: !window.settingsOpen && !window.game.active && (window.compact || window.workspace.length > 0)
                paletteColors: window.colors
                glyph: "settings"
                text: window.width < 460 ? "" : qsTr("Settings")
                Accessible.name: qsTr("Settings")
                onClicked: window.settingsOpen = true
            }
            Item {
                Layout.fillWidth: true
                visible: !window.compact && !window.settingsOpen && !window.game.active
            }
            ActionButton {
                objectName: "doneOrLeaveButton"
                implicitWidth: window.width < 460 ? 62 : Math.max(80, contentItem.implicitWidth + 32)
                leftPadding: window.width < 460 ? 6 : 16
                rightPadding: leftPadding
                visible: window.settingsOpen || window.game.active
                paletteColors: window.colors
                text: window.settingsOpen ? qsTr("Done") : window.width < 420 ? qsTr("Leave") : qsTr("Leave game")
                Accessible.name: window.settingsOpen ? qsTr("Done") : qsTr("Leave game")
                onClicked: window.home()
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: window.colors.rule
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: window.settingsOpen
        onActivated: window.home()
    }

    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: window.game.canUndo && !window.settingsOpen && !leaveDialog.visible && !exitDialog.visible
        onActivated: window.game.undo()
    }

    Shortcut {
        sequences: [StandardKey.Redo]
        enabled: window.game.canRedo && !window.settingsOpen && !leaveDialog.visible && !exitDialog.visible
        onActivated: window.game.redo()
    }

    Loader {
        id: currentPage
        anchors.fill: parent
        visible: !window.settingsOpen
        enabled: visible
        sourceComponent: window.game.active ? matchPage : window.workspace === "lan" ? lanPage
            : window.workspace.length ? studyPage : homePage
    }

    Loader {
        anchors.fill: parent
        active: window.settingsOpen
        sourceComponent: settingsPage
    }

    Component {
        id: homePage
        HomeScreen {
            game: window.game
            colors: window.colors
            gutter: window.gutter
            onPlayComputer: function(practice) {
                sideDialog.practice = practice
                sideDialog.open()
            }
            onPlayLocal: localDialog.open()
            onOpenSettings: window.settingsOpen = true
            onOpenLan: function(resume) {
                window.workspace = "lan"
                if (resume) window.game.lan.resume()
            }
            onOpenStudy: function(section) { window.workspace = section }
        }
    }
    Component {
        id: lanPage
        LanScreen {
            session: window.game.lan
            colors: window.colors
            gutter: window.gutter
            playerName: window.game.playerName
        }
    }

    Component {
        id: matchPage
        MatchScreen {
            game: window.game
            colors: window.colors
            gutter: window.gutter
            onPlayAgain: window.game.rematch()
            onOpenSettings: window.settingsOpen = true
            onOpenActions: matchActions.open()
            onReviewGame: { window.game.leave(); window.workspace = "library" }
        }
    }
    Component {
        id: studyPage
        StudyScreen {
            game: window.game
            colors: window.colors
            gutter: window.gutter
            section: window.workspace
        }
    }

    Component {
        id: settingsPage
        SettingsScreen {
            game: window.game
            colors: window.colors
            gutter: window.gutter
        }
    }

    Dialog {
        id: localDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(440, window.width - 28)
        modal: true
        title: qsTr("Local two-player")
        padding: 18
        background: Rectangle { radius: 16; color: window.colors.panel; border.color: window.colors.rule }

        ColumnLayout {
            width: parent.width
            spacing: 10
            Switch {
                id: rotateBoard
                objectName: "rotateBoardSetting"
                Layout.fillWidth: true
                Layout.minimumHeight: 44
                text: qsTr("Rotate after each turn")
                checked: true
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: window.colors.muted
                text: rotateBoard.checked ? qsTr("The current player’s pieces face them.")
                                          : qsTr("White stays at the bottom throughout the game.")
            }
            ClockPicker {
                id: localClock
                Layout.fillWidth: true
                colors: window.colors
            }
            ActionButton {
                objectName: "startLocalButton"
                Layout.fillWidth: true
                paletteColors: window.colors
                primary: true
                text: qsTr("Start game")
                onClicked: {
                    localDialog.close()
                    window.game.start(true, false, rotateBoard.checked, localClock.baseSeconds, localClock.incrementSeconds)
                }
            }
        }
    }

    Dialog {
        id: sideDialog
        objectName: "sideDialog"
        property bool practice: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(440, window.width - 28)
        modal: true
        title: practice ? qsTr("Practice vs computer") : qsTr("Serious game vs computer")
        padding: 18
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle { radius: 16; color: window.colors.panel; border.color: window.colors.rule }

        ColumnLayout {
            width: parent.width
            spacing: 10
            Label {
                Layout.fillWidth: true
                text: qsTr("Choose your side")
                color: window.colors.muted
                wrapMode: Text.WordWrap
            }
            ClockPicker {
                id: computerClock
                Layout.fillWidth: true
                colors: window.colors
            }
            ActionButton {
                objectName: "playWhiteButton"
                Layout.fillWidth: true
                paletteColors: window.colors
                primary: true
                text: qsTr("Play as White")
                onClicked: {
                    sideDialog.close()
                    window.game.startComputer(sideDialog.practice, false, computerClock.baseSeconds, computerClock.incrementSeconds)
                }
            }
            ActionButton {
                objectName: "playBlackButton"
                Layout.fillWidth: true
                paletteColors: window.colors
                text: qsTr("Play as Black")
                onClicked: {
                    sideDialog.close()
                    window.game.startComputer(sideDialog.practice, true, computerClock.baseSeconds, computerClock.incrementSeconds)
                }
            }
        }
    }

    Dialog {
        id: matchActions
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, window.width - 28)
        modal: true
        title: qsTr("Match actions")
        background: Rectangle { radius: 16; color: window.colors.panel; border.color: window.colors.rule }
        ColumnLayout {
            width: parent.width
            ActionButton {
                visible: window.game.networkMatch && window.game.finished
                Layout.fillWidth: true
                paletteColors: window.colors
                primary: true
                text: window.game.lan.rematchOffered ? qsTr("Accept rematch") : qsTr("Rematch")
                onClicked: { matchActions.close(); window.game.rematch() }
            }
            ActionButton {
                visible: window.game.networkMatch && window.game.finished
                Layout.fillWidth: true
                paletteColors: window.colors
                text: qsTr("Review game")
                onClicked: { matchActions.close(); window.game.leave(); window.workspace = "library" }
            }
            ActionButton {
                visible: !window.game.finished
                Layout.fillWidth: true
                paletteColors: window.colors
                enabled: !window.game.networkMatch || window.game.lan.phaseName === "Running"
                text: qsTr("Resign")
                onClicked: { matchActions.close(); endMatch.draw = false; endMatch.open() }
            }
            ActionButton {
                visible: !window.game.finished && (window.game.local || window.game.networkMatch)
                enabled: !window.game.networkMatch || window.game.lan.phaseName === "Running"
                Layout.fillWidth: true
                paletteColors: window.colors
                text: !window.game.networkMatch ? qsTr("Agree to a draw")
                    : window.game.lan.drawOffered ? qsTr("Accept draw") : qsTr("Offer draw")
                onClicked: { matchActions.close(); endMatch.draw = true; endMatch.open() }
            }
            ActionButton {
                visible: window.game.networkMatch && window.game.canClaimDraw
                Layout.fillWidth: true
                paletteColors: window.colors
                text: qsTr("Claim draw")
                onClicked: { matchActions.close(); window.game.claimDraw() }
            }
            ActionButton {
                visible: window.game.networkMatch && !window.game.finished && window.game.lan.drawOffered
                enabled: window.game.lan.phaseName === "Running"
                Layout.fillWidth: true
                paletteColors: window.colors
                text: qsTr("Decline draw")
                onClicked: { matchActions.close(); window.game.declineDraw() }
            }
        }
    }

    Dialog {
        id: endMatch
        property bool draw: false
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, window.width - 28)
        modal: true
        title: !draw ? qsTr("Resign this game?") : !window.game.networkMatch
            ? qsTr("Do both players agree to a draw?") : window.game.lan.drawOffered
                ? qsTr("Accept the draw?") : qsTr("Offer a draw?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        onAccepted: if (draw) window.game.agreeDraw(); else window.game.resign()
    }

    Dialog {
        id: leaveDialog
        objectName: "leaveDialog"
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, window.width - 28)
        modal: true
        title: qsTr("Pause this game?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        implicitHeight: window.compact ? 174 : 146
        contentItem: Label {
            width: leaveDialog.width - leaveDialog.leftPadding - leaveDialog.rightPadding
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
            text: qsTr("Continue from the home screen when you’re ready.")
        }
        onAccepted: window.game.leave()
    }

    Dialog {
        id: exitDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, window.width - 28)
        modal: true
        title: qsTr("Exit Chess37?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        implicitHeight: window.compact ? 174 : 146
        contentItem: Label {
            width: exitDialog.width - exitDialog.leftPadding - exitDialog.rightPadding
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
            text: qsTr("Your game will be saved so you can continue later.")
        }
        onAccepted: {
            window.exitConfirmed = true
            window.close()
        }
    }

    Dialog {
        id: promotionDialog
        objectName: "promotionDialog"
        anchors.centerIn: Overlay.overlay
        width: Math.min(360, window.width - 28)
        modal: true
        title: qsTr("Promote your pawn")
        closePolicy: Popup.CloseOnEscape
        background: Rectangle { radius: 16; color: window.colors.panel; border.color: window.colors.rule }
        onRejected: window.game.cancelPromotion()

        GridLayout {
            width: parent.width
            columns: 2
            Repeater {
                model: [qsTr("Queen"), qsTr("Rook"), qsTr("Bishop"), qsTr("Knight")]
                ActionButton {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    paletteColors: window.colors
                    primary: index === 0
                    text: modelData
                    onClicked: window.game.promote(4 - index)
                }
            }
        }
    }

    Connections {
        target: window.game
        function onBoardChanged() {
            if (window.game.promotionPending && !promotionDialog.visible)
                promotionDialog.open()
            else if (!window.game.promotionPending && promotionDialog.visible)
                promotionDialog.close()
        }
    }
}
