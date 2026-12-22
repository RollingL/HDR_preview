import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Finds files with identical contents and lets the user send the extra
// copies to the recycle bin. One copy of each group always stays.
HsDialog {
    id: root

    width: Math.min(900, Overlay.overlay ? Overlay.overlay.width - 80 : 900)
    height: Math.min(640, Overlay.overlay ? Overlay.overlay.height - 80 : 640)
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

    readonly property int marked: files.markedCount

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            font.pixelSize: 12
            lineHeight: 1.35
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
                kind: "plain"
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
                color: Theme.textBody
                font.pixelSize: 13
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

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 60
                    height: 60
                    radius: 30
                    color: Theme.field
                    border.width: 1
                    border.color: Theme.line
                    Icon {
                        anchors.centerIn: parent
                        name: "copies"
                        size: 26
                        color: Theme.textSecondary
                    }
                }
                HsButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    kind: "primary"
                    iconName: "search"
                    implicitHeight: 40
                    leftPadding: 22
                    rightPadding: 22
                    font.pixelSize: 14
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
            objectName: "duplicateList"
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
                implicitHeight: groupColumn.implicitHeight
                radius: Theme.radius + 2
                color: Theme.field
                border.width: 1
                border.color: Theme.line

                ColumnLayout {
                    id: groupColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    // Group header strip.
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 32
                        radius: Theme.radius + 2
                        color: Theme.veil(0.04)

                        // Square off bottom corners where the header meets the rows.
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: parent.radius
                            color: parent.color
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            Text {
                                Layout.fillWidth: true
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                text: "第 " + (groupItem.index + 1) + " 组 · " + groupItem.modelData.files.length + " 份完全相同"
                            }
                            Text {
                                color: Theme.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                                text: "每份 " + groupItem.modelData.size
                            }
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: Theme.line
                        }
                    }

                    // Individual duplicate copies inside the group.
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 8
                        spacing: 4

                        Repeater {
                            model: groupItem.modelData.files
                            Rectangle {
                                id: fileRow
                                required property int index
                                required property var modelData
                                // Read again whenever any tick changes.
                                readonly property bool marked: (files.markedCount, files.isMarked(groupItem.index, index))

                                Layout.fillWidth: true
                                implicitHeight: 34
                                radius: Theme.radiusSmall
                                color: fileRow.marked ? Theme.dangerSoft
                                    : pathMouse.containsMouse ? Theme.hover : "transparent"

                                Behavior on color {
                                    ColorAnimation { duration: 100 }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 10

                                    HsCheckBox {
                                        objectName: "duplicateTick"
                                        danger: true
                                        checked: fileRow.marked
                                        // The click has already changed the box. Show what became of
                                        // it: the last copy of a group cannot be ticked.
                                        onToggled: {
                                            files.markDuplicate(groupItem.index, fileRow.index, checked)
                                            checked = Qt.binding(() => fileRow.marked)
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideMiddle
                                        text: fileRow.modelData.path
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 12
                                        font.strikeout: fileRow.marked
                                        color: fileRow.marked ? Theme.textSecondary
                                            : pathMouse.containsMouse ? Theme.textPrimary : Theme.textBody

                                        MouseArea {
                                            id: pathMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onDoubleClicked: root.openRequested(fileRow.modelData.id)
                                        }
                                    }
                                    // Clear keep vs trash pill badge so the user never deletes by mistake.
                                    Rectangle {
                                        implicitWidth: statusPillText.implicitWidth + 14
                                        implicitHeight: 20
                                        radius: 10
                                        color: fileRow.marked ? "#2ef0625b" : Theme.goodSoft
                                        Text {
                                            id: statusPillText
                                            anchors.centerIn: parent
                                            text: fileRow.marked ? "移入回收站" : "保留原件"
                                            color: fileRow.marked ? Theme.danger : Theme.good
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Item {
                Layout.fillWidth: true
            }
            HsButton {
                text: "关闭"
                onClicked: root.close()
            }
            HsButton {
                kind: root.marked > 0 ? "danger" : "plain"
                text: "把勾选的 " + root.marked + " 个移到回收站"
                enabled: root.marked > 0 && !files.busy
                onClicked: files.trashMarkedDuplicates()
            }
        }
    }
}
