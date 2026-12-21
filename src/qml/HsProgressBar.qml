import QtQuick
import QtQuick.Controls.Basic

// Thin progress line. With `indeterminate` a short piece slides along it.
ProgressBar {
    id: root

    // On the preview page: keep the dark colours in the light mode too.
    property bool night: false
    readonly property ColorSet tone: night ? Theme.night : Theme

    implicitWidth: 160
    implicitHeight: 4

    background: Rectangle {
        radius: height / 2
        color: root.tone.raised
    }

    contentItem: Item {
        clip: true

        Rectangle {
            visible: !root.indeterminate
            width: parent.width * root.visualPosition
            height: parent.height
            radius: height / 2
            color: root.tone.accent
        }
        Rectangle {
            id: runner
            visible: root.indeterminate
            width: parent.width * 0.3
            height: parent.height
            radius: height / 2
            color: root.tone.accent

            XAnimator on x {
                running: root.indeterminate && root.visible
                from: -runner.width
                to: root.width
                duration: 1100
                loops: Animation.Infinite
            }
        }
    }
}
