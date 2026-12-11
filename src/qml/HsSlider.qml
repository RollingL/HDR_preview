import QtQuick
import QtQuick.Controls.Basic

// A slim slider with a luminous amber track fill.
Slider {
    id: root

    implicitHeight: 22
    implicitWidth: 112

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 3
        radius: 2
        color: Theme.raised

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
        width: root.pressed ? 14 : 12
        height: width
        radius: width / 2
        color: root.pressed || root.hovered ? Theme.textPrimary : "#e4e6eb"
        border.width: 1.5
        border.color: root.pressed ? Theme.accent : "#80000000"

        Behavior on width {
            NumberAnimation { duration: 90 }
        }
    }
}
