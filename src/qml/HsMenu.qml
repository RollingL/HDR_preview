import QtQuick
import QtQuick.Controls.Basic

// Popup menu in the app's look. Use HsMenuItem for its entries.
Menu {
    id: root

    padding: 5
    overlap: 4
    delegate: HsMenuItem {}

    background: Rectangle {
        implicitWidth: 220
        color: Theme.raised
        radius: Theme.radius
        border.width: 1
        border.color: Theme.fieldLine
    }
}
