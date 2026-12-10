import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The main screen: sidebar, toolbar with search and filters, the asset grid,
// and the detail panel.
Item {
    id: root

    signal openRequested(var assetId)

    NameDialog {
        id: newCollection
        title: "新建合集并加入选中的素材"
        onSubmitted: name => {
            const id = app.createCollection(name)
            if (id)
                app.addSelectionToCollection(id)
        }
    }

    FolderDialog {
        id: copyTarget
        title: "选择要复制到的文件夹"
        onAccepted: files.copySelectionTo(selectedFolder)
    }

    MessageDialog {
        id: confirmTrash
        title: "移到回收站"
        text: "把选中的 " + app.assets.selectionCount + " 个文件移到回收站？"
        informativeText: "文件可以从系统回收站里恢复，但它们在图库里的标签、备注和收藏记录会被清除。"
        buttons: MessageDialog.Ok | MessageDialog.Cancel
        onAccepted: files.trashSelection()
    }

    MessageDialog {
        id: resultDialog
        title: "HDR Shelf"
        buttons: MessageDialog.Ok
    }

    Connections {
        target: files
        function onFinished(summary, details) {
            resultDialog.text = summary
            resultDialog.detailedText = details
            resultDialog.open()
        }
    }

    DuplicatesDialog {
        id: duplicatesDialog
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.preferredWidth: 230
            Layout.fillHeight: true
            onDuplicatesRequested: duplicatesDialog.open()
        }
        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.line
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Toolbar.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 52
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Label {
                        text: app.scopeTitle
                        font.pixelSize: 15
                        elide: Text.ElideMiddle
                        Layout.maximumWidth: 260
                    }
                    Label {
                        text: app.assets.count + " 个"
                        color: Theme.textSecondary
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    TextField {
                        Layout.preferredWidth: 220
                        placeholderText: "搜索文件名、标签、备注"
                        text: app.search
                        onTextEdited: app.search = text
                    }
                    ComboBox {
                        Layout.preferredWidth: 110
                        model: [{ text: "全部格式", value: "" }, { text: "HDR", value: "hdr" }, { text: "EXR", value: "exr" }]
                        textRole: "text"
                        valueRole: "value"
                        onActivated: app.formatFilter = currentValue
                    }
                    ComboBox {
                        Layout.preferredWidth: 120
                        model: [{ text: "全部尺寸", value: 0 }, { text: "4K 及以上", value: 4096 },
                                { text: "8K 及以上", value: 8192 }, { text: "16K 及以上", value: 16384 }]
                        textRole: "text"
                        valueRole: "value"
                        onActivated: app.minimumWidth = currentValue
                    }
                    ComboBox {
                        Layout.preferredWidth: 120
                        enabled: app.scopeKind !== "recent"
                        model: ["按名称", "按分辨率", "按文件大小", "按修改时间", "按添加时间"]
                        currentIndex: app.sortKey
                        onActivated: index => app.sortKey = index
                    }
                    ToolButton {
                        enabled: app.scopeKind !== "recent"
                        text: app.sortDescending ? "↓" : "↑"
                        ToolTip.visible: hovered
                        ToolTip.text: app.sortDescending ? "从大到小" : "从小到大"
                        onClicked: app.sortDescending = !app.sortDescending
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.line
            }

            AssetGrid {
                id: grid
                Layout.fillWidth: true
                Layout.fillHeight: true
                focus: true
                tileSize: sizeSlider.value
                onOpenRequested: assetId => root.openRequested(assetId)
                onCopyToRequested: copyTarget.open()
                onTrashRequested: confirmTrash.open()
                onNewCollectionRequested: {
                    newCollection.text = ""
                    newCollection.open()
                }
            }

            // Status bar.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.line
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 36
                color: Theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: app.errorText !== "" ? app.errorText : files.busy ? files.busyText : app.statusText
                        color: app.errorText !== "" ? Theme.danger : Theme.textSecondary
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    ProgressBar {
                        visible: files.busy
                        implicitWidth: 140
                        value: files.progress
                    }
                    Button {
                        visible: files.busy
                        implicitHeight: 24
                        text: "取消"
                        onClicked: files.cancel()
                    }
                    Label {
                        text: "缩略图大小"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                    }
                    Slider {
                        id: sizeSlider
                        implicitWidth: 120
                        from: 140
                        to: 360
                        value: 220
                    }
                }
            }
        }

        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.line
        }
        DetailPanel {
            Layout.preferredWidth: 290
            Layout.fillHeight: true
            onOpenRequested: assetId => root.openRequested(assetId)
        }
    }
}
