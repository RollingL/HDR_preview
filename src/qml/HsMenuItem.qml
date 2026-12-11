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
        opacity: root.enabled ? 1 : 0.45
        // Every entry keeps the icon's place, so the labels line up.
        Icon {
            id: mark
            anchors.verticalCenter: parent.verticalCenter
            name: root.iconName
            size: 14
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
        width: 11
        height: 11
        visible: root.subMenu
        name: "forward"
        color: Theme.textSecondary
    }

    background: Rectangle {
        radius: Theme.radiusSmall
        color: root.highlighted && root.enabled ? (root.danger ? Theme.dangerSoft : Theme.pressed) : "transparent"
    }
}
