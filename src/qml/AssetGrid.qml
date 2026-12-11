import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The grid of thumbnails. Click to select (Ctrl and Shift extend the
// selection), double-click or Enter to open the preview.
FocusScope {
    id: root

    property int tileSize: 200
    // One asset per line with its facts in columns, instead of large thumbnails.
    property bool listMode: false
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

    function showMenuForReview() {
        contextMenu.popup(root, 420, 160)
    }

    HsMenu {
        id: contextMenu
        // Looked up when the menu opens: what the selection is.
        property bool allFavorite: false
        property bool inShared: false
        onAboutToShow: {
            allFavorite = app.selectionAllFavorite()
            inShared = files.selectionInShared()
        }

        // --- Look at it ---
        HsMenuItem {
            iconName: "eye"
            text: "打开预览"
            enabled: app.assets.selectionCount === 1
            onTriggered: root.openRequested(app.assets.currentId)
        }
        HsMenuSeparator {}
        // --- Organise ---
        HsMenuItem {
            iconName: "star"
            text: contextMenu.allFavorite ? "取消收藏" : "加入收藏"
            onTriggered: app.setSelectionFavorite(!contextMenu.allFavorite)
        }
        HsMenu {
            id: collectionSubmenu
            title: "加入合集"
            iconName: "layers"
            Instantiator {
                model: app.collections
                delegate: HsMenuItem {
                    required property var modelData
                    iconName: "layers"
                    text: modelData.name
                    onTriggered: app.addSelectionToCollection(modelData.id)
                }
                onObjectAdded: (index, object) => collectionSubmenu.insertItem(index, object)
                onObjectRemoved: (index, object) => collectionSubmenu.removeItem(object)
            }
            HsMenuItem {
                iconName: "plus"
                text: "新建合集…"
                onTriggered: root.newCollectionRequested()
            }
        }
        HsMenuItem {
            iconName: "minus"
            text: "从这个合集移出"
            visible: app.scopeKind === "collection"
            height: visible ? implicitHeight : 0
            onTriggered: app.removeSelectionFromCollection(app.scopeValue)
        }
        HsMenuSeparator {}
        // --- The file ---
        HsMenuItem {
            iconName: "folderOpen"
            text: "打开所在文件夹"
            enabled: app.assets.selectionCount === 1
            onTriggered: files.reveal(app.assets.currentId)
        }
        HsMenuItem {
            iconName: "copy"
            text: "复制文件路径"
            enabled: app.assets.selectionCount === 1
            onTriggered: files.copyPath(app.assets.currentId)
        }
        HsMenuSeparator {}
        // --- Copies ---
        HsMenuItem {
            iconName: "shared"
            text: "复制到公用素材"
            // Not for what already is in the shared folder.
            visible: !contextMenu.inShared
            height: visible ? implicitHeight : 0
            enabled: files.sharedFolder !== "" && !files.busy
            onTriggered: files.copySelectionToShared()
        }
        HsMenuItem {
            iconName: "saveTo"
            text: "复制到文件夹…"
            enabled: !files.busy
            onTriggered: root.copyToRequested()
        }
        // --- Delete: shared assets belong to the team and are not removed from here ---
        HsMenuSeparator {
            visible: !contextMenu.inShared
            height: visible ? implicitHeight : 0
        }
        HsMenuItem {
            iconName: "trash"
            text: "移到回收站…"
            danger: true
            visible: !contextMenu.inShared
            height: visible ? implicitHeight : 0
            enabled: !files.busy
            onTriggered: root.trashRequested()
        }
    }

    GridView {
        id: grid

        readonly property int columns: root.listMode ? 1 : Math.max(1, Math.floor(width / root.tileSize))

        anchors.fill: parent
        anchors.margins: 12
        anchors.topMargin: 8
        anchors.bottomMargin: 0
        // Leaves a lane for the scroll bar, clear of the thumbnails.
        anchors.rightMargin: 20
        clip: true
        focus: true
        model: app.assets
        cellWidth: Math.floor(width / columns)
        cellHeight: root.listMode ? 52 : Math.round((cellWidth - 16) / 2) + 50
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: HsScrollBar {
            parent: root
            x: root.width - width - 3
            y: grid.y
            height: grid.height
        }

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            onWheel: event => root.resizeRequested(event.angleDelta.y > 0 ? 1 : -1)
        }
        // A mouse wheel moves one row of thumbnails per notch, or three of the
        // much lower list rows (the built-in step is far too little here). Touchpads keep
        // their own pixel-exact scrolling.
        WheelHandler {
            acceptedModifiers: Qt.NoModifier
            acceptedDevices: PointerDevice.Mouse
            onWheel: event => {
                const from = wheelScroll.running ? wheelScroll.to : grid.contentY
                const step = grid.cellHeight * (root.listMode ? 3 : 1) * event.angleDelta.y / 120
                const top = grid.originY
                const bottom = Math.max(top, grid.originY + grid.contentHeight - grid.height)
                wheelScroll.to = Math.max(top, Math.min(bottom, from - step))
                wheelScroll.restart()
            }
        }
        NumberAnimation {
            id: wheelScroll
            target: grid
            property: "contentY"
            duration: 140
            easing.type: Easing.OutCubic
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
            else if (event.key === Qt.Key_Delete && app.assets.selectionCount > 0 && !files.selectionInShared())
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

            readonly property bool broken: error !== "" && !missing
            readonly property var parts: detail.split(" · ")
            // "EXR · 16K" for a 16384-wide image; just the format until the size is known.
            readonly property string badge: {
                if (missing && thumbnail !== "")
                    return "文件不见了"
                if (broken || thumbnail === "")
                    return ""
                const width = parseInt(resolution)
                const format = parts[parts.length - 2]
                return width >= 1536 ? format + " · " + Math.round(width / 1024) + "K" : format
            }
            readonly property string facts: parts.slice(-2).join(" · ")

            width: grid.cellWidth
            height: grid.cellHeight

            Loader {
                anchors.fill: parent
                sourceComponent: root.listMode ? rowComponent : tileComponent
            }

            Component {
                id: tileComponent
                Item {
                    // The picture with rounded corners. An Image cannot round itself, so a
                    // frame in the background colour is laid over its corners.
                    Rectangle {
                        id: picture
                        x: 8
                        y: 8
                        width: parent.width - 16
                        height: Math.round(width / 2)
                        color: tile.broken ? Theme.dangerSoft : Theme.imageWell

                        Image {
                            anchors.fill: parent
                            source: tile.thumbnail
                            asynchronous: true
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 512
                            opacity: tile.missing ? 0.35 : 1
                        }
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 24
                            spacing: 6
                            visible: tile.thumbnail === ""

                            Icon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                visible: tile.broken
                                name: "alert"
                                size: 22
                                color: Theme.danger
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                color: tile.broken ? Theme.textPrimary : Theme.textSecondary
                                font.weight: tile.broken ? Font.DemiBold : Font.Normal
                                text: tile.missing ? "文件不见了" : tile.broken ? "文件损坏或格式不支持" : "正在生成缩略图…"
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                visible: tile.broken && picture.height > 110
                                color: Theme.danger
                                font.pixelSize: 12
                                text: tile.error
                            }
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -Theme.radius
                            radius: Theme.radius * 2
                            color: "transparent"
                            border.width: Theme.radius
                            border.color: Theme.window
                        }
                        // Soft glow, then the ring, when selected.
                        Rectangle {
                            visible: tile.selected
                            anchors.fill: parent
                            anchors.margins: -5
                            radius: Theme.radius + 5
                            color: "transparent"
                            border.width: 3
                            border.color: "#40f0b449"
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: tile.selected ? -2 : 0
                            radius: Theme.radius + (tile.selected ? 2 : 0)
                            color: "transparent"
                            border.width: tile.selected ? 2 : tile.broken || tileMouse.containsMouse ? 1 : 0
                            border.color: tile.selected ? Theme.accent : tile.broken ? "#5a2f2d"
                                : tileMouse.containsMouse ? "#4a4c54" : Theme.fieldLine
                        }
                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 8
                            visible: tile.favorite
                            width: 22
                            height: 22
                            radius: 11
                            color: "#b017181b"
                            Icon {
                                anchors.centerIn: parent
                                name: "star"
                                filled: true
                                color: Theme.accent
                                size: 13
                            }
                        }
                        Rectangle {
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 8
                            visible: tile.badge !== ""
                            width: badgeText.implicitWidth + 14
                            height: 20
                            radius: 5
                            color: "#c817181b"
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                text: tile.badge
                                color: tile.missing ? Theme.warning : Theme.textPrimary
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                    RowLayout {
                        x: 8
                        y: picture.y + picture.height + 9
                        width: parent.width - 16
                        spacing: 8
                        Text {
                            Layout.fillWidth: true
                            text: tile.name
                            elide: Text.ElideMiddle
                            color: Theme.textPrimary
                            font.weight: Font.Medium
                        }
                        Text {
                            visible: parent.width > 190
                            text: tile.facts
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
            }

            // List mode: a small picture, the name, then facts in fixed columns.
            Component {
                id: rowComponent
                Rectangle {
                    radius: Theme.radius
                    color: tile.selected ? Theme.accentSoft : tileMouse.containsMouse ? Theme.hover : "transparent"
                    border.width: tile.selected ? 1 : 0
                    border.color: Theme.accentLine

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 14
                        spacing: 14

                        Rectangle {
                            Layout.preferredWidth: 80
                            Layout.preferredHeight: 40
                            color: tile.broken ? Theme.dangerSoft : Theme.imageWell
                            Image {
                                anchors.fill: parent
                                source: tile.thumbnail
                                asynchronous: true
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 256
                                opacity: tile.missing ? 0.35 : 1
                            }
                            Icon {
                                anchors.centerIn: parent
                                visible: tile.broken
                                name: "alert"
                                size: 16
                                color: Theme.danger
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: tile.name
                            elide: Text.ElideMiddle
                            color: Theme.textPrimary
                            font.weight: Font.Medium
                        }
                        Text {
                            visible: tile.broken || tile.missing
                            Layout.maximumWidth: 320
                            elide: Text.ElideRight
                            text: tile.missing ? "文件不见了" : tile.error
                            color: tile.missing ? Theme.warning : Theme.danger
                            font.pixelSize: 12
                        }
                        Icon {
                            opacity: tile.favorite ? 1 : 0
                            name: "star"
                            filled: true
                            color: Theme.accent
                            size: 14
                        }
                        Text {
                            Layout.preferredWidth: 110
                            horizontalAlignment: Text.AlignRight
                            text: tile.resolution
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                        Text {
                            Layout.preferredWidth: 44
                            text: tile.parts[tile.parts.length - 2]
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                        Text {
                            Layout.preferredWidth: 70
                            horizontalAlignment: Text.AlignRight
                            text: tile.parts[tile.parts.length - 1]
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
            }

            MouseArea {
                id: tileMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                // Dragging a thumbnail takes the file along (into a 3D package,
                // a folder window...) instead of scrolling the grid.
                preventStealing: true
                property point pressedAt
                property bool dragStarted: false
                onPositionChanged: event => {
                    if (!(event.buttons & Qt.LeftButton) || dragStarted || tile.missing)
                        return
                    if (Math.abs(event.x - pressedAt.x) + Math.abs(event.y - pressedAt.y) < 12)
                        return
                    dragStarted = true
                    if (!tile.selected)
                        app.assets.select(tile.index)
                    files.dragSelection()
                }
                onReleased: dragStarted = false
                onPressed: event => {
                    pressedAt = Qt.point(event.x, event.y)
                    dragStarted = false
                    grid.forceActiveFocus()
                    if (event.button === Qt.RightButton) {
                        if (!tile.selected)
                            app.assets.select(tile.index)
                        contextMenu.popup()
                        return
                    }
                    // Pressing an already selected tile keeps the selection, so
                    // several files can be dragged together.
                    if (tile.selected && !(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)))
                        return
                    app.assets.select(tile.index, event.modifiers & Qt.ControlModifier,
                                      event.modifiers & Qt.ShiftModifier)
                }
                onClicked: event => {
                    // A plain click on one of several selected tiles narrows the selection to it.
                    if (event.button === Qt.LeftButton && !dragStarted && app.assets.selectionCount > 1
                            && !(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)))
                        app.assets.select(tile.index)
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
