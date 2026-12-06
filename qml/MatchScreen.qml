import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var game
    required property var colors
    required property int gutter
    signal playAgain()
    signal openActions()
    signal openSettings()
    signal reviewGame()
    objectName: "matchViewport"
    readonly property bool shortLandscape: width >= 620 && height < 490
    readonly property bool wide: width >= 800 || shortLandscape
    readonly property int columnGap: 16
    readonly property int rowGap: 8
    readonly property int stripGap: 6
    readonly property int stripHeight: height < 490 ? 34 : wide ? 38 : 44
    readonly property bool compactLanHistory: game.networkMatch && !wide && height < 435
    readonly property int reservedHistory: compactLanHistory ? 52 : 108
    readonly property int statusHeight: wide ? 0 : 24
    readonly property int boardExtras: 2 * stripHeight + 2 * stripGap + (wide ? 0 : statusHeight + stripGap)
    readonly property int matchHeight: Math.max(0, height - 2 * rowGap)
    readonly property real contentArea: Math.max(0, width - 2 * gutter)
    readonly property real detailsWidth: Math.max(182, Math.min(256, Math.round(contentArea * 0.22)))
    readonly property real boardSize: Math.floor(Math.max(0, Math.min(
        wide ? contentArea - detailsWidth - columnGap : contentArea,
        matchHeight - boardExtras - (wide ? 0 : reservedHistory + rowGap))))
    readonly property real panelWidth: wide ? detailsWidth : Math.min(contentArea, Math.max(boardSize, 288))
    readonly property real panelHeight: wide ? boardSize + boardExtras
        : Math.min(230, Math.max(0, matchHeight - boardSize - boardExtras - rowGap))
    readonly property var latestReview: game.latestReview
    readonly property var reviews: game.moveReviews
    property bool restoreFocusAfterReconnect: false
    clip: true

    Connections {
        target: page.game.lan
        function onChanged() {
            if (page.game.networkMatch && page.game.lan.phaseName === "Reconnecting")
                page.restoreFocusAfterReconnect = true
        }
    }

    component HistoryLabel: RowLayout {
        required property int moveIndex
        required property string notation
        spacing: 6
        Label {
            text: moveIndex + 1
            color: page.colors.muted
            renderType: Text.NativeRendering
            Layout.minimumWidth: 18
        }
        PieceImage {
            objectName: "historyPiece"
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            piece: page.game.historyPieces[moveIndex] ?? ""
            pieceSet: page.game.settings.pieceSet
            Accessible.ignored: true
        }
        Label {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: notation
            elide: Text.ElideRight
            renderType: Text.NativeRendering
        }
    }

    Popup {
        id: historyDetails
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, parent.width - 28)
        height: Math.min(350, parent.height - 28)
        modal: true
        background: Rectangle { radius: 14; color: page.colors.panel; border.color: page.colors.rule }
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                text: qsTr("Move history")
                font.weight: Font.DemiBold
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: page.game.history
                onCountChanged: positionViewAtEnd()
                onVisibleChanged: if (visible) positionViewAtEnd()
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    id: historyRow
                    required property int index
                    required property string modelData
                    width: ListView.view.width
                    text: (index + 1) + "   " + modelData
                    contentItem: HistoryLabel {
                        moveIndex: historyRow.index
                        notation: historyRow.modelData
                    }
                }
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Close")
                onClicked: historyDetails.close()
            }
        }
    }

    Popup {
        id: recoveryDetails
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, parent.width - 28)
        modal: true
        background: Rectangle { radius: 14; color: page.colors.panel; border.color: page.colors.rule }
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                text: page.game.lan.message
                wrapMode: Text.Wrap
            }
            TextField {
                id: retryAddress
                Layout.fillWidth: true
                visible: !page.game.lan.host
                placeholderText: qsTr("New address and port")
                Accessible.name: placeholderText
            }
            Label {
                Layout.fillWidth: true
                visible: page.game.lan.host && page.game.lan.addresses.length > 0
                text: visible ? page.game.lan.addresses[0] : ""
                wrapMode: Text.Wrap
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                primary: true
                text: qsTr("Retry")
                onClicked: { page.game.lan.retry(retryAddress.text); recoveryDetails.close() }
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Keep waiting")
                onClicked: recoveryDetails.close()
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Save and leave")
                onClicked: { recoveryDetails.close(); page.game.leave() }
            }
        }
    }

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
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumWidth: implicitWidth
                text: page.game.local ? (bar.black ? qsTr("Black") : qsTr("White"))
                    : bar.opponent ? (page.game.networkMatch ? page.game.lan.opponent || qsTr("Opponent") : qsTr("Computer"))
                    : qsTr("You")
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            RowLayout {
                id: thinkingIndicator
                objectName: bar.opponent ? "computerThinkingIndicator" : ""
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                visible: bar.opponent && !page.game.local && page.game.thinking
                readonly property var motionPreference: Qt.styleHints.accessibility?.motionPreference
                spacing: 5

                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.maximumWidth: implicitWidth
                    text: qsTr("Thinking")
                    color: page.colors.muted
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Accessible.name: qsTr("Computer is thinking")
                }
                Row {
                    spacing: 3
                    Accessible.ignored: true
                    Repeater {
                        model: 3
                        Rectangle {
                            id: dot
                            required property int index
                            objectName: "thinkingDot" + index
                            width: 4
                            height: width
                            radius: width / 2
                            color: page.colors.accent
                            SequentialAnimation on opacity {
                                running: thinkingIndicator.visible && (thinkingIndicator.motionPreference === undefined
                                    || thinkingIndicator.motionPreference !== Qt.MotionPreference?.ReducedMotion)
                                loops: Animation.Infinite
                                PauseAnimation { duration: dot.index * 90 }
                                NumberAnimation { from: 0.35; to: 1; duration: 140; easing.type: Easing.OutSine }
                                NumberAnimation { from: 1; to: 0.35; duration: 200; easing.type: Easing.InSine }
                                PauseAnimation { duration: (2 - dot.index) * 90 + 150 }
                            }
                        }
                    }
                }
            }
            Item {
                id: captures
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: Math.min(120, model.length * 22)
                Layout.preferredHeight: 28
                readonly property var model: bar.black ? page.game.blackCaptures : page.game.whiteCaptures
                readonly property int pieceSize: Math.min(width, page.wide ? 26 : 23)
                readonly property real step: model.length > 1
                    ? Math.min(pieceSize * 0.8, (width - pieceSize) / (model.length - 1)) : 0
                Repeater {
                    model: captures.model
                    PieceImage {
                        objectName: "capturedPiece"
                        required property int index
                        required property string modelData
                        x: Math.round(index * captures.step)
                        y: Math.round((captures.height - height) / 2)
                        width: captures.pieceSize
                        height: width
                        pieceSet: page.game.settings.pieceSet
                        piece: modelData
                    }
                }
            }
            Label {
                visible: text.length > 0
                text: bar.black ? page.game.blackClock : page.game.whiteClock
                color: bar.myTurn ? page.colors.accent : page.colors.muted
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }
        }
    }

    GridLayout {
        width: page.wide ? page.boardSize + page.columnGap + page.panelWidth : page.panelWidth
        anchors.horizontalCenter: parent.horizontalCenter
        y: page.rowGap
        columns: page.wide ? 2 : 1
        columnSpacing: page.columnGap
        rowSpacing: page.rowGap

        ColumnLayout {
            Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
            Layout.preferredWidth: page.wide ? page.boardSize : page.panelWidth
            spacing: page.stripGap

            Label {
                Layout.fillWidth: true
                visible: !page.wide
                text: page.game.storageMessage || page.game.status
                color: page.game.storageMessage ? page.colors.warning : page.colors.accent
                Layout.preferredHeight: page.statusHeight
                Accessible.name: text
                TapHandler {
                    enabled: page.game.networkMatch && page.game.lan.phaseName === "Reconnecting"
                    onTapped: recoveryDetails.open()
                }
                font.pixelSize: 15
                font.weight: Font.DemiBold
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            PlayerStrip { Layout.fillWidth: true; black: !page.game.flipped; opponent: true }
            ChessBoard {
                pieceSet: page.game.settings.pieceSet
                objectName: "matchBoard"
                Layout.alignment: Qt.AlignHCenter
                Layout.minimumWidth: page.boardSize
                Layout.preferredWidth: page.boardSize
                Layout.maximumWidth: page.boardSize
                Layout.minimumHeight: page.boardSize
                Layout.preferredHeight: page.boardSize
                Layout.maximumHeight: page.boardSize
                paletteColors: page.colors
                cells: page.game.squares
                lastMove: page.game.lastMove
                review: page.latestReview
                playable: page.game.playable && !page.game.promotionPending
                onPlayableChanged: {
                    if (playable && page.restoreFocusAfterReconnect) {
                        page.restoreFocusAfterReconnect = false
                        Qt.callLater(restoreBoardFocus)
                    }
                }
                onSquareChosen: function(square) { page.game.selectSquare(square) }
            }
            PlayerStrip { Layout.fillWidth: true; black: page.game.flipped; opponent: false }
        }

        Rectangle {
            objectName: "matchDetails"
            Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
            Layout.preferredWidth: page.panelWidth
            Layout.preferredHeight: page.panelHeight
            radius: 15
            color: page.colors.panel
            border.color: page.colors.rule

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: page.wide && !page.shortLandscape ? 14 : 8
                spacing: page.wide && !page.shortLandscape ? 9 : 5

                Label {
                    visible: page.wide
                    Layout.fillWidth: true
                    text: page.game.storageMessage || page.game.status
                    color: page.game.storageMessage ? page.colors.warning : page.colors.accent
                    wrapMode: Text.WordWrap
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                }
                GridLayout {
                    visible: !page.compactLanHistory && (page.game.practice || page.game.canClaimDraw || page.game.finished)
                    Layout.fillWidth: true
                    columns: page.wide ? 2 : 3
                    columnSpacing: 5
                    rowSpacing: 5
                    ActionButton {
                        objectName: "undoButton"
                        clickSound: false
                        visible: page.game.practice
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitHeight: page.wide ? 42 : 34
                        leftPadding: 6
                        rightPadding: 6
                        paletteColors: page.colors
                        enabled: page.game.canUndo
                        text: qsTr("Undo")
                        onClicked: page.game.undo()
                    }
                    ActionButton {
                        objectName: "redoButton"
                        clickSound: false
                        visible: page.game.practice
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitHeight: page.wide ? 42 : 34
                        leftPadding: 6
                        rightPadding: 6
                        paletteColors: page.colors
                        enabled: page.game.canRedo
                        text: qsTr("Redo")
                        onClicked: page.game.redo()
                    }
                    ActionButton {
                        objectName: "claimDrawButton"
                        visible: page.game.canClaimDraw
                        Layout.columnSpan: page.wide || !page.game.practice ? parent.columns : 1
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitHeight: page.wide ? 42 : 34
                        leftPadding: 6
                        rightPadding: 6
                        paletteColors: page.colors
                        text: qsTr("Claim draw")
                        onClicked: page.game.claimDraw()
                    }
                    ActionButton {
                        visible: page.game.finished
                        Layout.columnSpan: page.compactLanHistory ? 1 : page.wide || !page.game.practice ? parent.columns : 1
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        implicitHeight: page.wide ? 42 : 34
                        leftPadding: 6
                        rightPadding: 6
                        paletteColors: page.colors
                        primary: true
                        text: page.game.networkMatch && page.game.lan.rematchOffered ? qsTr("Accept rematch") : qsTr("Rematch")
                        onClicked: page.playAgain()
                    }
                    ActionButton {
                        visible: page.game.networkMatch && page.game.finished
                        Layout.columnSpan: page.compactLanHistory ? 2 : parent.columns
                        Layout.fillWidth: true
                        implicitHeight: page.wide ? 42 : 34
                        paletteColors: page.colors
                        text: qsTr("Review game")
                        onClicked: page.reviewGame()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        visible: !page.compactLanHistory
                        Layout.fillWidth: true
                        text: qsTr("Move history")
                        font.pixelSize: page.wide ? 17 : 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    ActionButton {
                        visible: page.compactLanHistory
                        Layout.fillWidth: true
                        implicitHeight: 34
                        paletteColors: page.colors
                        text: page.game.history.length
                            ? qsTr("Moves · %1").arg(page.game.history[page.game.history.length - 1])
                            : qsTr("Move history")
                        onClicked: historyDetails.open()
                    }
                    MoveBadge {
                        objectName: "latestMoveGrade"
                        visible: !!page.latestReview.symbol
                        review: page.latestReview
                    }
                    Label {
                        visible: page.width >= 460 && !!page.latestReview.title
                        Layout.maximumWidth: 70
                        elide: Text.ElideRight
                        renderType: Text.NativeRendering
                        text: page.latestReview.title ?? ""
                        color: page.colors.muted
                        font.pixelSize: 13
                    }
                    ToolButton {
                        visible: page.game.networkMatch && page.game.lan.phaseName === "Reconnecting"
                        text: "↻"
                        Accessible.name: qsTr("Connection options")
                        Layout.preferredWidth: 32
                        onClicked: recoveryDetails.open()
                    }
                    ActionButton {
                        objectName: "settingsButton"
                        glyph: "settings"
                        Accessible.name: qsTr("Settings")
                        implicitWidth: 36
                        implicitHeight: 34
                        leftPadding: 5
                        rightPadding: 5
                        paletteColors: page.colors
                        onClicked: page.openSettings()
                    }
                    ToolButton {
                        objectName: "matchActionsButton"
                        visible: !page.game.finished || page.compactLanHistory
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 34
                        text: "⋯"
                        Accessible.name: qsTr("Match actions")
                        onClicked: page.openActions()
                    }
                }
                Label {
                    visible: page.wide && !!page.latestReview.alternative
                    Layout.fillWidth: true
                    text: page.latestReview.alternative ?? ""
                    color: page.colors.muted
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
                ListView {
                    objectName: "moveHistory"
                    visible: !page.compactLanHistory
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 0
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: page.game.history
                    onCountChanged: positionViewAtEnd()
                    ScrollBar.vertical: ScrollBar {}
                    Label {
                        anchors.fill: parent
                        visible: page.game.history.length === 0
                        text: qsTr("Moves appear here as you play.")
                        color: page.colors.muted
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        elide: Text.ElideRight
                    }
                    delegate: Rectangle {
                        id: entry
                        required property int index
                        required property string modelData
                        width: ListView.view.width
                        height: page.wide ? 34 : 29
                        radius: 6
                        color: index % 2 === 0 ? page.colors.raised : "transparent"
                        readonly property var review: page.reviews[index] ?? ({})
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 14
                            spacing: 6
                            HistoryLabel {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                moveIndex: entry.index
                                notation: entry.modelData
                            }
                            MoveBadge {
                                visible: !!entry.review.symbol
                                review: entry.review
                                badgeSize: 19
                            }
                        }
                    }
                }
            }
        }
    }
}
