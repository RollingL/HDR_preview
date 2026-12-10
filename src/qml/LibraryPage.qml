import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The main screen: sidebar, toolbar with search and filters, the asset grid,
// and the detail panel.
Item {
    id: root

    signal openRequested(var assetId)
    property real tileSize: 236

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

    component Separator: Rectangle {
        property bool vertical: false
        Layout.fillHeight: vertical
        Layout.fillWidth: !vertical
        implicitWidth: 1
        implicitHeight: 1
        color: Theme.line
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.preferredWidth: 224
            Layout.fillHeight: true
            onDuplicatesRequested: duplicatesDialog.open()
        }
        Separator {
            vertical: true
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // First row: what is shown, and search.
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                Layout.maximumHeight: 52
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 10

                Text {
                    text: app.scopeTitle
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                    Layout.maximumWidth: 360
                }
                Text {
                    text: app.assets.count + " 个"
                    color: Theme.textSecondary
                }
                Item {
                    Layout.fillWidth: true
                }
                HsTextField {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 320
                    Layout.minimumWidth: 140
                    Layout.maximumWidth: 320
                    iconName: "search"
                    placeholderText: "搜索名称、标签、备注"
                    text: app.search
                    onTextEdited: app.search = text
                }
            }
            // Second row: filters and sorting on the left, thumbnail size on the right.
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                Layout.maximumHeight: 44
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.bottomMargin: 8
                spacing: 10

                HsComboBox {
                    Layout.preferredWidth: 104
                    active: currentIndex > 0
                    model: [{ text: "全部格式", value: "" }, { text: "HDR", value: "hdr" }, { text: "EXR", value: "exr" }]
                    textRole: "text"
                    valueRole: "value"
                    onActivated: app.formatFilter = currentValue
                }
                HsComboBox {
                    Layout.preferredWidth: 116
                    active: currentIndex > 0
                    model: [{ text: "全部尺寸", value: 0 }, { text: "4K 及以上", value: 4096 },
                            { text: "8K 及以上", value: 8192 }, { text: "16K 及以上", value: 16384 }]
                    textRole: "text"
                    valueRole: "value"
                    onActivated: app.minimumWidth = currentValue
                }
                HsComboBox {
                    Layout.preferredWidth: 124
                    enabled: app.scopeKind !== "recent"
                    model: ["按名称", "按分辨率", "按文件大小", "按修改时间", "按添加时间"]
                    currentIndex: app.sortKey
                    onActivated: index => app.sortKey = index
                }
                HsButton {
                    enabled: app.scopeKind !== "recent"
                    iconName: "forward"
                    iconRotation: app.sortDescending ? 90 : -90
                    Accessible.name: "排序方向"
                    ToolTip.visible: hovered
                    ToolTip.text: app.sortDescending ? "现在从大到小，点一下反过来" : "现在从小到大，点一下反过来"
                    onClicked: app.sortDescending = !app.sortDescending
                }
                Item {
                    Layout.fillWidth: true
                }
                // Thumbnail size. Ctrl + wheel over the grid does the same.
                RowLayout {
                    spacing: 6
                    Icon {
                        name: "small"
                        size: 13
                        color: Theme.textSecondary
                    }
                    HsSlider {
                        id: sizeSlider
                        implicitWidth: 96
                        from: 140
                        to: 420
                        value: root.tileSize
                        Accessible.name: "缩略图大小"
                        ToolTip.visible: hovered && !pressed
                        ToolTip.text: "缩略图大小（也可以按住 Ctrl 滚动鼠标滚轮）"
                        onMoved: root.tileSize = value
                    }
                    Icon {
                        name: "large"
                        size: 17
                        color: Theme.textSecondary
                    }
                }
            }
            Separator {}

            AssetGrid {
                id: grid
                Layout.fillWidth: true
                Layout.fillHeight: true
                focus: true
                tileSize: root.tileSize
                onResizeRequested: steps => root.tileSize = Math.max(sizeSlider.from, Math.min(sizeSlider.to, root.tileSize + steps * 30))
                onOpenRequested: assetId => root.openRequested(assetId)
                onCopyToRequested: copyTarget.open()
                onTrashRequested: confirmTrash.open()
                onNewCollectionRequested: {
                    newCollection.text = ""
                    newCollection.open()
                }
            }

            Separator {}
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                Layout.maximumHeight: 34
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 10

                Rectangle {
                    implicitWidth: 7
                    implicitHeight: 7
                    radius: 4
                    color: app.errorText !== "" ? Theme.danger : files.busy ? Theme.textPrimary : Theme.textSecondary
                }
                Text {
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
                HsButton {
                    visible: files.busy
                    implicitHeight: 24
                    text: "取消"
                    onClicked: files.cancel()
                }
                Text {
                    visible: !files.busy
                    text: "双击素材打开预览"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }
            }
        }

        Separator {
            vertical: true
        }
        DetailPanel {
            Layout.preferredWidth: 304
            Layout.fillHeight: true
        }
    }
}
