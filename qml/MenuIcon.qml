import QtQuick
import QtQuick.Shapes

Item {
    id: icon
    required property string glyph
    required property color ink
    implicitWidth: 18
    implicitHeight: 18
    visible: glyph.length > 0
    Accessible.ignored: true

    readonly property var paths: ({
        back: "M14 4 L6 12 14 20 M6 12 L21 12",
        next: "M10 4 L18 12 10 20 M3 12 L18 12",
        play: "M8 4 L20 12 8 20 8 4",
        practice: "M4 13 L9 18 20 7 M5 6 L11 6",
        shield: "M12 3 L20 6 20 12 18 17 12 21 6 17 4 12 4 6 12 3",
        people: "M3 20 L3 17 6 14 13 14 16 17 16 20 M17 14 L21 17 21 20 M13 7.5 a3.5 3.5 0 1 1 -7 0 a3.5 3.5 0 1 1 7 0Z M19.5 8 a2.5 2.5 0 1 1 -5 0 a2.5 2.5 0 1 1 5 0Z",
        network: "M3 8 L8 5 16 5 21 8 M6 12 L9 10 15 10 18 12 M9 16 L12 14 15 16 M12 20 L12.1 20",
        book: "M3 4 L10 4 12 6 14 4 21 4 21 19 14 19 12 21 10 19 3 19 3 4 M12 6 L12 21",
        search: "M15 15 L21 21 M16.5 10 a6.5 6.5 0 1 1 -13 0 a6.5 6.5 0 1 1 13 0Z",
        puzzle: "M4 4 L10 4 10 8 14 8 14 4 20 4 20 10 16 10 16 14 20 14 20 20 4 20 4 14 8 14 8 10 4 10 4 4",
        settings: "M3 6 L21 6 M3 12 L21 12 M3 18 L21 18 M8 3 L8 9 M16 9 L16 15 M10 15 L10 21",
        qr: "M3 3 L9 3 9 9 3 9 3 3 M15 3 L21 3 21 9 15 9 15 3 M3 15 L9 15 9 21 3 21 3 15 M14 14 L14 21 17 21 M17 14 L21 14 21 18 18 18 M21 21 L20.9 21",
        link: "M10 13 L14 9 M8 10 L5 13 4 16 7 19 10 18 13 15 M11 7 L14 4 17 3 20 6 19 9 16 12",
        check: "M4 12 L9 17 20 6",
        lock: "M5 11 L19 11 19 21 5 21 5 11 M8 11 L8 7 10 4 14 4 16 7 16 11",
        edit: "M4 20 L5 15 16 4 20 8 9 19 4 20 M13 7 L17 11",
        chart: "M4 4 L4 20 21 20 M7 15 L11 11 15 13 20 6"
    })

    Shape {
        width: 24
        height: 24
        transform: Scale { xScale: icon.width / 24; yScale: icon.height / 24 }
        ShapePath {
            strokeColor: icon.ink
            fillColor: "transparent"
            strokeWidth: 1.8
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.paths[icon.glyph] || "" }
        }
    }
}
