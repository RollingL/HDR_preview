import QtQuick
import QtQuick.Controls.Basic

// A drop-down styled like HsButton. `active` tints it when it narrows the list;
// `overlay` adapts it for floating preview HUD bars.
ComboBox {
    id: root

    property bool active: false
    property bool overlay: false

    implicitHeight: Theme.controlHeight
    leftPadding: 11
    rightPadding: 26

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
        rotation: root.popup.visible ? 270 : 90
        size: 10
        color: root.active ? Theme.accentInk : Theme.textSecondary

        Behavior on rotation {
            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
        }
    }

    delegate: ItemDelegate {
        id: entry
        required property var modelData
        required property int index

        width: ListView.view ? ListView.view.width : implicitWidth
        implicitHeight: 30
        leftPadding: 10
        rightPadding: 10

        contentItem: Row {
            spacing: 8
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 4
                height: 4
                radius: 2
                color: Theme.accent
                opacity: root.currentIndex === entry.index ? 1 : 0
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, entry.width - 32)
                text: root.textRole ? entry.modelData[root.textRole] : entry.modelData
                font: root.font
                color: root.currentIndex === entry.index ? Theme.accentInk : Theme.textPrimary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        background: Rectangle {
            radius: Theme.radiusSmall
            color: entry.hovered || root.highlightedIndex === entry.index ? Theme.pressed
                : root.currentIndex === entry.index ? Theme.accentSoft : "transparent"
        }
    }

    popup: Popup {
        y: root.height + 5
        width: Math.max(root.width, 132)
        padding: 5
        implicitHeight: Math.min(contentItem.implicitHeight + 10, 320)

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
                    from: 0.97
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

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.delegateModel
            currentIndex: root.highlightedIndex
            spacing: 2
            ScrollBar.vertical: HsScrollBar {}
        }

        background: Rectangle {
            radius: Theme.radius + 2
            color: Theme.raised
            border.width: 1
            border.color: Theme.borderStrong
        }
    }

    background: Rectangle {
        radius: Theme.radius
        color: root.active ? Theme.accentSoft
            : root.overlay ? (root.hovered ? Theme.overlayControlHover : Theme.overlayControl)
            : root.hovered ? Theme.raised : Theme.field
        border.width: 1
        border.color: root.visualFocus ? Theme.accent
            : root.active ? Theme.accentLine
            : root.overlay ? Theme.overlayBorder
            : root.hovered ? Theme.borderStrong : Theme.fieldLine

        Behavior on color {
            ColorAnimation { duration: 110 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }
    }
}
