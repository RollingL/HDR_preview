import QtQuick
import QtQuick.Controls.Basic

// A drop-down styled like HsButton. `active` tints it when it narrows the list;
// `overlay` adapts it for floating preview HUD bars.
ComboBox {
    id: root

    property bool active: false
    property bool overlay: false
    // On the preview page: keep the dark colours in the light mode too.
    property bool night: false
    readonly property ColorSet tone: night ? Theme.night : Theme

    implicitHeight: Theme.controlHeight
    leftPadding: 11
    rightPadding: 26

    contentItem: Text {
        text: root.displayText
        font: root.font
        color: !root.enabled ? root.tone.textSecondary : root.active ? root.tone.accentInk : root.tone.textBody
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Icon {
        x: root.width - width - 9
        anchors.verticalCenter: parent.verticalCenter
        name: "forward"
        rotation: root.popup.visible ? 270 : 90
        size: 10
        color: root.active ? root.tone.accentInk : root.tone.textSecondary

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
                color: root.tone.accent
                opacity: root.currentIndex === entry.index ? 1 : 0
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, entry.width - 32)
                text: root.textRole ? entry.modelData[root.textRole] : entry.modelData
                font: root.font
                color: root.currentIndex === entry.index ? root.tone.accentInk : root.tone.textPrimary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        background: Rectangle {
            radius: Theme.radiusSmall
            color: entry.hovered || root.highlightedIndex === entry.index ? root.tone.pressed
                : root.currentIndex === entry.index ? root.tone.accentSoft : "transparent"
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

        // No fade-out, for the keyboard focus: see HsDialog.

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
            color: root.tone.raised
            border.width: 1
            border.color: root.tone.borderStrong
        }
    }

    background: Rectangle {
        radius: Theme.radius
        color: root.active ? root.tone.accentSoft
            : root.overlay ? (root.hovered ? root.tone.overlayControlHover : root.tone.overlayControl)
            : root.hovered ? root.tone.raised : root.tone.field
        border.width: 1
        border.color: root.visualFocus ? root.tone.accent
            : root.active ? root.tone.accentLine
            : root.overlay ? root.tone.overlayBorder
            : root.hovered ? root.tone.borderStrong : root.tone.fieldLine

        Behavior on color {
            ColorAnimation { duration: 110 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 110 }
        }
    }
}
