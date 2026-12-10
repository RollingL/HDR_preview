import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// Left column: where to look (everything, favourites, collections, folders, tags).
Rectangle {
    id: root

    signal duplicatesRequested()

    color: Theme.surface

    function isScope(kind, value) {
        return app.scopeKind === kind && (value === undefined || app.scopeValue == value)
    }

    component SectionHeader: RowLayout {
        property string title
        property bool addable: false
        signal add()

        Layout.fillWidth: true
        Layout.topMargin: 14
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            text: title
            color: Theme.textSecondary
            font.pixelSize: 12
        }
        ToolButton {
            visible: addable
            text: "+"
            implicitWidth: 26
            implicitHeight: 24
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

    Menu {
        id: sharedMenu
        MenuItem {
            text: "更换位置…"
            onTriggered: sharedDialog.open()
        }
        MenuItem {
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

    Menu {
        id: collectionMenu
        property var collectionId: 0
        property string collectionName
        MenuItem {
            text: "重命名…"
            onTriggered: {
                renameCollection.collectionId = collectionMenu.collectionId
                renameCollection.text = collectionMenu.collectionName
                renameCollection.open()
            }
        }
        MenuItem {
            text: "删除合集"
            onTriggered: {
                confirmDeleteCollection.collectionId = collectionMenu.collectionId
                confirmDeleteCollection.open()
            }
        }
    }

    Menu {
        id: folderMenu
        property var folderId: 0
        MenuItem {
            text: "重新扫描"
            onTriggered: app.rescanAll()
        }
        MenuItem {
            text: "从图库移除…"
            onTriggered: {
                confirmRemoveFolder.folderId = folderMenu.folderId
                confirmRemoveFolder.open()
            }
        }
    }

    ScrollView {
        anchors.fill: parent
        anchors.margins: 8
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: parent.width
            spacing: 2

            SidebarItem {
                Layout.fillWidth: true
                text: "全部素材"
                trailing: app.totalCount
                selected: root.isScope("all")
                onClicked: app.showScope("all")
            }
            SidebarItem {
                Layout.fillWidth: true
                text: "收藏"
                trailing: app.favoriteCount
                selected: root.isScope("favorites")
                onClicked: app.showScope("favorites")
            }
            SidebarItem {
                Layout.fillWidth: true
                text: "最近预览"
                selected: root.isScope("recent")
                onClicked: app.showScope("recent")
            }

            SidebarItem {
                Layout.fillWidth: true
                text: "公用素材"
                trailing: files.sharedFolder === "" ? "设置…" : ""
                selected: files.sharedFolder !== "" && root.isScope("folder", files.sharedFolder)
                onClicked: files.sharedFolder === "" ? sharedDialog.open() : app.showScope("folder", files.sharedFolder)
                onContextRequested: {
                    if (files.sharedFolder !== "")
                        sharedMenu.popup()
                }
            }
            SidebarItem {
                Layout.fillWidth: true
                text: "查找重复文件…"
                onClicked: root.duplicatesRequested()
            }

            SectionHeader {
                title: "合集"
                addable: true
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
            Label {
                visible: app.collections.length === 0
                Layout.leftMargin: 10
                text: "点 + 新建一个合集"
                color: Theme.textSecondary
                font.pixelSize: 12
            }

            SectionHeader {
                title: "文件夹"
                addable: true
                onAdd: folderDialog.open()
            }
            Repeater {
                model: app.folders
                SidebarItem {
                    required property var modelData
                    Layout.fillWidth: true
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
            Label {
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
            Repeater {
                model: app.tags
                SidebarItem {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name
                    trailing: modelData.count
                    selected: root.isScope("tag", modelData.name)
                    onClicked: app.showScope("tag", modelData.name)
                }
            }
        }
    }
}
