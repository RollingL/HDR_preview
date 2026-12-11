import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One row in the sidebar: an icon or colour marker, a label, an optional count.
Rectangle {
    id: root

    property string text
    property string trailing
    property string iconName
    property color swatch: "transparent"
    property bool selected: false
    property bool dimmed: false
    // For rows of a tree: how deep the row sits, and whether it can be opened.
    property int depth: 0
    property bool expandable: false
    property bool expanded: false
    property string tip
    signal toggled()
    signal clicked()
    signal contextRequested()

    readonly property color ink: selected ? Theme.textPrimary : dimmed ? Theme.textSecondary : Theme.textBody

    implicitHeight: 32
    radius: Theme.radius
    color: selected ? Theme.accentSoft : mouse.containsMouse ? Theme.hover : "transparent"
    border.width: selected ? 1 : 0
    border.color: Theme.accentLine

    Behavior on color {
        ColorAnimation { duration: 110 }
    }

    // Fine vertical guide line aligning nested folders with their parent.
    Rectangle {
        visible: root.depth > 0
        x: 10 + (root.depth - 1) * 14 + 7
        y: 0
        width: 1
        height: parent.height
        color: Theme.line
    }

    // Inner amber accent bar marking the current place without clipping outside the row.
    Rectangle {
        visible: root.selected
        x: 3
        anchors.verticalCenter: parent.verticalCenter
        width: 2.5
        height: 16
        radius: 2
        color: Theme.accent
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10 + root.depth * 14
        anchors.rightMargin: 10
        spacing: 9

        Icon {
            visible: root.iconName !== ""
            name: root.iconName
            size: 15
            opacity: root.dimmed ? 0.55 : 1
            color: root.selected ? Theme.accent : Theme.textSecondary
        }
        Item {
            visible: root.swatch.a > 0
            implicitWidth: 15
            implicitHeight: 15
            Rectangle {
                anchors.centerIn: parent
                width: 9
                height: 9
                radius: 3
                color: root.swatch
            }
        }
        Text {
            Layout.fillWidth: true
            text: root.text
            elide: Text.ElideMiddle
            color: root.ink
            font.weight: root.selected ? Font.DemiBold : Font.Normal
        }
        Text {
            visible: root.trailing !== ""
            text: root.trailing
            color: root.selected ? Theme.accentInk : Theme.textSecondary
            font.family: Theme.monoFamily
            font.pixelSize: 11
        }
        // Opens and closes the rows below this one.
        Icon {
            visible: root.expandable
            name: "forward"
            rotation: root.expanded ? 90 : 0
            size: 10
            color: Theme.textSecondary

            Behavior on rotation {
                NumberAnimation { duration: 130; easing.type: Easing.OutCubic }
            }
        }
    }

    HsToolTip {
        parent: root
        visible: root.tip !== "" && mouse.containsMouse
        delay: 600
        text: root.tip
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onDoubleClicked: {
            if (root.expandable)
                root.toggled()
        }
        onClicked: event => {
            if (event.button === Qt.RightButton)
                root.contextRequested()
            else if (root.expandable && event.x > width - 30)
                root.toggled()
            else
                root.clicked()
        }
    }
}
