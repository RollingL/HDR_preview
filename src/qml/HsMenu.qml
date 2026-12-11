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

    background: Rectangle {
        implicitWidth: 224
        color: Theme.raised
        radius: Theme.radius + 2
        border.width: 1
        border.color: Theme.borderStrong
    }
}
