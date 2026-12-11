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
    // Double-clicking a file asks for its preview.
    signal openRequested(var assetId)
    // Set before closing to make room for the preview: the list stays.
    property bool keepResults: false
    onClosed: {
        if (keepResults) {
            keepResults = false
            return
        }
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
            text: "逐字节比较图库里的文件，内容完全一样才算重复，公用素材里的文件不参与比较。勾选要清理的副本，它们会被移到回收站；每组至少保留一份。双击路径可以打开预览。"
        }

        RowLayout {
            Layout.fillWidth: true
            visible: files.busy || files.duplicateGroups.length > 0
            spacing: 10
            HsButton {
                // With groups to go through, searching again is the lesser action
                // and sits up here. With nothing found, the button stays in the middle.
                visible: files.busy || files.duplicateGroups.length > 0
                kind: files.busy ? "plain" : "primary"
                iconName: files.busy ? "" : "search"
                text: files.busy ? "取消" : "重新查找"
                onClicked: files.busy ? files.cancel() : files.findDuplicates()
            }
            HsProgressBar {
                Layout.fillWidth: true
                visible: files.busy
                value: files.progress
            }
            Label {
                Layout.fillWidth: true
                visible: !files.busy && files.duplicateGroups.length > 0
                text: files.duplicateSummary
            }
        }

        // Before the first search, and after one that found nothing: one large
        // button in the middle, with the outcome under it.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !files.busy && files.duplicateGroups.length === 0
            Column {
                anchors.centerIn: parent
                spacing: 14
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "copies"
                    size: 40
                    color: Theme.textSecondary
                }
                HsButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    kind: "primary"
                    iconName: "search"
                    implicitHeight: 42
                    leftPadding: 22
                    font.pixelSize: 15
                    text: files.duplicateSummary === "" ? "开始查找" : "重新查找"
                    onClicked: files.findDuplicates()
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    text: files.duplicateSummary !== "" ? files.duplicateSummary : "图库里现在有 " + app.totalCount + " 个素材"
                }
            }
        }

        ListView {
            id: groupList
            visible: files.busy || files.duplicateGroups.length > 0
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
                        RowLayout {
                            id: fileRow
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 8
                            HsCheckBox {
                                checked: fileRow.modelData.marked
                                onToggled: files.markDuplicate(groupItem.index, fileRow.index, checked)
                            }
                            Text {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 26
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideMiddle
                                text: fileRow.modelData.path
                                color: pathMouse.containsMouse ? Theme.textPrimary : Theme.textBody
                                MouseArea {
                                    id: pathMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onDoubleClicked: root.openRequested(fileRow.modelData.id)
                                }
                            }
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
