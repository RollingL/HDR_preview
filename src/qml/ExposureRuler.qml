import QtQuick

// Exposure as a ruler, like a camera's light meter: ticks every half stop,
// a marker at the current value. Drag or click to set; double-click for 0.
Item {
    id: root

    property real value: 0
    property real from: -10
    property real to: 10
    signal moved(real value)

    readonly property real inset: 8

    implicitHeight: 30
    implicitWidth: 320

    function valueAt(x) {
        const t = Math.max(0, Math.min(1, (x - inset) / (width - 2 * inset)))
        return Math.round((from + t * (to - from)) * 20) / 20
    }
    function positionOf(v) {
        return inset + (v - from) / (to - from) * (width - 2 * inset)
    }

    Repeater {
        model: 41
        Rectangle {
            required property int index
            readonly property bool major: index % 10 === 0
            x: Math.round(root.positionOf(root.from + index * 0.5))
            y: root.height - height
            width: 1
            height: major ? 12 : index % 2 === 0 ? 8 : 5
            color: major ? Theme.textBody : "#6e6e6e"
        }
    }
    Repeater {
        model: [-10, -5, 0, 5, 10]
        Text {
            required property int modelData
            x: root.positionOf(modelData) - width / 2
            y: 0
            text: (modelData > 0 ? "+" : modelData < 0 ? "−" : "") + Math.abs(modelData)
            color: Theme.textSecondary
            font.pixelSize: 10
        }
    }
    Rectangle {
        x: root.positionOf(Math.max(root.from, Math.min(root.to, root.value))) - 1
        y: root.height - height + 2
        width: 3
        height: 20
        radius: 2
        color: Theme.accent
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.SizeHorCursor
        onPressed: event => root.moved(root.valueAt(event.x))
        onPositionChanged: event => root.moved(root.valueAt(event.x))
        onDoubleClicked: root.moved(0)
    }
}
