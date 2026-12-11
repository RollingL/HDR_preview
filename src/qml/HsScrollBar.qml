import QtQuick
import QtQuick.Controls.Basic

// Slim scroll bar that brightens under the mouse.
ScrollBar {
    id: root

    padding: 4
    minimumSize: 0.06

    contentItem: Rectangle {
        implicitWidth: 8
        implicitHeight: 8
        radius: 4
        color: root.pressed ? Theme.textSecondary : Theme.fieldLine
        opacity: root.policy === ScrollBar.AlwaysOn || root.size < 1 ? (root.hovered || root.pressed ? 1 : 0.8) : 0
    }
    background: Item {}
}
