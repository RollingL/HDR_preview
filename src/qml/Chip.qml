import QtQuick
import QtQuick.Controls.Basic

// A small label for a tag or collection. Shows a remove cross when `removable`.
Rectangle {
    id: root

    property string text
    property bool removable: false
    property bool selected: false
    property color swatch: "transparent"
    property bool round: true
    signal clicked()
    signal removed()

    implicitHeight: 24
    implicitWidth: row.implicitWidth + 18
    radius: round ? height / 2 : Theme.radiusSmall
    border.width: 1
    border.color: selected ? Theme.accentLine : area.containsMouse ? Theme.borderStrong : Theme.fieldLine
    color: selected ? Theme.accentSoft : area.containsMouse ? Theme.raised : Theme.field

    Behavior on color {
        ColorAnimation { duration: 110 }
    }
    Behavior on border.color {
        ColorAnimation { duration: 110 }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.swatch.a > 0
            width: 8
            height: 8
            radius: 2
            color: root.swatch
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.selected ? Theme.accentInk : Theme.textBody
            font.pixelSize: 12
        }
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.removable
            name: "close"
            size: 10
            color: removeArea.containsMouse ? Theme.textPrimary : Theme.textSecondary
            MouseArea {
                id: removeArea
                anchors.fill: parent
                anchors.margins: -5
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.removed()
            }
        }
    }
}
