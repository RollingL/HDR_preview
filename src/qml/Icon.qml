import QtQuick
import QtQuick.Shapes
import "IconPaths.js" as Glyphs

Item {
    id: root

    property string name
    property color color: Theme.textBody
    property bool filled: false
    property real size: 16

    readonly property var glyph: Glyphs.shapes[name] || {}
    implicitWidth: size
    implicitHeight: size

    Shape {
        anchors.centerIn: parent
        width: 24
        height: 24
        scale: root.size / 24
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: root.filled && root.name === "star" ? 1.55 : root.glyph.width || 1.95
            fillColor: root.filled ? root.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: root.glyph.line || ""
            }
        }
        ShapePath {
            strokeWidth: -1
            fillColor: root.color
            fillRule: ShapePath.WindingFill
            PathSvg {
                path: root.glyph.solid || ""
            }
        }
    }
}
