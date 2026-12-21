import QtQuick

// Exposure as an optical light-meter ruler: ticks every half stop, an active
// range ribbon from 0 EV to the current stop, and a glowing needle.
// Drag or click to set; double-click to reset to 0 EV.
Item {
    id: root

    property real value: 0
    property real from: -10
    property real to: 10
    signal moved(real value)

    readonly property real inset: 9
    readonly property real clamped: Math.max(from, Math.min(to, value))
    readonly property real zeroX: positionOf(0)
    readonly property real valueX: positionOf(clamped)
    readonly property bool dragging: rulerMouse.pressed

    implicitHeight: 28
    implicitWidth: 320

    function valueAt(x) {
        const t = Math.max(0, Math.min(1, (x - inset) / Math.max(1, width - 2 * inset)))
        return Math.round((from + t * (to - from)) * 20) / 20
    }
    function positionOf(v) {
        return inset + (v - from) / (to - from) * (width - 2 * inset)
    }

    // Active exposure ribbon extending from 0 EV to the current value.
    Rectangle {
        visible: Math.abs(root.clamped) > 0.04
        x: Math.min(root.zeroX, root.valueX)
        y: root.height - 10
        width: Math.abs(root.valueX - root.zeroX)
        height: 10
        color: Theme.night.accentSoft
    }
    Rectangle {
        visible: Math.abs(root.clamped) > 0.04
        x: Math.min(root.zeroX, root.valueX)
        y: root.height - 2
        width: Math.abs(root.valueX - root.zeroX)
        height: 2
        radius: 1
        color: Theme.night.accent
    }

    // Half-stop, whole-stop, 5-EV major, and bright 0-EV anchor ticks.
    Repeater {
        model: 41
        Rectangle {
            required property int index
            readonly property bool isZero: index === 20
            readonly property bool major: index % 10 === 0
            readonly property bool whole: index % 2 === 0
            x: Math.round(root.positionOf(root.from + index * 0.5))
            y: root.height - height
            width: isZero ? 1.5 : 1
            height: major ? 11 : whole ? 7.5 : 4.5
            color: Theme.night.veil(isZero ? 0.78 : major ? 0.46 : whole ? 0.26 : 0.14)
        }
    }

    Repeater {
        model: [-10, -5, 0, 5, 10]
        Text {
            required property int modelData
            x: root.positionOf(modelData) - width / 2
            y: 0
            text: (modelData > 0 ? "+" : modelData < 0 ? "−" : "") + Math.abs(modelData)
            color: modelData === 0 ? Theme.night.textBody : Theme.night.textSecondary
            font.family: Theme.monoFamily
            font.pixelSize: 10
        }
    }

    // Soft optical glow behind the current EV needle.
    Rectangle {
        x: root.valueX - 3.5
        y: root.height - height + 1
        width: 7
        height: 19
        radius: 3.5
        color: Theme.night.accentGlow
    }
    Rectangle {
        x: root.valueX - 1.5
        y: root.height - height + 1
        width: 3
        height: 18
        radius: 1.5
        color: Theme.night.sun
    }

    // Live EV callout pill floating above the bottom dock while dragging the ruler.
    Rectangle {
        id: evBubble
        z: 10
        width: evBubbleText.implicitWidth + 16
        height: 24
        x: Math.max(0, Math.min(root.width - width, root.valueX - width / 2))
        y: root.dragging ? -height - 28 : -height - 22
        radius: Theme.radiusSmall
        color: Theme.night.raised
        border.width: 1
        border.color: Theme.night.accentLine
        opacity: root.dragging ? 1 : 0
        visible: opacity > 0.01

        Behavior on opacity {
            NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
        }
        Behavior on y {
            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
        }

        Text {
            id: evBubbleText
            anchors.centerIn: parent
            text: (root.clamped >= 0 ? "+" : "−") + Math.abs(root.clamped).toFixed(2) + " EV"
            color: Theme.night.sun
            font.family: Theme.monoFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
    }

    MouseArea {
        id: rulerMouse
        anchors.fill: parent
        cursorShape: Qt.SizeHorCursor
        onPressed: event => root.moved(root.valueAt(event.x))
        onPositionChanged: event => root.moved(root.valueAt(event.x))
        onDoubleClicked: root.moved(0)
    }
}
