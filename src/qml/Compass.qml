import QtQuick
import QtQuick.Shapes

// Shows where a 360° view is looking: the wedge turns with the view and
// widens with the field of view. The tick at the top is the image's centre.
Item {
    id: root

    property real yaw: 0          // degrees
    property real fieldOfView: 75 // degrees

    readonly property real half: Math.max(8, Math.min(85, fieldOfView / 2)) * Math.PI / 180

    implicitWidth: 56
    implicitHeight: 56

    Rectangle {
        anchors.fill: parent
        anchors.margins: 3
        radius: width / 2
        color: "transparent"
        border.width: 1
        border.color: "#5a5a5a"
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 1
        width: 1.5
        height: 6
        color: Theme.textBody
    }
    Shape {
        anchors.fill: parent
        rotation: root.yaw
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: 1.2
            fillColor: "#47f2b84b"
            joinStyle: ShapePath.RoundJoin
            startX: 28
            startY: 28
            PathLine {
                x: 28 - 21 * Math.sin(root.half)
                y: 28 - 21 * Math.cos(root.half)
            }
            PathArc {
                x: 28 + 21 * Math.sin(root.half)
                y: 28 - 21 * Math.cos(root.half)
                radiusX: 21
                radiusY: 21
            }
            PathLine {
                x: 28
                y: 28
            }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: 4.5
        height: 4.5
        radius: 3
        color: Theme.accent
    }
}
