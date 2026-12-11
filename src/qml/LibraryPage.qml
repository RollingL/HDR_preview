import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The main screen: sidebar, toolbar with search and filters, the asset grid,
// and the detail panel.
Item {
    id: root

    signal openRequested(var assetId)
    property real tileSize: 280
    property bool listMode: false
    // What the status bar has to warn about: data that could not be opened,
    // or a change that could not be saved.
    readonly property string trouble: app.errorText !== "" ? app.errorText : app.problemText

    // Both are remembered across restarts.
    onTileSizeChanged: saveTileSize.restart()
    onListModeChanged: app.setPreference("listMode", listMode ? "1" : "0")
    Component.onCompleted: {
        tileSize = Math.max(140, Math.min(420, Number(app.preference("tileSize", "280"))))
        listMode = app.preference("listMode", "0") === "1"
    }
    // Dragging the slider changes the size many times a second.
    Timer {
        id: saveTileSize
        interval: 400
        onTriggered: app.setPreference("tileSize", String(Math.round(root.tileSize)))
    }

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

    HsMessage {
        id: confirmTrash
        title: "移到回收站"
        text: "把选中的 " + app.assets.selectionCount + " 个文件移到回收站？"
        informativeText: "文件可以从系统回收站里恢复，但它们在图库里的标签、备注和收藏记录会被清除。"
        acceptText: "移到回收站"
        danger: true
        onAccepted: files.trashSelection()
    }

    HsMessage {
        id: resultDialog
        title: "HDR Shelf"
        rejectText: ""
    }

    Connections {
        target: files
        function onFinished(summary, details) {
            resultDialog.text = summary
            resultDialog.detailedText = details
            resultDialog.open()
        }
    }

    SettingsDialog {
        id: settingsDialog
    }
    DuplicatesDialog {
        id: duplicatesDialog
        // The dialog steps aside for the preview and comes back afterwards.
        onOpenRequested: assetId => {
            root.resumeDuplicates = true
            duplicatesDialog.keepResults = true
            duplicatesDialog.close()
            root.openRequested(assetId)
        }
    }
    property bool resumeDuplicates: false
    // Called when the preview closes and this page shows again.
    function resumed() {
        if (resumeDuplicates) {
            resumeDuplicates = false
            duplicatesDialog.open()
        }
    }

    component Separator: Rectangle {
        property bool vertical: false
        Layout.fillHeight: vertical
        Layout.fillWidth: !vertical
        implicitWidth: 1
        implicitHeight: 1
        color: Theme.line
    }

    function showForReview(what) {
        if (what === "menu")
            grid.showMenuForReview()
        else if (what === "name")
            newCollection.open()
        else if (what === "duplicates" || what === "duplicatesRun") {
            duplicatesDialog.open()
            if (what === "duplicatesRun")
                files.findDuplicates()
        }
        else if (what === "list")
            root.listMode = true
        else if (what.startsWith("settings")) {
            // "settings", "settings1", "settings2"...: the page to show.
            settingsDialog.page = what.length > 8 ? Number(what.substring(8)) : 0
            settingsDialog.open()
        }
        else if (what === "trash")
            confirmTrash.open()
        else if (what === "sort")
            sortBox.popup.open()
        else if (what === "tree") {
            // Open every level of the first folder.
            for (let i = 0; i < app.folders.length; ++i) {
                if (app.folders[i].expandable && !app.folders[i].expanded)
                    app.toggleFolder(app.folders[i].path)
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.preferredWidth: 236
            Layout.fillHeight: true
            onDuplicatesRequested: duplicatesDialog.open()
            onSettingsRequested: settingsDialog.open()
        }
        Separator {
            vertical: true
        }

        ColumnLayout {
            id: centre
            Layout.fillWidth: true
            Layout.fillHeight: true
            // The window never gets narrower than sidebar + this + detail panel
            // (see Main.qml), so the detail panel is never pushed out of view.
            Layout.minimumWidth: 500
            spacing: 0

            // Filters and sorting on the left, thumbnail size on the right. What is
            // being shown is already marked in the sidebar, so there is no title.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 14
                Layout.bottomMargin: 6
                Layout.leftMargin: 20
                Layout.rightMargin: 20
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
                    visible: centre.width >= 600
                    active: currentIndex > 0
                    model: [{ text: "全部尺寸", value: 0 }, { text: "4K 及以上", value: 4096 },
                            { text: "8K 及以上", value: 8192 }, { text: "16K 及以上", value: 16384 }]
                    textRole: "text"
                    valueRole: "value"
                    onActivated: app.minimumWidth = currentValue
                }
                HsComboBox {
                    id: sortBox
                    Layout.preferredWidth: 124
                    enabled: app.scopeKind !== "recent"
                    model: ["按名称", "按分辨率", "按文件大小", "按修改时间", "按添加时间"]
                    currentIndex: app.sortKey
                    onActivated: index => app.sortKey = index
                }
                HsButton {
                    enabled: app.scopeKind !== "recent"
                    iconName: "sort"
                    Accessible.name: "排序方向"
                    ToolTip.visible: hovered
                    ToolTip.text: app.sortDescending ? "现在从大到小，点一下反过来" : "现在从小到大，点一下反过来"
                    onClicked: app.sortDescending = !app.sortDescending
                }
                HsCheckBox {
                    text: "仅收藏"
                    // "Favourites" already shows nothing else.
                    enabled: app.scopeKind !== "favorites"
                    checked: app.favoritesOnly || app.scopeKind === "favorites"
                    onToggled: app.favoritesOnly = checked
                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: "只显示当前位置里收藏过的素材"
                }
                Item {
                    Layout.fillWidth: true
                }
                // Thumbnail size. Ctrl + wheel over the grid does the same.
                RowLayout {
                    spacing: 6
                    visible: !root.listMode && centre.width >= 820
                    Icon {
                        name: "zoomOut"
                        size: 15
                        color: Theme.textSecondary
                    }
                    HsSlider {
                        id: sizeSlider
                        implicitWidth: 120
                        from: 140
                        to: 420
                        value: root.tileSize
                        Accessible.name: "缩略图大小"
                        ToolTip.visible: hovered && !pressed
                        ToolTip.text: "缩略图大小（也可以按住 Ctrl 滚动鼠标滚轮）"
                        onMoved: root.tileSize = value
                    }
                    Icon {
                        name: "zoomIn"
                        size: 15
                        color: Theme.textSecondary
                    }
                }
                // Large thumbnails or one asset per line.
                Rectangle {
                    implicitWidth: viewToggle.implicitWidth + 6
                    implicitHeight: Theme.controlHeight
                    radius: Theme.radius
                    color: Theme.field
                    Row {
                        id: viewToggle
                        anchors.centerIn: parent
                        spacing: 2
                        Repeater {
                            model: [{ icon: "grid", list: false, tip: "网格" }, { icon: "list", list: true, tip: "列表" }]
                            HsButton {
                                required property var modelData
                                kind: "ghost"
                                implicitHeight: Theme.controlHeight - 6
                                implicitWidth: Theme.controlHeight
                                iconName: modelData.icon
                                iconColor: root.listMode === modelData.list ? Theme.accent : Theme.textSecondary
                                Accessible.name: modelData.tip
                                ToolTip.visible: hovered
                                ToolTip.text: modelData.tip
                                onClicked: root.listMode = modelData.list
                            }
                        }
                    }
                }
            }

            AssetGrid {
                id: grid
                listMode: root.listMode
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
                    color: root.trouble !== "" ? Theme.danger : files.busy ? Theme.accent : Theme.good
                }
                Text {
                    Layout.fillWidth: true
                    text: root.trouble !== "" ? root.trouble : files.busy ? files.busyText : app.statusText
                    color: root.trouble !== "" ? Theme.danger : Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                HsProgressBar {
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
                    text: app.assets.count + " 个素材"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }
            }
        }

        Separator {
            vertical: true
        }
        DetailPanel {
            Layout.preferredWidth: 300
            Layout.fillHeight: true
        }
    }
}
