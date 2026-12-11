import QtQuick
import QtQuick.Controls.Basic

// A check box in the app's look.
CheckBox {
    id: root

    spacing: 7
    padding: 0

    indicator: Rectangle {
        x: root.leftPadding
        anchors.verticalCenter: parent.verticalCenter
        width: 16
        height: 16
        radius: 4
        color: root.checked ? Theme.accent : Theme.field
        border.width: root.checked ? 0 : 1
        border.color: root.hovered ? Theme.textSecondary : "#6e6e6e"
        opacity: root.enabled ? 1 : 0.5
        Text {
            anchors.centerIn: parent
            visible: root.checked
            text: "✓"
            color: Theme.inkOnAccent
            font.pixelSize: 12
            font.weight: Font.Bold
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
