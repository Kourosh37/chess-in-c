import QtQuick

Canvas {
    id: icon
    required property string glyph
    required property color ink
    implicitWidth: 18
    implicitHeight: 18
    visible: glyph.length > 0
    Accessible.ignored: true
    onAvailableChanged: if (available) requestPaint()
    Component.onCompleted: requestPaint()
    onGlyphChanged: requestPaint()
    onInkChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    readonly property var paths: ({
        back: [[14, 4, 6, 12, 14, 20], [6, 12, 21, 12]],
        next: [[10, 4, 18, 12, 10, 20], [3, 12, 18, 12]],
        play: [[8, 4, 20, 12, 8, 20, 8, 4]],
        practice: [[4, 13, 9, 18, 20, 7], [5, 6, 11, 6]],
        shield: [[12, 3, 20, 6, 20, 12, 18, 17, 12, 21, 6, 17, 4, 12, 4, 6, 12, 3]],
        people: [[3, 20, 3, 17, 6, 14, 13, 14, 16, 17, 16, 20], [17, 14, 21, 17, 21, 20]],
        network: [[3, 8, 8, 5, 16, 5, 21, 8], [6, 12, 9, 10, 15, 10, 18, 12], [9, 16, 12, 14, 15, 16], [12, 20, 12.1, 20]],
        book: [[3, 4, 10, 4, 12, 6, 14, 4, 21, 4, 21, 19, 14, 19, 12, 21, 10, 19, 3, 19, 3, 4], [12, 6, 12, 21]],
        search: [[15, 15, 21, 21]],
        puzzle: [[4, 4, 10, 4, 10, 8, 14, 8, 14, 4, 20, 4, 20, 10, 16, 10, 16, 14, 20, 14, 20, 20, 4, 20, 4, 14, 8, 14, 8, 10, 4, 10, 4, 4]],
        settings: [[3, 6, 21, 6], [3, 12, 21, 12], [3, 18, 21, 18], [8, 3, 8, 9], [16, 9, 16, 15], [10, 15, 10, 21]],
        qr: [[3, 3, 9, 3, 9, 9, 3, 9, 3, 3], [15, 3, 21, 3, 21, 9, 15, 9, 15, 3], [3, 15, 9, 15, 9, 21, 3, 21, 3, 15], [14, 14, 14, 21, 17, 21], [17, 14, 21, 14, 21, 18, 18, 18], [21, 21, 20.9, 21]],
        link: [[10, 13, 14, 9], [8, 10, 5, 13, 4, 16, 7, 19, 10, 18, 13, 15], [11, 7, 14, 4, 17, 3, 20, 6, 19, 9, 16, 12]],
        check: [[4, 12, 9, 17, 20, 6]],
        lock: [[5, 11, 19, 11, 19, 21, 5, 21, 5, 11], [8, 11, 8, 7, 10, 4, 14, 4, 16, 7, 16, 11]],
        close: [[5, 5, 19, 19], [19, 5, 5, 19]],
        edit: [[4, 20, 5, 15, 16, 4, 20, 8, 9, 19, 4, 20], [13, 7, 17, 11]],
        chart: [[4, 4, 4, 20, 21, 20], [7, 15, 11, 11, 15, 13, 20, 6]]
    })

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.scale(width / 24, height / 24)
        ctx.strokeStyle = ink
        ctx.lineWidth = 1.8
        ctx.lineCap = "round"
        ctx.lineJoin = "round"
        const lines = paths[glyph] || []
        for (const line of lines) {
            ctx.beginPath()
            ctx.moveTo(line[0], line[1])
            for (let i = 2; i < line.length; i += 2)
                ctx.lineTo(line[i], line[i + 1])
            ctx.stroke()
        }
        const circles = glyph === "search" ? [[10, 10, 6.5]]
            : glyph === "people" ? [[9.5, 7.5, 3.5], [17, 8, 2.5]] : []
        for (const circle of circles) {
            ctx.beginPath()
            ctx.arc(circle[0], circle[1], circle[2], 0, 2 * Math.PI)
            ctx.stroke()
        }
    }
}
