import QtQuick
import QtQuick.Controls

ComboBox {
    id: picker
    required property var colors
    property string zeroLabel: qsTr("Use time setting")
    implicitHeight: 44
    textRole: "name"
    Accessible.name: qsTr("Time control")
    model: [
        { name: picker.zeroLabel, base: 0, increment: 0 },
        { name: qsTr("Blitz · 5+3"), base: 300, increment: 3 },
        { name: qsTr("Rapid · 10+5"), base: 600, increment: 5 },
        { name: qsTr("Rapid · 15+10"), base: 900, increment: 10 }
    ]
    readonly property int baseSeconds: model[currentIndex]?.base ?? 0
    readonly property int incrementSeconds: model[currentIndex]?.increment ?? 0
    delegate: ItemDelegate {
        id: option
        required property int index
        required property var modelData
        width: ListView.view ? ListView.view.width : picker.width
        height: 44
        text: modelData.name
        highlighted: picker.highlightedIndex === index
        readonly property bool selected: highlighted || picker.currentIndex === index
        palette.text: picker.colors.text
        palette.highlight: picker.colors.accent
        palette.highlightedText: picker.colors.ink
        contentItem: Label {
            text: option.text
            color: option.selected ? picker.colors.ink : picker.colors.text
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            color: option.selected ? picker.colors.accent : option.hovered ? picker.colors.raised : picker.colors.panel
        }
    }
}
