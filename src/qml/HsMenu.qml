import QtQuick
import QtQuick.Controls.Basic

// Popup menu in the app's look. Use HsMenuItem for its entries.
Menu {
    id: root

    padding: 5
    overlap: 4
    // Shown on the entry that opens this menu, when it is a sub-menu.
    property string iconName
    delegate: HsMenuItem {
        iconName: subMenu && subMenu.iconName !== undefined ? subMenu.iconName : ""
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation {
                property: "opacity"
                from: 0.0
                to: 1.0
                duration: 120
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                property: "scale"
                from: 0.96
                to: 1.0
                duration: 120
                easing.type: Easing.OutCubic
            }
        }
    }

    exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1.0
            to: 0.0
            duration: 90
            easing.type: Easing.InCubic
        }
    }

    background: Rectangle {
        implicitWidth: 224
        color: Theme.raised
        radius: Theme.radius + 2
        border.width: 1
        border.color: Theme.borderStrong
    }
}
