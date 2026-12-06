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
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    function show(section) {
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

    ColumnLayout {
        width: Math.min(1080, page.availableWidth - 2 * page.gutter)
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
            Layout.fillWidth: true
            visible: page.section === "puzzles" && !page.study.puzzleActive
            Repeater {
                model: page.study.puzzles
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
                readonly property real sideLength: Math.min(page.wide ? reviewLayout.width * 0.62 : reviewLayout.width,
                                                            page.width > page.height ? Math.max(220, page.height - 155) : 640)
                Layout.preferredWidth: sideLength
                Layout.preferredHeight: sideLength
                Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
                paletteColors: page.colors
                cells: page.study.cells
                pieceSet: page.game.settings.pieceSet
                playable: !page.study.puzzleSolved
                onSquareChosen: function(square) { page.study.selectSquare(square) }
            }
            ColumnLayout {
                visible: page.section === "analysis"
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
