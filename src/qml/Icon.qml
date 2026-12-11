import QtQuick
import QtQuick.Shapes

// A small line icon, drawn from an SVG path on a 16 x 16 grid.
Item {
    id: root

    property string name
    property color color: Theme.textBody
    property bool filled: false
    property real size: 16

    readonly property var paths: ({
        "grid": "M2.5 1.5h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1z M10.5 1.5h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1z M2.5 9.5h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1z M10.5 9.5h3a1 1 0 0 1 1 1v3a1 1 0 0 1 -1 1h-3a1 1 0 0 1 -1 -1v-3a1 1 0 0 1 1 -1z",
        "star": "M8 1.8l1.9 3.9 4.3 .6 -3.1 3 .7 4.3L8 11.6l-3.8 2 .7 -4.3 -3.1 -3 4.3 -.6z",
        "clock": "M8 1.7a6.3 6.3 0 1 0 0 12.6a6.3 6.3 0 1 0 0 -12.6z M8 4.5V8l2.4 1.6",
        "people": "M5.5 3.7a2.3 2.3 0 1 0 0 4.6a2.3 2.3 0 1 0 0 -4.6z M11.3 4.8a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0 -3.6z M1.5 13c.4 -2.3 2 -3.5 4 -3.5s3.6 1.2 4 3.5 M10.6 10c1.9 -.2 3.4 .8 3.9 3",
        "folder": "M1.5 4.2c0 -.7 .5 -1.2 1.2 -1.2h3l1.4 1.6h6.2c.7 0 1.2 .5 1.2 1.2v6c0 .7 -.5 1.2 -1.2 1.2H2.7c-.7 0 -1.2 -.5 -1.2 -1.2z",
        "copies": "M3.4 2h5.2a1.4 1.4 0 0 1 1.4 1.4v5.2a1.4 1.4 0 0 1 -1.4 1.4h-5.2a1.4 1.4 0 0 1 -1.4 -1.4v-5.2a1.4 1.4 0 0 1 1.4 -1.4z M7.4 6h5.2a1.4 1.4 0 0 1 1.4 1.4v5.2a1.4 1.4 0 0 1 -1.4 1.4h-5.2a1.4 1.4 0 0 1 -1.4 -1.4v-5.2a1.4 1.4 0 0 1 1.4 -1.4z",
        "search": "M7 2.2a4.8 4.8 0 1 0 0 9.6a4.8 4.8 0 1 0 0 -9.6z M10.6 10.6L14 14",
        "back": "M9.8 3L4.8 8l5 5",
        "forward": "M6.2 3l5 5 -5 5",
        "more": "M3 7a1 1 0 1 0 0 2a1 1 0 1 0 0 -2z M8 7a1 1 0 1 0 0 2a1 1 0 1 0 0 -2z M13 7a1 1 0 1 0 0 2a1 1 0 1 0 0 -2z",
        "plus": "M8 3v10 M3 8h10",
        "close": "M4 4l8 8 M12 4l-8 8",
        "settings": "M2 4.5h7 M12 4.5h2 M2 11.5h2 M7 11.5h7 M10.5 3a1.5 1.5 0 1 0 0 3a1.5 1.5 0 1 0 0 -3z M5.5 10a1.5 1.5 0 1 0 0 3a1.5 1.5 0 1 0 0 -3z",
        "list": "M2 4h12 M2 8h12 M2 12h12",
        "small": "M3 5.5h10v5H3z",
        "large": "M1.5 3.5h13v9h-13z",
        "zoomOut": "M7 2.2a4.8 4.8 0 1 0 0 9.6a4.8 4.8 0 1 0 0 -9.6z M10.6 10.6L14 14 M5 7h4",
        "zoomIn": "M7 2.2a4.8 4.8 0 1 0 0 9.6a4.8 4.8 0 1 0 0 -9.6z M10.6 10.6L14 14 M5 7h4 M7 5v4",
        "sort": "M5 13V3 M2.5 5.5L5 3l2.5 2.5 M11 3v10 M8.5 10.5L11 13l2.5 -2.5",
        "alert": "M8 1.7a6.3 6.3 0 1 0 0 12.6a6.3 6.3 0 1 0 0 -12.6z M8 4.6v4.2 M8 11v.4",
        "cube": "M8 1.5l5.6 3.2v6.6L8 14.5 2.4 11.3V4.7z M2.4 4.7L8 8l5.6 -3.3 M8 8v6.5",
        "shared": "M4 6.2a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0 -3.6z M12 1.7a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0 -3.6z M12 10.7a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0 -3.6z M5.6 7.1l4.8 -2.7 M5.6 8.9l4.8 2.7",
        "copy": "M5.6 5h6.8a1.1 1.1 0 0 1 1.1 1.1v6.8a1.1 1.1 0 0 1 -1.1 1.1h-6.8a1.1 1.1 0 0 1 -1.1 -1.1v-6.8a1.1 1.1 0 0 1 1.1 -1.1z M2.5 10.5V3.1c0 -.6 .5 -1.1 1.1 -1.1h7.4",
        "globe": "M8 1.5a6.5 6.5 0 1 0 0 13a6.5 6.5 0 1 0 0 -13z M1.5 8h13 M8 1.5c-2.6 2 -2.6 11 0 13 M8 1.5c2.6 2 2.6 11 0 13"
    })

    implicitWidth: size
    implicitHeight: size

    Shape {
        anchors.centerIn: parent
        width: 16
        height: 16
        scale: root.size / 16
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: 1.4
            fillColor: root.filled ? root.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: root.paths[root.name] || ""
            }
        }
    }
}
