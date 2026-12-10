import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Dialog frame in the app's look: title, content, and a row of buttons on the
// right. Set `acceptText` to "" to leave out the confirming button.
Dialog {
    id: root

    property string acceptText: "确定"
    property string rejectText: "取消"
    property bool acceptEnabled: true

    anchors.centerIn: Overlay.overlay
    modal: true
    padding: 20
    topPadding: 12

    Overlay.modal: Rectangle {
        color: "#99000000"
    }

    background: Rectangle {
        color: Theme.panel
        radius: Theme.radius + 2
        border.width: 1
        border.color: Theme.fieldLine
    }

    header: Text {
        visible: root.title !== ""
        text: root.title
        color: Theme.textPrimary
        font.pixelSize: 15
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        leftPadding: 20
        rightPadding: 20
        topPadding: 18
    }

    footer: Item {
        implicitHeight: 56

        RowLayout {
            anchors.right: parent.right
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -4
            spacing: 8

            HsButton {
                text: root.rejectText
                onClicked: root.reject()
            }
            HsButton {
                visible: root.acceptText !== ""
                kind: "primary"
                text: root.acceptText
                enabled: root.acceptEnabled
                onClicked: root.accept()
            }
        }
    }
}
