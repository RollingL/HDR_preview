import QtQuick
import QtQuick.Controls.Basic

// A check box in the app's look with a crisp vector check mark.
// Set `danger: true` when checking marks an item for removal.
CheckBox {
    id: root

    property bool danger: false

    spacing: 8
    padding: 0
    // Without a label the box itself still needs its room in a layout.
    implicitWidth: Math.max(16, implicitContentWidth)
    implicitHeight: Math.max(16, implicitContentHeight)

    indicator: Rectangle {
        x: root.leftPadding
        anchors.verticalCenter: parent.verticalCenter
        width: 16
        height: 16
        radius: 4
        color: root.checked ? (root.danger ? Theme.danger : Theme.accent) : Theme.fieldDeep
        border.width: root.checked ? 0 : 1
        border.color: root.visualFocus ? Theme.accent : root.hovered ? Theme.borderStrong : Theme.fieldLine
        opacity: root.enabled ? 1 : 0.45

        Behavior on color {
            ColorAnimation { duration: 110 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }

        Icon {
            anchors.centerIn: parent
            visible: root.checked
            name: "check"
            size: 11
            color: root.danger ? "#ffffff" : Theme.inkOnAccent
        }
    }

    contentItem: Text {
        leftPadding: root.text === "" ? 0 : root.indicator.width + root.spacing
        text: root.text
        color: root.enabled ? Theme.textBody : Theme.textSecondary
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideMiddle
    }
}
