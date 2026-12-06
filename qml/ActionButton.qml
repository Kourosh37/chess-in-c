import QtQuick
import QtQuick.Controls

Button {
    id: control
    required property var paletteColors
    property bool primary: false
    property bool clickSound: true

    implicitHeight: 42
    implicitWidth: Math.max(80, contentItem.implicitWidth + 32)
    leftPadding: 16
    rightPadding: 16
    hoverEnabled: true
    onClicked: if (clickSound) ApplicationWindow.window?.game?.playUiSound()
    Keys.onReturnPressed: if (enabled) clicked()
    font.pixelSize: 15
    font.weight: Font.DemiBold

    contentItem: Text {
        text: control.text
        opacity: control.enabled ? 1 : 0.48
        font: control.font
        color: control.primary ? control.paletteColors.ink : control.paletteColors.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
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
