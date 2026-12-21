import QtQuick
import QtQuick.Shapes

// Optical reticle showing where a 360° view is looking: the wedge turns with
// the view and widens with the field of view. The top tick marks 0° centre.
Item {
    id: root

    property real yaw: 0          // degrees
    property real fieldOfView: 75 // degrees

    readonly property real half: Math.max(8, Math.min(85, fieldOfView / 2)) * Math.PI / 180

    implicitWidth: 58
    implicitHeight: 58

    Rectangle {
        anchors.fill: parent
        anchors.margins: 3
        radius: width / 2
        color: "#22000000"
        border.width: 1
        border.color: Theme.night.veil(0.19)
    }

    // Eight radial orientation ticks around the bezel, with a brighter 0° index at top.
    Repeater {
        model: 8
        Item {
            required property int index
            readonly property bool cardinal: index % 2 === 0
            anchors.fill: parent
            rotation: index * 45

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 3
                width: index === 0 ? 1.5 : 1
                height: index === 0 ? 5.5 : cardinal ? 4.5 : 2.5
                radius: 0.5
                color: index === 0 ? Theme.night.textPrimary : Theme.night.veil(cardinal ? 0.36 : 0.18)
            }
        }
    }

    Shape {
        anchors.fill: parent
        rotation: root.yaw
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.night.sun
            strokeWidth: 1.25
            fillColor: Theme.night.accentGlow
            joinStyle: ShapePath.RoundJoin
            startX: 29
            startY: 29
            PathLine {
                x: 29 - 22 * Math.sin(root.half)
                y: 29 - 22 * Math.cos(root.half)
            }
            PathArc {
                x: 29 + 22 * Math.sin(root.half)
                y: 29 - 22 * Math.cos(root.half)
                radiusX: 22
                radiusY: 22
            }
            PathLine {
                x: 29
                y: 29
            }
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: 5
        height: 5
        radius: 2.5
        color: Theme.night.sun
    }
}
