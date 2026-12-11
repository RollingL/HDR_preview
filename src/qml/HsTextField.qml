import QtQuick
import QtQuick.Controls.Basic

// A recessed single-line text box, optionally with a leading icon,
// a shortcut keycap hint, and an inline clear button.
TextField {
    id: root

    property string iconName
    // A shortcut shown as a small keycap at the right edge while the box is empty.
    property string shortcutHint
    // When true, shows a compact clear cross while text is present.
    property bool clearable: false
    signal cleared()

    implicitHeight: Theme.controlHeight
    leftPadding: iconName === "" ? 10 : 30
    rightPadding: clearable && text !== "" ? 28 : shortcutHint !== "" && text === "" ? 58 : 10
    color: Theme.textPrimary
    placeholderTextColor: Theme.textSecondary
    selectionColor: Theme.accent
    selectedTextColor: Theme.inkOnAccent
    verticalAlignment: TextInput.AlignVCenter

    background: Rectangle {
        radius: Theme.radius
        color: Theme.fieldDeep
        border.width: 1
        border.color: root.activeFocus ? Theme.accent : root.hovered ? Theme.borderStrong : Theme.fieldLine

        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }

        Icon {
            x: 9
            anchors.verticalCenter: parent.verticalCenter
            visible: root.iconName !== ""
            name: root.iconName
            size: 14
            color: root.activeFocus ? Theme.accent : Theme.textSecondary
        }

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            visible: root.shortcutHint !== "" && root.text === ""
            width: hint.implicitWidth + 10
            height: 20
            radius: 5
            color: Theme.raised
            border.width: 1
            border.color: Theme.fieldLine

            Text {
                id: hint
                anchors.centerIn: parent
                text: root.shortcutHint
                color: Theme.textSecondary
                font.family: Theme.monoFamily
                font.pixelSize: 10
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            visible: root.clearable && root.text !== ""
            width: 18
            height: 18
            radius: 9
            color: clearArea.containsMouse ? Theme.raised : "transparent"

            Icon {
                anchors.centerIn: parent
                name: "close"
                size: 10
                color: clearArea.containsMouse ? Theme.textPrimary : Theme.textSecondary
            }

            MouseArea {
                id: clearArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    root.text = ""
                    root.cleared()
                }
            }
        }
    }
}
