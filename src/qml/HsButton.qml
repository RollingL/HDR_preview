import QtQuick
import QtQuick.Controls.Basic

// The app's button. kind: "plain" (default), "primary" (the main action),
// "tinted" (an active filter or state), "ghost" (no frame until hovered),
// "overlay" (floating over an image), "danger" (confirms deleting something).
Button {
    id: root

    property string kind: "plain"
    property string iconName
    property bool iconFilled: false
    property real iconRotation: 0
    property color iconColor: contentColor
    readonly property color contentColor: !enabled ? Theme.textSecondary
        : kind === "primary" || kind === "danger" ? Theme.inkOnAccent
        : kind === "tinted" ? Theme.accentInk : Theme.textBody

    implicitHeight: Theme.controlHeight
    leftPadding: text === "" ? 0 : 12
    rightPadding: leftPadding
    implicitWidth: text === "" ? implicitHeight + 6 : implicitContentWidth + leftPadding + rightPadding
    font.weight: kind === "primary" || kind === "danger" ? Font.DemiBold : Font.Normal
    opacity: enabled ? 1 : 0.55

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.iconName !== ""
                name: root.iconName
                filled: root.iconFilled
                color: root.iconColor
                rotation: root.iconRotation
                size: 15
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.text !== ""
                text: root.text
                font: root.font
                color: root.contentColor
            }
        }
    }

    background: Rectangle {
        radius: Theme.radius
        color: root.kind === "primary" ? (root.down ? Qt.darker(Theme.accent, 1.15) : root.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
            : root.kind === "danger" ? (root.down ? Qt.darker(Theme.danger, 1.15) : root.hovered ? Qt.lighter(Theme.danger, 1.08) : Theme.danger)
            : root.kind === "tinted" ? Theme.accentSoft
            : root.kind === "overlay" ? (root.hovered ? "#f0262626" : Theme.overlay)
            : root.kind === "ghost" ? (root.down ? Theme.pressed : root.hovered ? Theme.hover : "transparent")
            : root.down ? Theme.pressed : root.hovered ? Theme.raised : Theme.field
        // Frames are kept for states only: a plain button is just a filled shape.
        border.width: root.visualFocus || root.kind === "tinted" ? 1 : 0
        border.color: root.visualFocus ? Theme.accent : root.kind === "tinted" ? Theme.accentLine : Theme.fieldLine
    }
}
