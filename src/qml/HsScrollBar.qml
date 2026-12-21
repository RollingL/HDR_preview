import QtQuick
import QtQuick.Controls.Basic

// Slim scroll bar that brightens softly under the mouse.
ScrollBar {
    id: root

    padding: 3
    minimumSize: 0.06

    contentItem: Rectangle {
        implicitWidth: 7
        implicitHeight: 7
        radius: 4
        color: Theme.veil(root.pressed ? 0.4 : root.hovered ? 0.26 : 0.14)
        opacity: root.policy === ScrollBar.AlwaysOn || root.size < 1 ? (root.hovered || root.pressed ? 1 : 0.85) : 0

        Behavior on color {
            ColorAnimation { duration: 120 }
        }
        Behavior on opacity {
            NumberAnimation { duration: 150 }
        }
    }
    background: Item {}
}
