import QtQuick

Rectangle {
    id: badge
    required property var review
    property int badgeSize: 22
    implicitWidth: Math.max(badgeSize, mark.implicitWidth + 8)
    implicitHeight: badgeSize
    radius: 5
    color: ({
        neutral: "#d9dedb", positive: "#c5e0a1", strong: "#a9dfd8",
        caution: "#f6d794", negative: "#ffc4bc"
    })[review.tone] ?? "#d9dedb"
    Accessible.role: Accessible.StaticText
    Accessible.name: review.title ?? ""

    Text {
        id: mark
        anchors.centerIn: parent
        color: "#182422"
        font.pixelSize: Math.min(12, badge.badgeSize * 0.6)
        font.weight: Font.Bold
        text: badge.review.symbol ?? ""
    }
}
