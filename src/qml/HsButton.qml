import QtQuick
import QtQuick.Controls.Basic

// The app's button. kind:
//   "plain"       default neutral surface button
//   "primary"     amber primary action
//   "tinted"      active filter or toggled-on state
//   "ghost"       transparent until hovered
//   "overlay"     floating obsidian glass plate over the preview canvas
//   "overlayCtrl" secondary glass control inside the preview dock
//   "danger"      solid destructive confirmation
//   "dangerSoft"  subtle destructive entry (e.g. clear data in settings)
Button {
    id: root

    property string kind: "plain"
    property string iconName
    property bool iconFilled: false
    property real iconRotation: 0
    property color iconColor: contentColor
    property string tip: ""
    property int tipDelay: 500
    property bool tipEnabled: true
    readonly property color contentColor: !enabled ? Theme.textSecondary
        : kind === "primary" || kind === "danger" ? Theme.inkOnAccent
        : kind === "tinted" ? Theme.accentInk
        : kind === "dangerSoft" ? Theme.danger
        : kind === "overlay" ? Theme.textPrimary
        : Theme.textBody

    implicitHeight: Theme.controlHeight
    leftPadding: text === "" ? 0 : 12
    rightPadding: leftPadding
    implicitWidth: text === "" ? implicitHeight + 4 : implicitContentWidth + leftPadding + rightPadding
    font.weight: kind === "primary" || kind === "danger" ? Font.DemiBold : Font.Normal
    opacity: enabled ? 1 : 0.5

    HsToolTip {
        parent: root
        visible: root.tip !== "" && root.tipEnabled && root.hovered
        delay: root.tipDelay
        text: root.tip
    }

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.iconName !== ""
                name: root.iconName
                filled: root.iconFilled
                color: root.iconColor
                rotation: root.iconRotation
                size: 14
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
        color: root.kind === "primary"
                ? (root.down ? Qt.darker(Theme.accent, 1.12) : root.hovered ? Qt.lighter(Theme.accent, 1.07) : Theme.accent)
            : root.kind === "danger"
                ? (root.down ? Qt.darker(Theme.danger, 1.14) : root.hovered ? Qt.lighter(Theme.danger, 1.07) : Theme.danger)
            : root.kind === "dangerSoft"
                ? (root.down ? Qt.alpha(Theme.danger, 0.24) : root.hovered ? Qt.alpha(Theme.danger, 0.19) : Theme.dangerSoft)
            : root.kind === "tinted"
                ? (root.down ? Qt.alpha(Theme.accent, 0.24) : root.hovered ? Qt.alpha(Theme.accent, 0.2) : Theme.accentSoft)
            : root.kind === "overlay"
                ? (root.down ? Theme.pressed : root.hovered ? Theme.overlayHover : Theme.overlay)
            : root.kind === "overlayCtrl"
                ? (root.down ? Theme.veil(0.19) : root.hovered ? Theme.overlayControlHover : Theme.overlayControl)
            : root.kind === "ghost"
                ? (root.down ? Theme.pressed : root.hovered ? Theme.hover : "transparent")
            : root.down ? Theme.pressed : root.hovered ? Theme.raised : Theme.field

        border.width: root.kind === "ghost" && !root.visualFocus ? 0 : 1
        border.color: root.visualFocus ? Theme.accent
            : root.kind === "primary" ? "transparent"
            : root.kind === "danger" ? "transparent"
            : root.kind === "dangerSoft" ? Theme.dangerLine
            : root.kind === "tinted" ? Theme.accentLine
            : root.kind === "overlay" || root.kind === "overlayCtrl" ? Theme.overlayBorder
            : root.hovered ? Theme.borderStrong : Theme.fieldLine

        Behavior on color {
            ColorAnimation { duration: 110 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }
    }
}
