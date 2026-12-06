import QtQuick
import QtQuick.Controls

ComboBox {
    id: picker
    required property var colors
    property string optionObjectName: ""
    implicitHeight: 42

    contentItem: Label {
        leftPadding: 10
        rightPadding: picker.indicator.width + 10
        text: picker.displayText
        color: picker.enabled ? picker.colors.text : picker.colors.muted
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Label {
        x: picker.width - width - 10
        height: picker.height
        text: "⌄"
        color: picker.colors.muted
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 8
        color: picker.colors.panel
        border.color: picker.visualFocus || picker.popup.visible ? picker.colors.accent : picker.colors.rule
    }
    delegate: ItemDelegate {
        id: option
        required property int index
        required property var modelData
        objectName: picker.optionObjectName ? picker.optionObjectName + index : ""
        width: ListView.view ? ListView.view.width : picker.width
        height: 42
        text: picker.textRole ? modelData[picker.textRole] : modelData
        highlighted: picker.highlightedIndex === index
        readonly property bool selected: highlighted || picker.currentIndex === index
        contentItem: Label {
            text: option.text
            color: option.selected ? picker.colors.ink : picker.colors.text
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            color: option.selected ? picker.colors.accent : option.hovered ? picker.colors.raised : picker.colors.panel
        }
    }
}
