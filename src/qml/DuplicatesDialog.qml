import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Finds files with identical contents and lets the user send the extra
// copies to the recycle bin. One copy of each group always stays.
HsDialog {
    id: root

    width: Math.min(900, Overlay.overlay.width - 80)
    height: Math.min(640, Overlay.overlay.height - 80)
    title: "查找重复文件"
    // The buttons live in the content, next to what they act on.
    footer: Item {
        implicitHeight: 4
    }
    onClosed: {
        files.cancel()
        files.clearDuplicates()
    }

    // Recomputed whenever the list changes.
    readonly property int marked: (files.duplicateGroups, files.markedCount())

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            text: "逐字节比较图库里的文件，内容完全一样才算重复。勾选要清理的副本，它们会被移到回收站；每组至少保留一份。"
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            HsButton {
                text: files.busy ? "取消" : "开始查找"
                onClicked: files.busy ? files.cancel() : files.findDuplicates()
            }
            HsProgressBar {
                Layout.fillWidth: true
                visible: files.busy
                value: files.progress
            }
            Label {
                Layout.fillWidth: true
                visible: !files.busy
                text: files.duplicateSummary
            }
        }

        ListView {
            id: groupList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 10
            model: files.duplicateGroups
            ScrollBar.vertical: HsScrollBar {}

            delegate: Rectangle {
                id: groupItem
                required property int index
                required property var modelData

                width: groupList.width - 12
                implicitHeight: groupColumn.implicitHeight + 16
                radius: Theme.radius
                color: Theme.raised

                ColumnLayout {
                    id: groupColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 2

                    Label {
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        text: groupItem.modelData.files.length + " 份相同的文件，每份 " + groupItem.modelData.size
                    }
                    Repeater {
                        model: groupItem.modelData.files
                        CheckBox {
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.path
                            checked: modelData.marked
                            onToggled: files.markDuplicate(groupItem.index, index, checked)
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item {
                Layout.fillWidth: true
            }
            HsButton {
                kind: "primary"
                text: "把勾选的 " + root.marked + " 个移到回收站"
                enabled: root.marked > 0 && !files.busy
                onClicked: files.trashMarkedDuplicates()
            }
            HsButton {
                text: "关闭"
                onClicked: root.close()
            }
        }
    }
}
