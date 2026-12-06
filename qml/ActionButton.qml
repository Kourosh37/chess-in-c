import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control
    required property var paletteColors
    property bool primary: false
    property bool clickSound: true
    property string glyph: ""
    property url artwork
    readonly property color foreground: primary ? paletteColors.ink : paletteColors.text

    implicitHeight: 42
    implicitWidth: Math.max(80, contentItem.implicitWidth + leftPadding + rightPadding)
    leftPadding: 16
    rightPadding: 16
    hoverEnabled: true
    onClicked: if (clickSound) ApplicationWindow.window?.game?.playUiSound()
    Keys.onReturnPressed: if (enabled) clicked()
    font.pixelSize: 15
    font.weight: Font.DemiBold

    contentItem: RowLayout {
        spacing: 5
        opacity: control.enabled ? 1 : 0.62
        Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
        Image {
            visible: control.artwork.toString().length > 0
            Layout.preferredWidth: 23
            Layout.preferredHeight: 23
            source: control.artwork
            fillMode: Image.PreserveAspectFit
            mipmap: true
        }
        MenuIcon {
            glyph: control.glyph
            ink: control.foreground
            Layout.preferredWidth: control.font.pixelSize + 1
            Layout.preferredHeight: Layout.preferredWidth
        }
        Text {
            visible: text.length > 0
            Layout.minimumWidth: 0
            Layout.preferredWidth: implicitWidth
            Layout.alignment: Qt.AlignVCenter
            text: control.text
            font: control.font
            color: control.foreground
            renderType: Text.NativeRendering
            elide: Text.ElideRight
        }
        Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
    }
    background: Rectangle {
        radius: 11
        color: control.primary
            ? (control.down ? control.paletteColors.accentPressed : control.paletteColors.accent)
            : (control.down || control.hovered ? control.paletteColors.raised : control.paletteColors.panel)
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? control.paletteColors.accent
            : control.primary ? control.paletteColors.accent : control.paletteColors.rule
        opacity: control.enabled ? 1 : 0.55
    }
}
