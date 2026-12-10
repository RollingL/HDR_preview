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
    // Ctrl + wheel: positive steps mean larger thumbnails.
    signal resizeRequested(int steps)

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
        anchors.margins: 15
        anchors.topMargin: 11
        anchors.bottomMargin: 0
        clip: true
        focus: true
        model: app.assets
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - 10) / 2) + 40
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            onWheel: event => root.resizeRequested(event.angleDelta.y > 0 ? 1 : -1)
        }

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
            required property string resolution
            required property string thumbnail
            required property string error
            required property bool favorite
            required property bool missing
            required property bool selected

            // "16K" for a 16384-wide image; empty until the size is known.
            readonly property string sizeBadge: {
                const width = parseInt(resolution)
                return width >= 1536 ? Math.round(width / 1024) + "K" : ""
            }
            // The model's detail text is "size · FORMAT · bytes"; the size is on the badge.
            readonly property string facts: detail.split(" · ").slice(-2).join("  ")

            width: grid.cellWidth
            height: grid.cellHeight

            // The picture, bare: no card behind it. Selection is an amber ring.
            Rectangle {
                id: picture
                x: 5
                y: 5
                width: parent.width - 10
                height: Math.round(width / 2)
                color: Theme.imageWell

                Image {
                    id: thumb
                    anchors.fill: parent
                    source: tile.thumbnail
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.width: 512
                    opacity: tile.missing ? 0.35 : 1
                }
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: 1
                    color: "transparent"
                    border.width: 2
                    border.color: tile.selected ? Theme.accent : tileMouse.containsMouse ? "#6a6a6a" : "transparent"
                }
                Text {
                    anchors.centerIn: parent
                    width: parent.width - 16
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: tile.thumbnail === ""
                    color: tile.error !== "" ? Theme.danger : Theme.textSecondary
                    font.pixelSize: 12
                    text: tile.missing ? "文件不见了" : tile.error !== "" ? tile.error : "正在生成缩略图…"
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 6
                    visible: tile.favorite
                    width: 22
                    height: 22
                    radius: 11
                    color: "#99000000"
                    Icon {
                        anchors.centerIn: parent
                        name: "star"
                        filled: true
                        color: Theme.sun
                        size: 13
                    }
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: 6
                    visible: tile.sizeBadge !== "" || tile.missing
                    width: badgeText.implicitWidth + 12
                    height: 18
                    radius: 2
                    color: "#b0000000"
                    Text {
                        id: badgeText
                        anchors.centerIn: parent
                        text: tile.missing && tile.thumbnail !== "" ? "文件不见了" : tile.sizeBadge
                        color: tile.missing ? Theme.warning : "#f4f4f4"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
            }
            RowLayout {
                x: 5
                y: picture.y + picture.height + 6
                width: parent.width - 10
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: tile.name
                    elide: Text.ElideMiddle
                    color: tile.selected ? Theme.textPrimary : Theme.textBody
                    font.weight: tile.selected ? Font.DemiBold : Font.Normal
                }
                Text {
                    visible: parent.width > 190
                    text: tile.facts
                    color: Theme.textSecondary
                    font.pixelSize: 12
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
            color: Theme.textBody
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
