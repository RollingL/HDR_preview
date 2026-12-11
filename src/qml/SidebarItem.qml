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

    implicitHeight: 34
    radius: Theme.radius
    color: selected ? Theme.raised : mouse.containsMouse ? Theme.hover : "transparent"

    // Marks the current place, at the sidebar's very edge.
    Rectangle {
        visible: root.selected
        x: -10
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: parent.height - 10
        radius: 2
        color: Theme.accent
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10 + root.depth * 14
        anchors.rightMargin: 10
        spacing: 10

        Icon {
            visible: root.iconName !== ""
            name: root.iconName
            color: root.selected ? Theme.accent : root.ink
        }
        Item {
            visible: root.swatch.a > 0
            implicitWidth: 16
            implicitHeight: 16
            Rectangle {
                anchors.centerIn: parent
                width: 10
                height: 10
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
            text: root.trailing
            color: Theme.textSecondary
        }
        // Opens and closes the rows below this one.
        Icon {
            visible: root.expandable
            name: "forward"
            rotation: root.expanded ? 90 : 0
            size: 11
            color: Theme.textSecondary
        }
    }

    ToolTip.visible: tip !== "" && mouse.containsMouse
    ToolTip.delay: 600
    ToolTip.text: tip

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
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
