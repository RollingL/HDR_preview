import QtQuick
import QtQuick.Controls.Basic

// The line between two groups of entries in an HsMenu.
MenuSeparator {
    padding: 4
    leftPadding: 8
    rightPadding: 8
    contentItem: Rectangle {
        implicitHeight: 1
        color: Theme.line
    }
}
