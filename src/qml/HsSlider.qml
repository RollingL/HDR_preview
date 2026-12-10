import QtQuick
import QtQuick.Controls.Basic

// A thin slider with an amber fill.
Slider {
    id: root

    implicitHeight: 22
    implicitWidth: 120

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 3
        radius: 2
        color: Theme.pressed

        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: Theme.accent
        }
    }
    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: 13
        height: 13
        radius: 7
        color: root.pressed ? Theme.accentInk : Theme.textPrimary
    }
}
