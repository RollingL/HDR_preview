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
    topPadding: 14

    enter: Transition {
        ParallelAnimation {
            NumberAnimation {
                property: "opacity"
                from: 0.0
                to: 1.0
                duration: 140
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                property: "scale"
                from: 0.96
                to: 1.0
                duration: 140
                easing.type: Easing.OutCubic
            }
        }
    }

    // No fade-out: Qt hands the keyboard back to where it was before the dialog
    // only once an exit transition has ended, taking it from whatever the user
    // (or the preview that opened meanwhile) focused in between.

    Overlay.modal: Rectangle {
        color: Theme.dark ? "#aa000000" : "#70000000"
    }

    background: Rectangle {
        color: Theme.panelAlt
        radius: Theme.radiusLarge
        border.width: 1
        border.color: Theme.borderStrong
    }

    header: Item {
        visible: root.title !== ""
        implicitHeight: visible ? headerText.implicitHeight + 28 : 0

        Text {
            id: headerText
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 2
            text: root.title
            color: Theme.textPrimary
            font.pixelSize: 15
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
    }

    footer: Item {
        implicitHeight: 56

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.line
        }

        RowLayout {
            anchors.right: parent.right
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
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
