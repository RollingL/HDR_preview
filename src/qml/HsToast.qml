import QtQuick
import QtQuick.Layouts

// Non-blocking floating confirmation pill (copy feedback, pane reset, quick actions).
// Mouse-transparent so it never interrupts browsing or dragging.
Item {
    id: root

    property string message: ""
    property string iconName: "check"
    property color accentColor: Theme.night.good
    property int duration: 1650
    property bool active: false

    function show(text, icon, color) {
        message = text
        iconName = icon !== undefined && icon !== "" ? icon : "check"
        accentColor = color !== undefined ? color : Theme.night.good
        active = true
        hideTimer.restart()
    }

    function hide() {
        hideTimer.stop()
        active = false
    }

    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight
    visible: pill.opacity > 0.01
    enabled: false

    Timer {
        id: hideTimer
        interval: root.duration
        onTriggered: root.active = false
    }

    Rectangle {
        id: pill
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.active ? 0 : 10
        opacity: root.active ? 1 : 0
        implicitWidth: contentRow.implicitWidth + 24
        implicitHeight: 34
        radius: 10
        color: Theme.night.overlay
        border.width: 1
        border.color: Theme.night.borderStrong

        Behavior on opacity {
            NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
        }
        Behavior on y {
            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
        }

        RowLayout {
            id: contentRow
            anchors.centerIn: parent
            spacing: 8

            Rectangle {
                implicitWidth: 18
                implicitHeight: 18
                radius: 9
                color: Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.18)

                Icon {
                    anchors.centerIn: parent
                    name: root.iconName
                    size: 11
                    color: root.accentColor
                }
            }
            Text {
                text: root.message
                color: Theme.night.textPrimary
                font.pixelSize: 12
                font.weight: Font.Medium
            }
        }
    }
}
