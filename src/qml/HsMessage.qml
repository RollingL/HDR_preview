import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A question or a result in the app's look: one line that says it, an
// optional explanation, and an optional list of details (e.g. files that
// could not be handled). Without `rejectText` there is only one button.
HsDialog {
    id: root

    property string text
    property string informativeText
    property string detailedText
    // Marks a confirming button that deletes something.
    property bool danger: false

    width: Math.min(460, Overlay.overlay ? Overlay.overlay.width - 80 : 460)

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
                visible: root.rejectText !== ""
                text: root.rejectText
                onClicked: root.reject()
            }
            HsButton {
                kind: root.danger ? "danger" : "primary"
                text: root.acceptText
                onClicked: root.accept()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textPrimary
            lineHeight: 1.3
            text: root.text
        }
        Text {
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            font.pixelSize: 12
            lineHeight: 1.35
            text: root.informativeText
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(160, details.implicitHeight + 16)
            visible: root.detailedText !== ""
            clip: true
            background: Rectangle {
                radius: Theme.radiusSmall
                color: Theme.fieldDeep
                border.width: 1
                border.color: Theme.line
            }
            TextArea {
                id: details
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                color: Theme.textBody
                font.family: Theme.monoFamily
                font.pixelSize: 12
                text: root.detailedText
                background: null
            }
        }
    }
}
