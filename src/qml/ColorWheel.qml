import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

// Angle is hue (red at the right, clockwise); distance is saturation.
// The spectrum never changes. Brightness just dims the disk, not its marker.
FocusScope {
    id: diskControl
    objectName: "colorWheel"
    property real hue: 0
    property real saturation: 0
    property real brightness: 1
    readonly property bool dragging: mouse.pressed
    signal moved(real h, real s)
    signal released()
    implicitWidth: 276
    implicitHeight: implicitWidth
    activeFocusOnTab: true
    Accessible.role: Accessible.Dial
    Accessible.description: "左右调色相，上下调饱和度，按住 Shift 加快"
    Accessible.name: "色相 " + Math.round(hue * 360) + "°，饱和度 " + Math.round(saturation * 100) + "%"

    Keys.onPressed: event => {
        const step = event.modifiers & Qt.ShiftModifier ? 10 : 1
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Right)
            moved((1 + hue + (event.key === Qt.Key_Right ? step : -step) / 360) % 1, saturation)
        else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            moved(hue, Math.min(1, Math.max(0, saturation + (event.key === Qt.Key_Up ? step : -step) / 100)))
        else
            return
        event.accepted = true
    }

    Repeater {
        model: 72

        Item {
            required property int index
            anchors.fill: parent
            rotation: index * 5

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 3
                height: index % 6 === 0 ? 6 : 3
                width: 1
                color: diskControl.activeFocus && index % 6 === 0 ? Theme.accent
                    : index % 6 === 0 ? Theme.textBody : Theme.textSecondary
            }
        }
    }

    Item {
        id: disk
        anchors.centerIn: parent
        width: parent.width - 28
        height: width

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeWidth: -1
                fillGradient: ConicalGradient {
                    centerX: disk.width / 2
                    centerY: disk.height / 2
                    GradientStop { position: 0; color: "#ff0000" }
                    GradientStop { position: 1 / 6; color: "#ff00ff" }
                    GradientStop { position: 2 / 6; color: "#0000ff" }
                    GradientStop { position: 3 / 6; color: "#00ffff" }
                    GradientStop { position: 4 / 6; color: "#00ff00" }
                    GradientStop { position: 5 / 6; color: "#ffff00" }
                    GradientStop { position: 1; color: "#ff0000" }
                }
                PathAngleArc {
                    centerX: disk.width / 2
                    centerY: disk.height / 2
                    radiusX: disk.width / 2
                    radiusY: radiusX
                    sweepAngle: 360
                }
            }
            ShapePath {
                strokeWidth: -1
                fillGradient: RadialGradient {
                    centerX: disk.width / 2
                    centerY: disk.height / 2
                    focalX: centerX
                    focalY: centerY
                    centerRadius: disk.width / 2
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: "#00ffffff" }
                }
                PathAngleArc {
                    centerX: disk.width / 2
                    centerY: disk.height / 2
                    radiusX: disk.width / 2
                    radiusY: radiusX
                    sweepAngle: 360
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Qt.rgba(0, 0, 0, 1 - diskControl.brightness)
            border.color: Theme.borderStrong
        }
        Rectangle {
            readonly property real angle: diskControl.hue * Math.PI * 2
            x: (parent.width * (1 + diskControl.saturation * Math.cos(angle)) - width) / 2
            y: (parent.height * (1 + diskControl.saturation * Math.sin(angle)) - height) / 2
            width: mouse.pressed ? 21 : 18
            height: width
            radius: width / 2
            color: "transparent"
            border.color: "#d9000000"
            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: "white"
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        cursorShape: Qt.CrossCursor
        preventStealing: true
        function pick(x, y) {
            const dx = x - width / 2
            const dy = y - height / 2
            const distance = Math.sqrt(dx * dx + dy * dy)
            const h = distance < 1 ? diskControl.hue : (Math.atan2(dy, dx) / (2 * Math.PI) + 1) % 1
            diskControl.moved(h, distance < 1 ? 0 : Math.min(1, 2 * distance / disk.width))
        }
        onPressed: event => {
            diskControl.forceActiveFocus(Qt.MouseFocusReason)
            pick(event.x, event.y)
        }
        onPositionChanged: event => {
            if (pressed)
                pick(event.x, event.y)
        }
        onReleased: event => {
            pick(event.x, event.y)
            diskControl.released()
        }
    }
}
