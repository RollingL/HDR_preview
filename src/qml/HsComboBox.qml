import QtQuick
import QtQuick.Controls.Basic

// A drop-down styled like HsButton. `active` tints it when it narrows the list.
ComboBox {
    id: root

    property bool active: false

    implicitHeight: Theme.controlHeight
    leftPadding: 12
    rightPadding: 28

    contentItem: Text {
        text: root.displayText
        font: root.font
        color: !root.enabled ? Theme.textSecondary : root.active ? Theme.accentInk : Theme.textBody
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Icon {
        x: root.width - width - 9
        anchors.verticalCenter: parent.verticalCenter
        name: "forward"
        rotation: 90
        size: 11
        color: root.active ? Theme.accentInk : Theme.textSecondary
    }
    background: Rectangle {
        radius: Theme.radius
        color: root.active ? Theme.accentSoft : root.hovered ? Theme.raised : Theme.field
        border.width: root.visualFocus || root.active ? 1 : 0
        border.color: root.visualFocus ? Theme.accent : root.active ? Theme.accentLine : Theme.fieldLine
    }
}
