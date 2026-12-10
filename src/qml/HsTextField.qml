import QtQuick
import QtQuick.Controls.Basic

// A single-line text box, optionally with a leading icon.
TextField {
    id: root

    property string iconName

    implicitHeight: Theme.controlHeight
    leftPadding: iconName === "" ? 10 : 31
    rightPadding: 10
    color: Theme.textPrimary
    placeholderTextColor: Theme.textSecondary
    selectionColor: Theme.accent
    selectedTextColor: Theme.inkOnAccent
    verticalAlignment: TextInput.AlignVCenter

    background: Rectangle {
        radius: Theme.radius
        color: Theme.field
        border.width: 1
        border.color: root.activeFocus ? Theme.accent : Theme.fieldLine

        Icon {
            x: 9
            anchors.verticalCenter: parent.verticalCenter
            visible: root.iconName !== ""
            name: root.iconName
            size: 14
            color: Theme.textSecondary
        }
    }
}
