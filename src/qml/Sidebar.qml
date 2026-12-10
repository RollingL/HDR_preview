import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// Left column: where to look (everything, favourites, collections, folders, tags).
Rectangle {
    id: root

    signal duplicatesRequested()
    signal settingsRequested()

    color: Theme.panel

    function isScope(kind, value) {
        return app.scopeKind === kind && (value === undefined || app.scopeValue == value)
    }

    // A full-width divider between the sidebar's groups.
    component Rule: Rectangle {
        Layout.fillWidth: true
        Layout.leftMargin: -10
        Layout.rightMargin: -10
        implicitHeight: 1
        color: Theme.line
    }

    component SectionHeader: RowLayout {
        property string title
        property bool addable: false
        property string addLabel
        signal add()

        Layout.fillWidth: true
        Layout.topMargin: 16
        Layout.bottomMargin: 2
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            text: title
            color: Theme.textSecondary
            font.pixelSize: 12
        }
        HsButton {
            visible: addable
            kind: "ghost"
            iconName: "plus"
            implicitWidth: 24
            implicitHeight: 24
            Accessible.name: addLabel
            onClicked: add()
        }
    }

    FolderDialog {
        id: folderDialog
        title: "选择要加入图库的文件夹"
        onAccepted: app.addFolder(selectedFolder)
    }

    FolderDialog {
        id: sharedDialog
        title: "选择公用素材文件夹"
        onAccepted: files.setSharedFolder(selectedFolder)
    }

    HsMenu {
        id: sharedMenu
        HsMenuItem {
            text: "更换位置…"
            onTriggered: sharedDialog.open()
        }
        HsMenuItem {
            text: "不再作为公用素材"
            onTriggered: files.clearSharedFolder()
        }
    }

    NameDialog {
        id: newCollection
        title: "新建合集"
        onSubmitted: name => app.createCollection(name)
    }

    NameDialog {
        id: renameCollection
        property var collectionId: 0
        title: "重命名合集"
        onSubmitted: name => app.renameCollection(collectionId, name)
    }

    MessageDialog {
        id: confirmRemoveFolder
        property var folderId: 0
        title: "移除文件夹"
        text: "从图库移除这个文件夹？"
        informativeText: "磁盘上的文件不会被删除，但这些素材的标签、备注和收藏记录会被清除。"
        buttons: MessageDialog.Ok | MessageDialog.Cancel
        onAccepted: app.removeFolder(folderId)
    }

    MessageDialog {
        id: confirmDeleteCollection
        property var collectionId: 0
        title: "删除合集"
        text: "删除这个合集？"
        informativeText: "只删除合集本身，里面的素材和文件都不受影响。"
        buttons: MessageDialog.Ok | MessageDialog.Cancel
        onAccepted: app.deleteCollection(collectionId)
    }

    HsMenu {
        id: collectionMenu
        property var collectionId: 0
        property string collectionName
        HsMenuItem {
            text: "重命名…"
            onTriggered: {
                renameCollection.collectionId = collectionMenu.collectionId
                renameCollection.text = collectionMenu.collectionName
                renameCollection.open()
            }
        }
        HsMenuItem {
            text: "删除合集"
            danger: true
            onTriggered: {
                confirmDeleteCollection.collectionId = collectionMenu.collectionId
                confirmDeleteCollection.open()
            }
        }
    }

    HsMenu {
        id: folderMenu
        property var folderId: 0
        HsMenuItem {
            text: "重新扫描"
            onTriggered: app.rescanAll()
        }
        HsMenuItem {
            text: "从图库移除…"
            danger: true
            onTriggered: {
                confirmRemoveFolder.folderId = folderMenu.folderId
                confirmRemoveFolder.open()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        anchors.topMargin: 16
        spacing: 2

        RowLayout {
            Layout.leftMargin: 8
            Layout.bottomMargin: 14
            spacing: 10
            Icon {
                name: "cube"
                color: Theme.accent
                size: 22
            }
            Text {
                text: "HDR Shelf"
                color: Theme.textPrimary
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
        }
        HsTextField {
            id: searchField
            Layout.fillWidth: true
            Layout.bottomMargin: 10
            implicitHeight: 34
            iconName: "search"
            placeholderText: "搜索素材、标签…"
            shortcutHint: Qt.platform.os === "osx" ? "⌘K" : "Ctrl+K"
            text: app.search
            onTextEdited: app.search = text
            Keys.onEscapePressed: {
                app.search = ""
                focus = false
            }
        }
        Shortcut {
            sequence: "Ctrl+K"
            onActivated: {
                searchField.forceActiveFocus()
                searchField.selectAll()
            }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Room on the left for the selected row's marker, which sits at the sidebar's edge.
            Layout.leftMargin: -10
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                x: 10
                width: parent.width - 10
                spacing: 2

                SidebarItem {
                    Layout.fillWidth: true
                    iconName: "grid"
                    text: "全部素材"
                    trailing: app.totalCount
                    selected: root.isScope("all")
                    onClicked: app.showScope("all")
                }
                SidebarItem {
                    Layout.fillWidth: true
                    iconName: "star"
                    text: "收藏"
                    trailing: app.favoriteCount
                    selected: root.isScope("favorites")
                    onClicked: app.showScope("favorites")
                }
                SidebarItem {
                    Layout.fillWidth: true
                    iconName: "clock"
                    text: "最近预览"
                    selected: root.isScope("recent")
                    onClicked: app.showScope("recent")
                }
                SidebarItem {
                    Layout.fillWidth: true
                    iconName: "globe"
                    text: "公用素材"
                    trailing: files.sharedFolder === "" ? "设置…" : ""
                    selected: files.sharedFolder !== "" && root.isScope("folder", files.sharedFolder)
                    onClicked: files.sharedFolder === "" ? sharedDialog.open() : app.showScope("folder", files.sharedFolder)
                    onContextRequested: {
                        if (files.sharedFolder !== "")
                            sharedMenu.popup()
                    }
                }

                SectionHeader {
                    title: "合集"
                    addable: true
                    addLabel: "新建合集"
                    onAdd: {
                        newCollection.text = ""
                        newCollection.open()
                    }
                }
                Repeater {
                    model: app.collections
                    SidebarItem {
                        required property var modelData
                        Layout.fillWidth: true
                        swatch: Theme.swatch(modelData.id)
                        text: modelData.name
                        trailing: modelData.count
                        selected: root.isScope("collection", modelData.id)
                        onClicked: app.showScope("collection", modelData.id)
                        onContextRequested: {
                            collectionMenu.collectionId = modelData.id
                            collectionMenu.collectionName = modelData.name
                            collectionMenu.popup()
                        }
                    }
                }
                Text {
                    visible: app.collections.length === 0
                    Layout.leftMargin: 10
                    text: "点 + 新建一个合集"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }

                SectionHeader {
                    title: "文件夹"
                    addable: true
                    addLabel: "添加文件夹"
                    onAdd: folderDialog.open()
                }
                Repeater {
                    model: app.folders
                    SidebarItem {
                        required property var modelData
                        Layout.fillWidth: true
                        iconName: "folder"
                        text: modelData.name
                        trailing: modelData.offline ? "离线" : modelData.count
                        dimmed: modelData.offline
                        selected: root.isScope("folder", modelData.path)
                        onClicked: app.showScope("folder", modelData.path)
                        onContextRequested: {
                            folderMenu.folderId = modelData.id
                            folderMenu.popup()
                        }
                    }
                }
                Text {
                    visible: app.folders.length === 0
                    Layout.leftMargin: 10
                    text: "点 + 添加素材文件夹"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                }

                SectionHeader {
                    title: "标签"
                    visible: app.tags.length > 0
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.leftMargin: 10
                    Layout.rightMargin: 6
                    Layout.topMargin: 4
                    spacing: 6
                    Repeater {
                        model: app.tags
                        Chip {
                            required property var modelData
                            text: modelData.name
                            border.width: root.isScope("tag", modelData.name) ? 1 : 0
                            onClicked: app.showScope("tag", modelData.name)
                        }
                    }
                }
            }
        }

        SidebarItem {
            Layout.fillWidth: true
            iconName: "copies"
            text: "查找重复文件"
            onClicked: root.duplicatesRequested()
        }
        SidebarItem {
            Layout.fillWidth: true
            iconName: "settings"
            text: "设置"
            onClicked: root.settingsRequested()
        }
    }
}
