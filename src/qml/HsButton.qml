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
    // On the preview page: keep the dark colours in the light mode too.
    property bool night: false
    readonly property ColorSet tone: night ? Theme.night : Theme
    property string iconName
    property bool iconFilled: false
    property real iconRotation: 0
    property color iconColor: contentColor
    property string tip: ""
    property int tipDelay: 500
    property bool tipEnabled: true
    readonly property color contentColor: !enabled ? root.tone.textSecondary
        : kind === "primary" || kind === "danger" ? root.tone.inkOnAccent
        : kind === "tinted" ? root.tone.accentInk
        : kind === "dangerSoft" ? root.tone.danger
        : kind === "overlay" ? root.tone.textPrimary
        : root.tone.textBody

    implicitHeight: Theme.controlHeight
    leftPadding: text === "" ? 0 : 12
    rightPadding: leftPadding
    implicitWidth: text === "" ? implicitHeight + 4 : implicitContentWidth + leftPadding + rightPadding
    font.weight: kind === "primary" || kind === "danger" ? Font.DemiBold : Font.Normal
    opacity: enabled ? 1 : 0.5

    HsToolTip {
        parent: root
        night: root.night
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
                ? (root.down ? Qt.darker(root.tone.accent, 1.12) : root.hovered ? Qt.lighter(root.tone.accent, 1.07) : root.tone.accent)
            : root.kind === "danger"
                ? (root.down ? Qt.darker(root.tone.danger, 1.14) : root.hovered ? Qt.lighter(root.tone.danger, 1.07) : root.tone.danger)
            : root.kind === "dangerSoft"
                ? (root.down ? Qt.alpha(root.tone.danger, 0.24) : root.hovered ? Qt.alpha(root.tone.danger, 0.19) : root.tone.dangerSoft)
            : root.kind === "tinted"
                ? (root.down ? Qt.alpha(root.tone.accent, 0.24) : root.hovered ? Qt.alpha(root.tone.accent, 0.2) : root.tone.accentSoft)
            : root.kind === "overlay"
                ? (root.down ? root.tone.pressed : root.hovered ? root.tone.overlayHover : root.tone.overlay)
            : root.kind === "overlayCtrl"
                ? (root.down ? root.tone.veil(0.19) : root.hovered ? root.tone.overlayControlHover : root.tone.overlayControl)
            : root.kind === "ghost"
                ? (root.down ? root.tone.pressed : root.hovered ? root.tone.hover : "transparent")
            : root.down ? root.tone.pressed : root.hovered ? root.tone.raised : root.tone.field

        border.width: root.kind === "ghost" && !root.visualFocus ? 0 : 1
        border.color: root.visualFocus ? root.tone.accent
            : root.kind === "primary" ? "transparent"
            : root.kind === "danger" ? "transparent"
            : root.kind === "dangerSoft" ? root.tone.dangerLine
            : root.kind === "tinted" ? root.tone.accentLine
            : root.kind === "overlay" || root.kind === "overlayCtrl" ? root.tone.overlayBorder
            : root.hovered ? root.tone.borderStrong : root.tone.fieldLine

        Behavior on color {
            ColorAnimation { duration: 110 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }
    }
}
