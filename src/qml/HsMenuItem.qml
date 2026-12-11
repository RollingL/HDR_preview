import QtQuick
import QtQuick.Controls.Basic

// One entry of an HsMenu: an icon and a label. `danger` marks actions that
// delete something.
MenuItem {
    id: root

    property bool danger: false
    property string iconName
    readonly property color ink: !enabled ? Theme.textSecondary : danger ? Theme.danger : Theme.textPrimary

    implicitHeight: 30
    leftPadding: 10
    rightPadding: 10

    contentItem: Item {
        opacity: root.enabled ? 1 : 0.55
        // Every entry keeps the icon's place, so the labels line up.
        Icon {
            id: mark
            anchors.verticalCenter: parent.verticalCenter
            name: root.iconName
            size: 15
            color: root.danger && root.enabled ? Theme.danger : root.highlighted ? Theme.textPrimary : Theme.textSecondary
        }
        Text {
            anchors.left: mark.right
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: root.subMenu ? 14 : 0
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font: root.font
            elide: Text.ElideRight
            color: root.ink
        }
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
