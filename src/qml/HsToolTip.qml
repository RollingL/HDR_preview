import QtQuick
import QtQuick.Controls.Basic

// Rounded dark-glass tooltip matching the Obsidian Amber surface hierarchy,
// replacing Qt Basic's square stock tooltips.
ToolTip {
    id: root

    // On the preview page: keep the dark colours in the light mode too.
    property bool night: false
    readonly property ColorSet tone: night ? Theme.night : Theme

    delay: 500
    timeout: 6000
    margins: 8
    padding: 6
    leftPadding: 10
    rightPadding: 10

    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0.0
            to: 1.0
            duration: 110
            easing.type: Easing.OutCubic
        }
    }

    exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1.0
            to: 0.0
            duration: 85
            easing.type: Easing.InCubic
        }
    }

    contentItem: Text {
        text: root.text
        font.pixelSize: 12
        color: root.tone.textPrimary
    }

    background: Rectangle {
        radius: Theme.radiusSmall
        color: root.tone.raised
        border.width: 1
        border.color: root.tone.borderStrong
    }
}
