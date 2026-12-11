import QtQuick
import QtQuick.Controls.Basic

// Thin progress line. With `indeterminate` a short piece slides along it.
ProgressBar {
    id: root

    implicitWidth: 160
    implicitHeight: 4

    background: Rectangle {
        radius: height / 2
        color: Theme.raised
    }

    contentItem: Item {
        clip: true

        Rectangle {
            visible: !root.indeterminate
            width: parent.width * root.visualPosition
            height: parent.height
            radius: height / 2
            color: Theme.accent
        }
        Rectangle {
            id: runner
            visible: root.indeterminate
            width: parent.width * 0.3
            height: parent.height
            radius: height / 2
            color: Theme.accent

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
