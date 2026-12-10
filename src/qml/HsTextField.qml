import QtQuick
import QtQuick.Controls.Basic

// A single-line text box, optionally with a leading icon.
TextField {
    id: root

    property string iconName
    // A shortcut shown as a small keycap at the right edge while the box is empty.
    property string shortcutHint

    implicitHeight: Theme.controlHeight
    leftPadding: iconName === "" ? 10 : 31
    rightPadding: shortcutHint !== "" && text === "" ? 58 : 10
    color: Theme.textPrimary
    placeholderTextColor: Theme.textSecondary
    selectionColor: Theme.accent
    selectedTextColor: Theme.inkOnAccent
    verticalAlignment: TextInput.AlignVCenter

    background: Rectangle {
        radius: Theme.radius
        color: Theme.field
        border.width: root.activeFocus ? 1 : 0
        border.color: Theme.accent

        Icon {
            x: 9
            anchors.verticalCenter: parent.verticalCenter
            visible: root.iconName !== ""
            name: root.iconName
            size: 14
            color: Theme.textSecondary
        }
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            visible: root.shortcutHint !== "" && root.text === ""
            width: hint.implicitWidth + 10
            height: 20
            radius: 5
            color: Theme.pressed
            Text {
                id: hint
                anchors.centerIn: parent
                text: root.shortcutHint
                color: Theme.textSecondary
                font.pixelSize: 11
            }
        }
    }
}
