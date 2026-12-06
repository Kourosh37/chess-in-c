import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: page
    required property var game
    required property var colors
    required property int gutter
    required property string section
    readonly property var study: game.study
    objectName: "studyViewport"
    readonly property bool wide: width >= 760 || (width >= 580 && height < 460)
    readonly property bool shortPage: height < 500
    readonly property bool playingPuzzle: section === "puzzles" && study.puzzleActive
    readonly property real bodyWidth: Math.min(1120, width - 2 * gutter)
    readonly property int titleHeight: shortPage ? 26 : 35
    readonly property bool showStatus: section === "analysis" || playingPuzzle || !!study.message || !!game.storageMessage
    readonly property int boardAreaHeight: height - 12 - 42 - titleHeight - 12 - (showStatus ? 26 : 0)
    property string previousSection: ""
    property int puzzleGroup: 0
    property int puzzleLevel: 0
    readonly property var visiblePuzzles: study.puzzles.filter(function(entry) {
        const rating = entry.rating || 0
        return (!puzzleGroup || entry.group === puzzleGroup)
            && (puzzleGroup === 4 || !puzzleLevel || (rating >= [0, 800, 1200, 1600, 2000][puzzleLevel]
                && rating < [0, 1200, 1600, 2000, 3000][puzzleLevel]))
    })

    function goBack() {
        if (playingPuzzle) {
            const id = study.puzzleId
            study.closePuzzle()
            Qt.callLater(function() {
                const index = visiblePuzzles.findIndex(entry => entry.id === id)
                if (index >= 0)
                    puzzleList.positionViewAtIndex(index, ListView.Contain)
            })
        } else if (study.editing) {
            study.cancelSetup()
        } else if (previousSection.length) {
            show(previousSection)
        } else {
            return false
        }
        return true
    }

    readonly property var progression: study.puzzles.filter(entry => !!entry.number)
    readonly property var nextStage: progression.find(entry => entry.unlocked && !entry.solved)
    readonly property int solvedStages: progression.filter(entry => entry.solved).length

    function nextPuzzle() {
        const current = progression.find(entry => entry.id === study.puzzleId)
        const next = current && progression[current.number]
        if (next && next.unlocked)
            study.openPuzzle(next.id)
        else
            goBack()
    }

    function show(section, backTo) {
        previousSection = backTo || ""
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

    }

    Component.onCompleted: show(section)
    Component.onDestruction: study.setAnalysisEnabled(false)

    ColumnLayout {
        width: page.bodyWidth
        x: Math.round((page.width - width) / 2)
        y: 6
        height: page.height - 12
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ActionButton {
                objectName: "studyLibraryTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                paletteColors: page.colors
                primary: page.section === "library"
                glyph: "book"
                text: qsTr("Library")
                onClicked: page.show("library")
            }
            ActionButton {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                paletteColors: page.colors
                primary: page.section === "analysis"
                glyph: "search"
                text: qsTr("Analysis")
                onClicked: page.show("analysis")
            }
            ActionButton {
                objectName: "studyPuzzlesTab"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                paletteColors: page.colors
                primary: page.section === "puzzles"
                glyph: "puzzle"
                text: qsTr("Puzzles")
                onClicked: page.show("puzzles")
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.preferredHeight: page.titleHeight
            text: page.section === "library" ? qsTr("Saved games")
                : page.section === "puzzles" && !page.playingPuzzle ? qsTr("Offline puzzles")
                : page.study.title
            color: page.colors.text
            font.pixelSize: page.shortPage ? 19 : 26
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Label {
            Layout.fillWidth: true
            Layout.preferredHeight: 20
            visible: page.showStatus
            text: page.study.message || page.game.storageMessage
                || (page.playingPuzzle ? qsTr("Find the best move")
                    : page.study.analysing ? qsTr("Analysing this position…")
                    : page.study.analysisEnabled ? qsTr("Use the arrows to analyse another move.")
                    : qsTr("Play a move, edit the board, or start the engine."))
            color: page.section === "puzzles" && page.study.puzzleSolved ? page.colors.accent : page.colors.muted
            elide: Text.ElideRight
        }

        ColumnLayout {
            visible: page.section === "library"
            Layout.fillWidth: true
            Layout.fillHeight: true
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
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                model: page.study.games
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width - 10
                    implicitHeight: savedRow.implicitHeight + 16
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
                            onClicked: if (page.study.openGame(modelData.id)) page.show("analysis", "library")
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.section === "puzzles" && !page.playingPuzzle
            RowLayout {
                Layout.fillWidth: true
                ChoiceBox {
                    id: puzzleFilter
                    colors: page.colors
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Accessible.name: qsTr("Puzzle category")
                    model: [qsTr("All puzzles"), qsTr("Mate in one"), qsTr("Mate in two"), qsTr("Tactics"), qsTr("Your games")]
                    currentIndex: page.puzzleGroup
                    onActivated: page.puzzleGroup = currentIndex
                }
                ChoiceBox {
                    colors: page.colors
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Accessible.name: qsTr("Puzzle difficulty")
                    model: [qsTr("Any level"), qsTr("800–1199"), qsTr("1200–1599"),
                            qsTr("1600–1999"), qsTr("2000+")]
                    enabled: page.puzzleGroup !== 4
                    currentIndex: page.puzzleLevel
                    onActivated: page.puzzleLevel = currentIndex
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !puzzleList.count
                text: page.puzzleGroup === 4 ? qsTr("Misses and blunders from saved practice games appear here.")
                                            : qsTr("No puzzles match these filters.")
                color: page.colors.muted
                wrapMode: Text.Wrap
            }
            Rectangle {
                visible: page.puzzleGroup !== 4
                Layout.fillWidth: true
                implicitHeight: progressDetails.implicitHeight + 16
                radius: 11
                color: page.colors.raised
                border.color: page.colors.rule
                RowLayout {
                    id: progressDetails
                    anchors.fill: parent
                    anchors.margins: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 5
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("%1 of %2 solved").arg(page.solvedStages).arg(page.progression.length)
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                            renderType: Text.NativeRendering
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 5
                            radius: 3
                            color: page.colors.rule
                            Rectangle {
                                width: parent.width * page.solvedStages / Math.max(1, page.progression.length)
                                height: parent.height
                                radius: parent.radius
                                color: page.colors.accent
                            }
                        }
                    }
                    ActionButton {
                        objectName: "resumePuzzlePath"
                        visible: !!page.nextStage
                        paletteColors: page.colors
                        primary: true
                        glyph: "play"
                        text: page.nextStage ? qsTr("Puzzle %1").arg(page.nextStage.number) : ""
                        implicitHeight: 36
                        onClicked: page.study.openPuzzle(page.nextStage.id)
                    }
                }
            }
            ListView {
                id: puzzleList
                objectName: "puzzleList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 5
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                model: page.visiblePuzzles
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width - 10
                    height: 44
                    text: modelData.title
                    readonly property bool locked: !!modelData.number && !modelData.unlocked
                    enabled: !locked
                    Accessible.description: locked ? qsTr("Solve the previous puzzle to unlock") : modelData.category
                    background: Rectangle {
                        color: parent.hovered ? page.colors.raised : page.colors.panel
                        border.color: parent.visualFocus ? page.colors.accent : page.colors.rule
                        radius: 8
                    }
                    contentItem: RowLayout {
                        Label {
                            visible: !!modelData.number
                            text: modelData.number ?? ""
                            font.weight: Font.DemiBold
                            color: page.colors.muted
                        }
                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: modelData.title
                            elide: Text.ElideRight
                            renderType: Text.NativeRendering
                        }
                        Label { visible: !!modelData.rating; text: modelData.rating || ""; color: page.colors.muted }
                        MenuIcon {
                            glyph: locked ? "lock" : modelData.solved ? "check" : "play"
                            ink: locked ? page.colors.muted : page.colors.accent
                        }
                    }
                    onClicked: page.study.openPuzzle(modelData.id)
                }
            }
        }

        GridLayout {
            visible: page.section === "analysis" || page.playingPuzzle
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: page.wide ? 2 : 1
            columnSpacing: 12
            rowSpacing: 6
            ChessBoard {
                objectName: "studyBoard"
                readonly property real sideLength: Math.floor(Math.max(0, Math.min(
                    page.wide ? page.bodyWidth - 224 : page.bodyWidth,
                    page.boardAreaHeight - (page.wide ? 0 : page.playingPuzzle ? 90
                        : page.study.editing ? 137 : page.shortPage ? 124 : 177))))
                Layout.minimumWidth: sideLength
                Layout.maximumWidth: sideLength
                Layout.minimumHeight: sideLength
                Layout.maximumHeight: sideLength
                Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
                paletteColors: page.colors
                cells: page.study.cells
                pieceSet: page.game.settings.pieceSet
                playable: !page.study.puzzleSolved && !page.study.puzzleWaiting
                onSquareChosen: function(square) { page.study.selectSquare(square) }
            }
            ColumnLayout {
                visible: page.section === "analysis" && !page.study.editing
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.fillHeight: true
                Layout.minimumHeight: 0
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        glyph: "back"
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
                        glyph: "next"
                        Accessible.name: qsTr("Next move")
                        enabled: page.study.ply < page.study.moves.length
                        onClicked: page.study.seek(page.study.ply + 1)
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 0
                    Layout.preferredHeight: Math.min(190, count * 34)
                    visible: count > 0 && !page.shortPage
                    clip: true
                    model: page.study.moves
                    ScrollBar.vertical: ScrollBar {}
                    delegate: ItemDelegate {
                        id: studyMove
                        required property int index
                        required property string modelData
                        width: ListView.view.width
                        height: 34
                        text: (index + 1) + "   " + modelData
                        highlighted: page.study.ply === index + 1
                        palette.highlight: page.colors.accent
                        palette.highlightedText: page.colors.ink
                        contentItem: RowLayout {
                            spacing: 6
                            Label {
                                color: studyMove.highlighted ? page.colors.ink : page.colors.muted
                                text: studyMove.index + 1
                            }
                            PieceImage {
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                                piece: page.study.movePieces[studyMove.index] ?? ""
                                pieceSet: page.game.settings.pieceSet
                                Accessible.ignored: true
                            }
                            Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                                renderType: Text.NativeRendering
                                text: studyMove.modelData
                                color: studyMove.highlighted ? page.colors.ink : page.colors.text
                            }
                        }
                        onClicked: page.study.seek(index + 1)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    uniformCellSizes: true
                    ActionButton {
                        objectName: "editPositionButton"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        implicitWidth: 75
                        leftPadding: 6
                        rightPadding: 6
                        glyph: width >= 104 ? "edit" : ""
                        text: width >= 125 ? qsTr("Edit position") : qsTr("Edit board")
                        onClicked: page.study.editPosition()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        implicitWidth: 75
                        leftPadding: 6
                        rightPadding: 6
                        glyph: width >= 78 ? "settings" : ""
                        text: qsTr("Tools")
                        onClicked: analysisTools.open()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        objectName: "studyEngineButton"
                        primary: !page.study.analysisEnabled
                        implicitWidth: 75
                        leftPadding: 6
                        rightPadding: 6
                        glyph: width >= 118 ? "chart" : ""
                        text: width >= 104 ? (page.study.analysisEnabled ? qsTr("Engine lines") : qsTr("Start engine"))
                            : (page.study.analysisEnabled ? qsTr("Lines") : qsTr("Analyse"))
                        Accessible.name: page.study.analysisEnabled ? qsTr("Engine lines") : qsTr("Start engine")
                        onClicked: {
                            page.study.setAnalysisEnabled(true)
                            engineDialog.open()
                        }
                    }
                }
                ActionButton {
                    Layout.fillWidth: true
                    visible: page.study.variation
                    implicitHeight: 32
                    paletteColors: page.colors
                    text: qsTr("Return to original game")
                    onClicked: page.study.returnToGame()
                }
                ActionButton {
                    visible: (page.wide || !page.shortPage) && page.study.analysisLines.length > 0
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    implicitHeight: 34
                    paletteColors: page.colors
                    glyph: "chart"
                    text: visible ? page.study.analysisLines[0].score + "   " + page.study.analysisLines[0].line : ""
                    Accessible.description: qsTr("Best line. Open all engine lines.")
                    onClicked: engineDialog.open()
                }
                Item { Layout.fillHeight: true; Layout.minimumHeight: 0 }
            }
            ColumnLayout {
                id: editor
                property int selectedPiece: 0
                visible: page.section === "analysis" && page.study.editing
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                onVisibleChanged: if (visible) selectedPiece = 0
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
                            Layout.preferredHeight: 32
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
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        text: qsTr("Options")
                        onClicked: setupOptions.open()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        primary: true
                        paletteColors: page.colors
                        text: qsTr("Apply")
                        onClicked: page.study.applySetup()
                    }
                }
            }
            ColumnLayout {
                visible: page.playingPuzzle
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                Label {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    verticalAlignment: Text.AlignVCenter
                    text: page.study.puzzleWaiting ? qsTr("Opponent’s reply…") : page.study.puzzlePrompt
                    color: page.colors.muted
                    elide: Text.ElideRight
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        objectName: "puzzleHintOrExplain"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        enabled: !page.study.puzzleWaiting
                        text: page.study.puzzleSolved ? qsTr("Explain") : qsTr("Hint")
                        onClicked: if (page.study.puzzleSolved) explanation.open(); else page.study.showHint()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        text: qsTr("Retry")
                        onClicked: page.study.restartPuzzle()
                    }
                    ActionButton {
                        objectName: "nextPuzzleButton"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        paletteColors: page.colors
                        primary: page.study.puzzleSolved
                        text: page.study.puzzleSolved ? qsTr("Next") : qsTr("Puzzles")
                        onClicked: if (page.study.puzzleSolved) page.nextPuzzle(); else page.goBack()
                    }
                }
            }
        }
    }

    Dialog {
        id: explanation
        title: qsTr("Puzzle solution")
        anchors.centerIn: Overlay.overlay
        modal: true
        width: Math.min(420, page.width - 24)
        standardButtons: Dialog.Close
        contentItem: Label {
            text: page.study.puzzleExplanation
            wrapMode: Text.Wrap
        }
    }

    Dialog {
        id: analysisTools
        title: qsTr("Analysis tools")
        anchors.centerIn: Overlay.overlay
        modal: true
        width: Math.min(400, page.width - 24)
        ColumnLayout {
            width: parent.width
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Load FEN")
                onClicked: { analysisTools.close(); fenText.text = page.study.fen; fenDialog.open() }
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("Export PGN")
                onClicked: { analysisTools.close(); savePgn.open() }
            }
            ActionButton {
                Layout.fillWidth: true
                paletteColors: page.colors
                text: qsTr("New board")
                onClicked: { page.study.newBoard(); analysisTools.close() }
            }
        }
    }

    Dialog {
        id: engineDialog
        title: qsTr("Engine lines")
        standardButtons: Dialog.Close
        anchors.centerIn: Overlay.overlay
        modal: true
        width: Math.min(460, page.width - 24)
        ColumnLayout {
            width: parent.width
            Switch {
                objectName: "analysisEngineSwitch"
                Layout.fillWidth: true
                text: qsTr("Engine analysis")
                checked: page.study.analysisEnabled
                onToggled: page.study.setAnalysisEnabled(checked)
            }
            Label {
                Layout.fillWidth: true
                visible: page.study.analysisEnabled
                text: page.study.analysing ? qsTr("Analysing position…")
                    : page.study.analysisLines.length ? qsTr("Select a line to try it on the board. Positive scores favour White.")
                    : qsTr("No lines available for this position.")
                color: page.colors.muted
                wrapMode: Text.Wrap
            }
            Repeater {
                model: page.study.analysisLines
                ActionButton {
                    required property int index
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    paletteColors: page.colors
                    text: (modelData.depth ? qsTr("Depth %1").arg(modelData.depth) : qsTr("Estimate"))
                        + " · " + modelData.score + "   " + modelData.line
                    Accessible.description: modelData.line
                    onClicked: { page.study.playSuggestion(index); engineDialog.close() }
                }
            }
        }
    }

    Dialog {
        id: setupOptions
        title: qsTr("Position options")
        anchors.centerIn: Overlay.overlay
        modal: true
        width: Math.min(400, page.width - 24)
        standardButtons: Dialog.Close
        ColumnLayout {
            width: parent.width
            Switch {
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
                    text: qsTr("Clear board")
                    onClicked: { page.study.clearSetup(); setupOptions.close() }
                }
                ActionButton {
                    Layout.fillWidth: true
                    paletteColors: page.colors
                    text: qsTr("Cancel edits")
                    onClicked: { page.study.cancelSetup(); setupOptions.close() }
                }
            }
        }
    }

    FileDialog {
        id: openPgn
        title: qsTr("Open PGN")
        nameFilters: [qsTr("Chess games (*.pgn)"), qsTr("All files (*)")]
        onAccepted: if (page.study.importPgn(selectedFile)) page.show("analysis", "library")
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
        onAccepted: if (page.study.pastePgn(pgnText.text)) page.show("analysis", "library")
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
