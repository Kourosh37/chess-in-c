import QtQuick

Rectangle {
    id: badge
    required property var review
    property int badgeSize: 22
    implicitWidth: Math.max(badgeSize, mark.visible ? mark.implicitWidth + 8 : 0)
    implicitHeight: badgeSize
    radius: 5
    color: ({
        neutral: "#d9dedb", book: "#ebcba5", good: "#a5c9e8", positive: "#c5e0a1", strong: "#a9dfd8",
        caution: "#f6d794", negative: "#ffc4bc"
    })[review.tone] ?? "#d9dedb"
    Accessible.role: Accessible.StaticText
    Accessible.name: review.title ?? ""

    Canvas {
        id: icon
        anchors.centerIn: parent
        width: badge.badgeSize * 0.62
        height: width
        visible: badge.review.tone === "book" || badge.review.tone === "good"
        onVisibleChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.save()
            ctx.scale(width / 20, height / 20)
            ctx.strokeStyle = "#182422"
            ctx.lineWidth = 1.8
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.beginPath()
            if (badge.review.tone === "book") {
                ctx.moveTo(10, 5)
                ctx.quadraticCurveTo(6, 2, 2, 4)
                ctx.lineTo(2, 14)
                ctx.quadraticCurveTo(6, 12, 10, 15)
                ctx.quadraticCurveTo(14, 12, 18, 14)
                ctx.lineTo(18, 4)
                ctx.quadraticCurveTo(14, 2, 10, 5)
                ctx.lineTo(10, 15)
            } else {
                ctx.arc(10, 10, 8, 0, 2 * Math.PI)
                ctx.moveTo(6, 10)
                ctx.lineTo(9, 13)
                ctx.lineTo(14, 7)
            }
            ctx.stroke()
            ctx.restore()
        }
        Connections {
            target: badge
            function onReviewChanged() { icon.requestPaint() }
        }
    }

    Text {
        id: mark
        visible: badge.review.tone !== "book" && badge.review.tone !== "good"
        anchors.centerIn: parent
        color: "#182422"
        font.pixelSize: Math.min(12, badge.badgeSize * 0.6)
        font.weight: Font.Bold
        text: badge.review.symbol ?? ""
    }
}
