import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ScrollView {
    id: page
    required property var game
    required property var colors
    required property int gutter
    required property string section
    readonly property var study: game.study
    readonly property bool wide: width >= 820
    readonly property real bodyWidth: Math.min(1080, Math.max(0, availableWidth - 2 * gutter))
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    function show(section) {
        if (section !== "analysis") {
            study.setAnalysisEnabled(false)
            if (study.editing)
                study.cancelSetup()
        }
        if (section !== "puzzles")
            study.closePuzzle()
        page.section = section
        if (section === "library")
            study.refreshLibrary()
        if (section === "puzzles")
            study.refreshPuzzles()
        if (contentItem)
            contentItem.contentY = 0
    }

    Component.onCompleted: show(section)
    Component.onDestruction: study.setAnalysisEnabled(false)

    ColumnLayout {
        width: page.bodyWidth
        x: (page.availableWidth - width) / 2
        spacing: 12

        Item { Layout.preferredHeight: 6 }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ActionButton {
                objectName: "studyLibraryTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                paletteColors: page.colors
                primary: page.section === "library"
                text: qsTr("Library")
                onClicked: page.show("library")
            }
            ActionButton {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                paletteColors: page.colors
                primary: page.section === "analysis"
                text: qsTr("Analysis")
                onClicked: page.show("analysis")
            }
            ActionButton {
                objectName: "studyPuzzlesTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                paletteColors: page.colors
                primary: page.section === "puzzles"
                text: qsTr("Puzzles")
                onClicked: page.show("puzzles")
            }
        }

        Label {
            Layout.fillWidth: true
            text: page.section === "library" ? qsTr("Saved games")
                : page.section === "puzzles" && !page.study.puzzleActive ? qsTr("Offline puzzles")
                : page.study.title
            color: page.colors.text
            font.pixelSize: page.wide ? 40 : 30
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: page.study.message || page.game.storageMessage
            color: page.section === "puzzles" && page.study.puzzleSolved ? page.colors.accent : "#ffc4bc"
            wrapMode: Text.Wrap
        }

        ColumnLayout {
            visible: page.section === "library"
            Layout.fillWidth: true
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                ActionButton {
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    text: qsTr("Import PGN")
                    onClicked: openPgn.open()
                }
                ActionButton {
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    text: qsTr("Paste PGN")
                    onClicked: paste.open()
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !page.study.games.length
                text: qsTr("Finished and paused games appear here.")
                color: page.colors.muted
                wrapMode: Text.Wrap
            }
            Repeater {
                model: page.study.games
                Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: savedRow.implicitHeight + 20
                    color: page.colors.panel
                    radius: 11
                    border.color: page.colors.rule
                    RowLayout {
                        id: savedRow
                        anchors.fill: parent
                        anchors.margins: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 3
                            Label {
                                Layout.fillWidth: true
                                text: modelData.title
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("%1 · %2 moves").arg(modelData.summary).arg(modelData.plies)
                                color: page.colors.muted
                                wrapMode: Text.Wrap
                            }
                            Label {
                                visible: !!modelData.updated
                                Layout.fillWidth: true
                                text: Qt.formatDateTime(new Date(modelData.updated), "yyyy-MM-dd hh:mm")
                                color: page.colors.muted
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        ActionButton {
                            paletteColors: page.colors
                            visible: modelData.resumable
                            leftPadding: 8
                            rightPadding: 8
                            text: qsTr("Continue")
                            onClicked: if (page.game.resumeSaved(modelData.id)) page.study.refreshLibrary()
                        }
                        ActionButton {
                            paletteColors: page.colors
                            leftPadding: 8
                            rightPadding: 8
                            text: qsTr("Review")
                            onClicked: if (page.study.openGame(modelData.id)) page.show("analysis")
                        }
                    }
                }
            }
        }

        ColumnLayout {
            id: puzzleList
            Layout.fillWidth: true
            visible: page.section === "puzzles" && !page.study.puzzleActive
            readonly property var visiblePuzzles: page.study.puzzles.filter(function(entry) {
                return puzzleFilter.currentIndex === 0 || entry.group === puzzleFilter.currentIndex
            })
            ComboBox {
                id: puzzleFilter
                Layout.fillWidth: true
                Layout.minimumHeight: 44
                Accessible.name: qsTr("Puzzle category")
                model: [qsTr("All puzzles"), qsTr("Mate in one"), qsTr("Mate in two"), qsTr("Tactics"), qsTr("Your games")]
            }
            Label {
                Layout.fillWidth: true
                visible: !puzzleList.visiblePuzzles.length
                text: qsTr("Misses and blunders from saved practice games appear here.")
                color: page.colors.muted
                wrapMode: Text.Wrap
            }
            Repeater {
                model: puzzleList.visiblePuzzles
                delegate: ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 52
                    text: (modelData.solved ? "✓  " : "") + modelData.title
                    Accessible.description: modelData.category
                    background: Rectangle {
                        color: parent.hovered ? page.colors.raised : page.colors.panel
                        border.color: parent.visualFocus ? page.colors.accent : page.colors.rule
                        radius: 8
                    }
                    contentItem: RowLayout {
                        Label { Layout.fillWidth: true; text: modelData.title; elide: Text.ElideRight }
                        Label { text: modelData.category; color: page.colors.muted; font.pixelSize: 13 }
                        Label { visible: modelData.solved; text: "✓"; color: page.colors.accent }
                    }
                    onClicked: if (page.study.openPuzzle(modelData.id)) page.contentItem.contentY = 0
                }
            }
        }

        GridLayout {
            id: reviewLayout
            visible: page.section === "analysis" || (page.section === "puzzles" && page.study.puzzleActive)
            Layout.fillWidth: true
            columns: page.wide ? 2 : 1
            columnSpacing: 14
            rowSpacing: 12
            ChessBoard {
                objectName: "studyBoard"
                readonly property real sideLength: Math.min(page.wide ? page.bodyWidth * 0.62 : page.bodyWidth,
                                                            page.width > page.height ? Math.max(220, page.height - 155) : 640)
                Layout.minimumWidth: sideLength
                Layout.maximumWidth: sideLength
                Layout.minimumHeight: sideLength
                Layout.maximumHeight: sideLength
                Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
                paletteColors: page.colors
                cells: page.study.cells
                pieceSet: page.game.settings.pieceSet
                playable: !page.study.puzzleSolved
                onSquareChosen: function(square) { page.study.selectSquare(square) }
            }
            ColumnLayout {
                visible: page.section === "analysis" && !page.study.editing
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        text: "‹"
                        Accessible.name: qsTr("Previous move")
                        enabled: page.study.ply > 0
                        onClicked: page.study.seek(page.study.ply - 1)
                    }
                    Label {
                        text: qsTr("%1 / %2").arg(page.study.ply).arg(page.study.moves.length)
                        color: page.colors.muted
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        text: "›"
                        Accessible.name: qsTr("Next move")
                        enabled: page.study.ply < page.study.moves.length
                        onClicked: page.study.seek(page.study.ply + 1)
                    }
                }
                ActionButton {
                    Layout.fillWidth: true
                    visible: page.study.variation
                    paletteColors: page.colors
                    text: qsTr("Return to original game")
                    onClicked: page.study.returnToGame()
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(190, count * 34)
                    visible: count > 0
                    clip: true
                    model: page.study.moves
                    ScrollBar.vertical: ScrollBar {}
                    delegate: ItemDelegate {
                        required property int index
                        required property string modelData
                        width: ListView.view.width
                        height: 34
                        text: (index + 1) + "   " + modelData
                        highlighted: page.study.ply === index + 1
                        palette.highlight: page.colors.accent
                        palette.highlightedText: page.colors.ink
                        onClicked: page.study.seek(index + 1)
                    }
                }
                Switch {
                    objectName: "analysisEngineSwitch"
                    Layout.fillWidth: true
                    Layout.minimumHeight: 44
                    text: qsTr("Engine lines")
                    checked: page.study.analysisEnabled
                    onToggled: page.study.setAnalysisEnabled(checked)
                }
                Label {
                    Layout.fillWidth: true
                    visible: page.study.analysisEnabled
                    text: page.study.analysing ? qsTr("Analysing position…")
                          : page.study.analysisLines.length ? qsTr("Positive scores favour White.")
                          : qsTr("No lines available for this position.")
                    color: page.colors.muted
                    wrapMode: Text.Wrap
                }
                Repeater {
                    model: page.study.analysisLines
                    delegate: ItemDelegate {
                        required property int index
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: Math.max(46, contentItem.implicitHeight + 16)
                        Accessible.name: modelData.score + " " + modelData.line
                        background: Rectangle {
                            radius: 8
                            color: parent.hovered ? page.colors.raised : page.colors.panel
                            border.color: parent.visualFocus ? page.colors.accent : page.colors.rule
                        }
                        contentItem: RowLayout {
                            Label {
                                text: modelData.score
                                color: page.colors.accent
                                font.weight: Font.DemiBold
                            }
                            Label {
                                text: modelData.line
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                            }
                        }
                        onClicked: page.study.playSuggestion(index)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        text: qsTr("Load FEN")
                        onClicked: { fenText.text = page.study.fen; fenDialog.open() }
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        text: qsTr("Export PGN")
                        onClicked: savePgn.open()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        objectName: "editPositionButton"
                        Layout.fillWidth: true
                        paletteColors: page.colors
                        text: qsTr("Edit position")
                        onClicked: page.study.editPosition()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        paletteColors: page.colors
                        text: qsTr("New board")
                        onClicked: page.study.newBoard()
                    }
                }
            }
            ColumnLayout {
                id: editor
                property int selectedPiece: 0
                visible: page.section === "analysis" && page.study.editing
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                onVisibleChanged: if (visible) selectedPiece = 0
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Choose a piece, then tap a square.")
                    color: page.colors.muted
                    wrapMode: Text.Wrap
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 6
                    columnSpacing: 4
                    rowSpacing: 4
                    uniformCellWidths: true
                    Repeater {
                        model: 12
                        ToolButton {
                            id: tool
                            required property int index
                            Layout.fillWidth: true
                            Layout.preferredHeight: 42
                            Layout.minimumWidth: 0
                            Accessible.name: qsTr("%1 %2").arg(index < 6 ? qsTr("White") : qsTr("Black"))
                                .arg([qsTr("pawn"), qsTr("knight"), qsTr("bishop"), qsTr("rook"), qsTr("queen"), qsTr("king")][index % 6])
                            background: Rectangle {
                                radius: 8
                                color: tool.index === editor.selectedPiece ? page.colors.raised : page.colors.panel
                                border.color: tool.index === editor.selectedPiece || tool.visualFocus
                                    ? page.colors.accent : page.colors.rule
                            }
                            contentItem: Item {
                                PieceImage {
                                    anchors.centerIn: parent
                                    width: Math.min(32, parent.width)
                                    height: width
                                    pieceSet: page.game.settings.pieceSet
                                    piece: (tool.index < 6 ? "w" : "b") + "pnbrqk"[tool.index % 6]
                                }
                            }
                            onClicked: {
                                editor.selectedPiece = index
                                page.study.setSetupPiece(index)
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        primary: editor.selectedPiece === -1
                        paletteColors: page.colors
                        text: qsTr("Eraser")
                        onClicked: {
                            editor.selectedPiece = -1
                            page.study.setSetupPiece(-1)
                        }
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        paletteColors: page.colors
                        text: qsTr("Clear board")
                        onClicked: page.study.clearSetup()
                    }
                }
                Switch {
                    Layout.fillWidth: true
                    text: qsTr("Black to move")
                    checked: page.study.setupBlack
                    onToggled: page.study.setSetupSide(checked)
                }
                Label { text: qsTr("Castling rights"); color: page.colors.muted }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    Repeater {
                        model: [qsTr("White O-O"), qsTr("White O-O-O"), qsTr("Black O-O"), qsTr("Black O-O-O")]
                        CheckBox {
                            required property int index
                            required property string modelData
                            text: modelData
                            checked: !!(page.study.setupCastling & (1 << index))
                            onToggled: page.study.setSetupCastling(index, checked)
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        paletteColors: page.colors
                        text: qsTr("Cancel")
                        onClicked: page.study.cancelSetup()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        primary: true
                        paletteColors: page.colors
                        text: qsTr("Use position")
                        onClicked: page.study.applySetup()
                    }
                }
            }
            ColumnLayout {
                visible: page.section === "puzzles"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Label {
                    Layout.fillWidth: true
                    text: page.study.puzzlePrompt
                    color: page.colors.muted
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        paletteColors: page.colors
                        text: qsTr("Hint")
                        enabled: !page.study.puzzleSolved
                        onClicked: page.study.showHint()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        paletteColors: page.colors
                        text: qsTr("Retry")
                        onClicked: page.study.restartPuzzle()
                    }
                }
                ActionButton {
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    text: qsTr("Puzzle list")
                    onClicked: {
                        page.study.closePuzzle()
                        page.show("puzzles")
                    }
                }
            }
        }

        Item { Layout.preferredHeight: 12 }
    }

    FileDialog {
        id: openPgn
        title: qsTr("Open PGN")
        nameFilters: [qsTr("Chess games (*.pgn)"), qsTr("All files (*)")]
        onAccepted: if (page.study.importPgn(selectedFile)) page.show("analysis")
    }

    FileDialog {
        id: savePgn
        title: qsTr("Export PGN")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pgn"
        nameFilters: [qsTr("Chess games (*.pgn)")]
        onAccepted: page.study.exportPgn(selectedFile)
    }

    Dialog {
        id: paste
        title: qsTr("Paste PGN")
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(520, page.width - 24)
        standardButtons: Dialog.Ok | Dialog.Cancel
        ScrollView {
            width: parent.width
            height: Math.min(220, page.height * 0.43)
            TextArea { id: pgnText; placeholderText: qsTr("PGN moves and headers"); wrapMode: TextEdit.Wrap }
        }
        onAccepted: if (page.study.pastePgn(pgnText.text)) page.show("analysis")
    }

    Dialog {
        id: fenDialog
        title: qsTr("Load FEN")
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(520, page.width - 24)
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: fenText; width: parent.width; selectByMouse: true }
        onAccepted: page.study.loadFen(fenText.text)
    }

    Dialog {
        id: promoteDialog
        title: qsTr("Promote your pawn")
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(360, page.width - 24)
        onRejected: page.study.cancelPromotion()
        GridLayout {
            width: parent.width
            columns: 2
            Repeater {
                model: [qsTr("Queen"), qsTr("Rook"), qsTr("Bishop"), qsTr("Knight")]
                ActionButton {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    text: modelData
                    onClicked: page.study.promote(4 - index)
                }
            }
        }
    }

    Connections {
        target: page.study
        function onChanged() {
            if (page.study.promotionPending && !promoteDialog.visible)
                promoteDialog.open()
            else if (!page.study.promotionPending && promoteDialog.visible)
                promoteDialog.close()
        }
    }
}
