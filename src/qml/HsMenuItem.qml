import QtQuick
import QtQuick.Controls.Basic

// One entry of an HsMenu. `danger` marks actions that delete something.
MenuItem {
    id: root

    property bool danger: false

    implicitHeight: 30
    leftPadding: 10
    rightPadding: 10

    contentItem: Text {
        text: root.text
        font: root.font
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
        rightPadding: root.subMenu ? 14 : 0
        color: !root.enabled ? Theme.textSecondary : root.danger ? Theme.danger : Theme.textPrimary
        opacity: root.enabled ? 1 : 0.55
    }

    arrow: Icon {
        x: root.width - width - 8
        y: (root.height - height) / 2
        width: 12
        height: 12
        visible: root.subMenu
        name: "forward"
        color: Theme.textSecondary
    }

    background: Rectangle {
        radius: Theme.radius - 3
        color: root.highlighted && root.enabled ? (root.danger ? Theme.dangerSoft : Theme.pressed) : "transparent"
    }
}
