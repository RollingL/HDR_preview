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
    signal clicked()
    signal contextRequested()

    readonly property color ink: selected ? Theme.accentInk : dimmed ? Theme.textSecondary : Theme.textBody

    implicitHeight: 32
    radius: Theme.radius
    color: selected ? Theme.accentSoft : mouse.containsMouse ? Theme.hover : "transparent"

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 10

        Icon {
            visible: root.iconName !== ""
            name: root.iconName
            color: root.ink
        }
        Rectangle {
            visible: root.swatch.a > 0
            implicitWidth: 16
            implicitHeight: 12
            radius: 3
            color: root.swatch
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
            color: root.selected ? Theme.accentInk : Theme.textSecondary
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: event => {
            if (event.button === Qt.RightButton)
                root.contextRequested()
            else
                root.clicked()
        }
    }
}
