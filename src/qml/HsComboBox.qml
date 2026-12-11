import QtQuick
import QtQuick.Controls.Basic

// A drop-down styled like HsButton. `active` tints it when it narrows the list.
ComboBox {
    id: root

    property bool active: false

    implicitHeight: Theme.controlHeight
    leftPadding: 12
    rightPadding: 28

    contentItem: Text {
        text: root.displayText
        font: root.font
        color: !root.enabled ? Theme.textSecondary : root.active ? Theme.accentInk : Theme.textBody
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Icon {
        x: root.width - width - 9
        anchors.verticalCenter: parent.verticalCenter
        name: "forward"
        rotation: 90
        size: 11
        color: root.active ? Theme.accentInk : Theme.textSecondary
    }
    // The list: the current entry is marked in amber, the one under the mouse is lifted.
    delegate: ItemDelegate {
        id: entry
        required property var modelData
        required property int index

        width: ListView.view ? ListView.view.width : implicitWidth
        implicitHeight: 30
        leftPadding: 10
        rightPadding: 10
        contentItem: Text {
            text: root.textRole ? entry.modelData[root.textRole] : entry.modelData
            font: root.font
            color: root.currentIndex === entry.index ? Theme.accentInk : Theme.textPrimary
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: Theme.radius - 3
            color: entry.hovered || root.highlightedIndex === entry.index ? Theme.pressed
                : root.currentIndex === entry.index ? Theme.accentSoft : "transparent"
        }
    }
    popup: Popup {
        y: root.height + 4
        width: Math.max(root.width, 120)
        padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 320)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.delegateModel
            currentIndex: root.highlightedIndex
            spacing: 1
            ScrollBar.vertical: HsScrollBar {}
        }
        background: Rectangle {
            radius: Theme.radius
            color: Theme.raised
            border.width: 1
            border.color: Theme.fieldLine
        }
    }
    background: Rectangle {
        radius: Theme.radius
        color: root.active ? Theme.accentSoft : root.hovered ? Theme.raised : Theme.field
        border.width: root.visualFocus || root.active ? 1 : 0
        border.color: root.visualFocus ? Theme.accent : root.active ? Theme.accentLine : Theme.fieldLine
    }
}
