import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The grid of thumbnails. Click to select (Ctrl and Shift extend the
// selection), double-click or Enter to open the preview.
FocusScope {
    id: root

    property int tileSize: 200
    signal openRequested(var assetId)
    signal newCollectionRequested()
    signal copyToRequested()
    signal trashRequested()

    function moveSelection(delta) {
        const current = app.assets.rowOf(app.assets.currentId)
        const target = Math.max(0, Math.min(app.assets.count - 1, current < 0 ? 0 : current + delta))
        app.assets.select(target)
        grid.positionViewAtIndex(target, GridView.Contain)
    }

    Menu {
        id: contextMenu
        MenuItem {
            text: "打开预览"
            enabled: app.assets.selectionCount === 1
            onTriggered: root.openRequested(app.assets.currentId)
        }
        MenuItem {
            text: "加入收藏"
            onTriggered: app.setSelectionFavorite(true)
        }
        MenuItem {
            text: "取消收藏"
            onTriggered: app.setSelectionFavorite(false)
        }
        Menu {
            id: collectionSubmenu
            title: "加入合集"
            Instantiator {
                model: app.collections
                delegate: MenuItem {
                    required property var modelData
                    text: modelData.name
                    onTriggered: app.addSelectionToCollection(modelData.id)
                }
                onObjectAdded: (index, object) => collectionSubmenu.insertItem(index, object)
                onObjectRemoved: (index, object) => collectionSubmenu.removeItem(object)
            }
            MenuItem {
                text: "新建合集…"
                onTriggered: root.newCollectionRequested()
            }
        }
        MenuSeparator {}
        MenuItem {
            text: "打开所在文件夹"
            enabled: app.assets.selectionCount === 1
            onTriggered: files.reveal(app.assets.currentId)
        }
        MenuItem {
            text: "复制文件路径"
            enabled: app.assets.selectionCount === 1
            onTriggered: files.copyPath(app.assets.currentId)
        }
        MenuItem {
            text: "复制到公用素材"
            enabled: files.sharedFolder !== "" && !files.busy
            onTriggered: files.copySelectionToShared()
        }
        MenuItem {
            text: "复制到文件夹…"
            enabled: !files.busy
            onTriggered: root.copyToRequested()
        }
        MenuItem {
            text: "移到回收站…"
            enabled: !files.busy
            onTriggered: root.trashRequested()
        }
        MenuItem {
            text: "从这个合集移出"
            visible: app.scopeKind === "collection"
            height: visible ? implicitHeight : 0
            onTriggered: app.removeSelectionFromCollection(app.scopeValue)
        }
    }

    GridView {
        id: grid

        readonly property int columns: Math.max(1, Math.floor(width / root.tileSize))

        anchors.fill: parent
        anchors.margins: 8
        clip: true
        focus: true
        model: app.assets
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round(cellWidth / 2) + 46
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Keys.onPressed: event => {
            if (event.key === Qt.Key_Right)
                root.moveSelection(1)
            else if (event.key === Qt.Key_Left)
                root.moveSelection(-1)
            else if (event.key === Qt.Key_Down)
                root.moveSelection(columns)
            else if (event.key === Qt.Key_Up)
                root.moveSelection(-columns)
            else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && app.assets.currentId)
                root.openRequested(app.assets.currentId)
            else if (event.key === Qt.Key_A && (event.modifiers & Qt.ControlModifier))
                app.assets.selectAll()
            else if (event.key === Qt.Key_Delete && app.assets.selectionCount > 0)
                root.trashRequested()
            else
                return
            event.accepted = true
        }

        delegate: Item {
            id: tile

            required property int index
            required property var assetId
            required property string name
            required property string detail
            required property string thumbnail
            required property string error
            required property bool favorite
            required property bool missing
            required property bool selected

            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 4
                radius: Theme.radius
                color: tile.selected ? Theme.accentSoft : tileMouse.containsMouse ? Theme.hover : "transparent"
                border.width: tile.selected ? 1 : 0
                border.color: Theme.accent

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 4
                        color: "#0c0c0d"
                        clip: true

                        Image {
                            anchors.fill: parent
                            source: tile.thumbnail
                            asynchronous: true
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 512
                            opacity: tile.missing ? 0.35 : 1
                        }
                        Label {
                            anchors.centerIn: parent
                            width: parent.width - 16
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            visible: tile.thumbnail === ""
                            color: tile.error !== "" ? Theme.danger : Theme.textSecondary
                            font.pixelSize: 12
                            text: tile.missing ? "文件不见了" : tile.error !== "" ? tile.error : "正在生成缩略图…"
                        }
                        Label {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 6
                            visible: tile.favorite
                            text: "★"
                            color: Theme.favorite
                            font.pixelSize: 16
                            style: Text.Outline
                            styleColor: "#80000000"
                        }
                        Label {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: 6
                            visible: tile.missing && tile.thumbnail !== ""
                            text: "文件不见了"
                            color: Theme.warning
                            font.pixelSize: 12
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: tile.name
                        elide: Text.ElideMiddle
                        color: Theme.textPrimary
                    }
                    Label {
                        Layout.fillWidth: true
                        text: tile.detail
                        elide: Text.ElideRight
                        color: Theme.textSecondary
                        font.pixelSize: 12
                    }
                }
            }

            MouseArea {
                id: tileMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: event => {
                    grid.forceActiveFocus()
                    if (event.button === Qt.RightButton) {
                        if (!tile.selected)
                            app.assets.select(tile.index)
                        contextMenu.popup()
                        return
                    }
                    app.assets.select(tile.index, event.modifiers & Qt.ControlModifier,
                                      event.modifiers & Qt.ShiftModifier)
                }
                onDoubleClicked: event => {
                    if (event.button === Qt.LeftButton && !tile.missing)
                        root.openRequested(tile.assetId)
                }
            }
        }
    }

    // Shown when there is nothing to list.
    Column {
        anchors.centerIn: parent
        spacing: 8
        visible: app.assets.count === 0

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            color: Theme.textSecondary
            font.pixelSize: 15
            text: app.folders.length === 0 ? "图库还是空的" : "这里没有符合条件的素材"
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            color: Theme.textSecondary
            visible: app.folders.length === 0
            text: "在左边“文件夹”旁点 +，添加存放 HDR / EXR 的文件夹"
        }
    }
}
