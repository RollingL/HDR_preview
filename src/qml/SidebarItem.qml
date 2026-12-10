import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One row in the sidebar: a label, an optional count, and a selected state.
Rectangle {
    id: root

    property string text
    property string trailing
    property bool selected: false
    property bool dimmed: false
    signal clicked()
    signal contextRequested()

    implicitHeight: 30
    radius: Theme.radius
    color: selected ? Theme.accentSoft : mouse.containsMouse ? Theme.hover : "transparent"

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 8

        Label {
            Layout.fillWidth: true
            text: root.text
            elide: Text.ElideMiddle
            color: root.dimmed ? Theme.textSecondary : Theme.textPrimary
        }
        Label {
            text: root.trailing
            color: Theme.textSecondary
            font.pixelSize: 12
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
