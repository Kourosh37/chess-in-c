import QtQuick
import QtQuick.Controls

ChoiceBox {
    id: picker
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
}
