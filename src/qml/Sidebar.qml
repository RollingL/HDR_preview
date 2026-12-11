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
        Layout.topMargin: 8
        Layout.bottomMargin: 6
        implicitHeight: 1
        color: Theme.line
    }

    component SectionHeader: RowLayout {
        property string title
        property bool addable: false
        property string addLabel
        signal add()

        Layout.fillWidth: true
        Layout.topMargin: 10
        Layout.bottomMargin: 2

        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            text: title
            color: Theme.textSecondary
            font.pixelSize: 11
            font.weight: Font.Medium
            font.letterSpacing: 0.5
        }
        HsButton {
            visible: addable
            kind: "ghost"
            iconName: "plus"
            implicitWidth: 22
            implicitHeight: 22
            Accessible.name: addLabel
            tip: addLabel
            tipDelay: 600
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
            iconName: "folderOpen"
            text: "打开所在位置"
            onTriggered: files.revealFolder(files.sharedFolder)
        }
        HsMenuItem {
            iconName: "refresh"
            text: "重新扫描"
            onTriggered: app.rescanAll()
        }
        HsMenuSeparator {}
        HsMenuItem {
            iconName: "edit"
            text: "更换位置…"
            onTriggered: sharedDialog.open()
        }
        HsMenuItem {
            iconName: "close"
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

    HsMessage {
        id: confirmRemoveFolder
        property var folderId: 0
        title: "移除文件夹"
        text: "从图库移除这个文件夹？"
        informativeText: "磁盘上的文件不会被删除，但这些素材的标签、备注和收藏记录会被清除。"
        acceptText: "移除"
        danger: true
        onAccepted: app.removeFolder(folderId)
    }

    HsMessage {
        id: confirmExclude
        property string path
        title: "排除子文件夹"
        text: "不再显示这个子文件夹里的素材？"
        informativeText: path + "\n\n磁盘上的文件不会被删除，但里面素材的标签、备注和收藏记录会被清除。之后可以在“设置”里恢复显示。"
        acceptText: "排除"
        onAccepted: app.excludeFolder(path)
    }

    HsMessage {
        id: confirmDeleteCollection
        property var collectionId: 0
        title: "删除合集"
        text: "删除这个合集？"
        informativeText: "只删除合集本身，里面的素材和文件都不受影响。"
        acceptText: "删除"
        danger: true
        onAccepted: app.deleteCollection(collectionId)
    }

    HsMenu {
        id: collectionMenu
        property var collectionId: 0
        property string collectionName
        HsMenuItem {
            iconName: "edit"
            text: "重命名…"
            onTriggered: {
                renameCollection.collectionId = collectionMenu.collectionId
                renameCollection.text = collectionMenu.collectionName
                renameCollection.open()
            }
        }
        HsMenuSeparator {}
        HsMenuItem {
            iconName: "trash"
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
        property string path
        property bool isRoot: true
        HsMenuItem {
            iconName: "folderOpen"
            text: "打开所在位置"
            onTriggered: files.revealFolder(folderMenu.path)
        }
        HsMenuItem {
            iconName: "refresh"
            text: "重新扫描"
            onTriggered: app.rescanAll()
        }
        HsMenuSeparator {}
        HsMenuItem {
            iconName: "eyeOff"
            text: "排除这个子文件夹…"
            visible: !folderMenu.isRoot
            height: visible ? implicitHeight : 0
            onTriggered: {
                confirmExclude.path = folderMenu.path
                confirmExclude.open()
            }
        }
        HsMenuItem {
            iconName: "minus"
            text: "从图库移除…"
            danger: true
            visible: folderMenu.isRoot
            height: visible ? implicitHeight : 0
            onTriggered: {
                confirmRemoveFolder.folderId = folderMenu.folderId
                confirmRemoveFolder.open()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        anchors.topMargin: 14
        spacing: 2

        // Brand mark inside a luminous amber badge.
        RowLayout {
            Layout.leftMargin: 6
            Layout.bottomMargin: 12
            spacing: 10

            Rectangle {
                implicitWidth: 28
                implicitHeight: 28
                radius: 7
                color: Theme.accentSoft
                border.width: 1
                border.color: Theme.accentLine

                Icon {
                    anchors.centerIn: parent
                    name: "cube"
                    color: Theme.accent
                    size: 17
                }
            }
            ColumnLayout {
                spacing: 0
                Text {
                    text: "HDR Shelf"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Text {
                    text: "HDRI 素材库"
                    color: Theme.textSecondary
                    font.pixelSize: 11
                }
            }
        }

        HsTextField {
            id: searchField
            objectName: "searchField"
            Layout.fillWidth: true
            Layout.bottomMargin: 10
            implicitHeight: 34
            iconName: "search"
            clearable: true
            placeholderText: "搜索素材、标签…"
            shortcutHint: Qt.platform.os === "osx" ? "⌘K" : "Ctrl+K"
            text: app.search
            onTextEdited: app.search = text
            onCleared: app.search = ""
            Keys.onEscapePressed: {
                app.search = ""
                focus = false
            }
        }
        Connections {
            target: app
            function onViewChanged() {
                if (searchField.text !== app.search)
                    searchField.text = app.search
            }
        }
        Shortcut {
            sequence: "Ctrl+K"
            onActivated: {
                searchField.forceActiveFocus()
                searchField.selectAll()
            }
        }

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
            iconName: "shared"
            text: "公用素材"
            trailing: files.sharedFolder === "" ? "设置…" : ""
            tip: files.sharedFolder
            selected: files.sharedFolder !== "" && root.isScope("folder", files.sharedFolder)
            onClicked: files.sharedFolder === "" ? sharedDialog.open() : app.showScope("folder", files.sharedFolder)
            onContextRequested: {
                if (files.sharedFolder !== "")
                    sharedMenu.popup()
            }
        }

        Rule {}

        SectionHeader {
            Layout.topMargin: 2
            title: "合集"
            addable: true
            addLabel: "新建合集"
            onAdd: {
                newCollection.text = ""
                newCollection.open()
            }
        }
        // Each list scrolls by itself, so a long one never pushes the others away.
        ScrollView {
            id: collectionScroll
            Layout.fillWidth: true
            Layout.leftMargin: -10
            Layout.preferredHeight: Math.min(collectionColumn.implicitHeight, 34 * 5)
            visible: app.collections.length > 0
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical: HsScrollBar {
                parent: collectionScroll
                x: collectionScroll.width - width
                height: collectionScroll.height
            }
            ColumnLayout {
                id: collectionColumn
                x: 10
                // Keeps the counts clear of the scroll bar when there is one.
                width: parent.width - (collectionScroll.contentHeight > collectionScroll.height ? 22 : 10)
                spacing: 2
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
            }
        }
        Text {
            visible: app.collections.length === 0
            Layout.leftMargin: 10
            Layout.bottomMargin: 4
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
        // The folder tree takes whatever height is left and is the part that scrolls.
        ScrollView {
            id: folderScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 72
            Layout.leftMargin: -10
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical: HsScrollBar {
                parent: folderScroll
                x: folderScroll.width - width
                height: folderScroll.height
            }

            ColumnLayout {
                x: 10
                width: parent.width - (folderScroll.contentHeight > folderScroll.height ? 22 : 10)
                spacing: 2
                Repeater {
                    model: app.folders
                    SidebarItem {
                        required property var modelData
                        Layout.fillWidth: true
                        iconName: "folder"
                        depth: modelData.depth
                        expandable: modelData.expandable
                        expanded: modelData.expanded
                        text: modelData.name
                        tip: modelData.root ? modelData.name : ""
                        trailing: modelData.offline ? "离线" : modelData.count
                        dimmed: modelData.offline
                        selected: root.isScope("folder", modelData.path)
                        onClicked: app.showScope("folder", modelData.path)
                        onToggled: app.toggleFolder(modelData.path)
                        onContextRequested: {
                            folderMenu.folderId = modelData.id
                            folderMenu.path = modelData.path
                            folderMenu.isRoot = modelData.root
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
            }
        }

        SectionHeader {
            title: "标签"
            visible: app.tags.length > 0
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(tagFlow.implicitHeight + 8, 108)
            Layout.bottomMargin: 4
            visible: app.tags.length > 0
            contentWidth: availableWidth
            clip: true
            Flow {
                id: tagFlow
                x: 10
                y: 4
                width: parent.width - 16
                spacing: 6
                Repeater {
                    model: app.tags
                    Chip {
                        required property var modelData
                        text: modelData.name
                        selected: root.isScope("tag", modelData.name)
                        onClicked: app.showScope("tag", modelData.name)
                    }
                }
            }
        }

        Rule {
            Layout.topMargin: 4
            Layout.bottomMargin: 4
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
