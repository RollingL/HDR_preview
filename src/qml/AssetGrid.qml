import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The grid of thumbnails (frameless image tiles with caption below) and the
// tabular list view. Click to select (Ctrl and Shift extend the selection),
// double-click or Enter to open the preview.
FocusScope {
    id: root

    property int tileSize: 200
    property bool paneSliding: false
    // One asset per line with its facts in columns, instead of large thumbnails.
    property bool listMode: false
    // Filters that hide assets. Ordering by colour is not one of them.
    property bool hasActiveFilters: false
    signal openRequested(var assetId)
    signal newCollectionRequested()
    signal copyToRequested()
    signal trashRequested()
    signal clearFiltersRequested()
    signal feedback(string message)
    // Ctrl + wheel: positive steps mean larger thumbnails.
    signal resizeRequested(int steps)

    // Keep the same columns until both panels have settled. Anchor to a visible
    // selection, or to the top row if the user scrolled away from it.
    property int heldColumns: 0
    property var paneAnchor: 0
    onPaneSlidingChanged: {
        if (paneSliding && !listMode) {
            heldColumns = grid.columns
            const current = app.assets.currentId
            const item = current ? grid.itemAtIndex(app.assets.rowOf(current)) : null
            paneAnchor = item && item.y + item.height > grid.contentY && item.y < grid.contentY + grid.height
                ? current : app.assets.idAt(grid.indexAt(1, grid.contentY + 1))
        } else if (heldColumns) {
            heldColumns = 0
            Qt.callLater(restorePaneAnchor)
        }
    }
    function restorePaneAnchor() {
        if (!paneSliding && !listMode && paneAnchor && enabled)
            reveal(paneAnchor)
    }

    // Show the closest matches while trying colours, then return to the
    // exact scroll offset on Cancel. Sorting never changes the selection.
    property real colorScroll: 0
    function beginColorPreview() {
        wheelScroll.stop()
        grid.cancelFlick()
        colorScroll = grid.contentY - grid.originY
        grid.positionViewAtBeginning()
    }
    function restoreColorScroll() {
        grid.contentY = grid.originY + Math.min(colorScroll, Math.max(0, grid.contentHeight - grid.height))
    }

    // The list may have been reordered, or the asset removed, during preview.
    // Never jump to the row that used to hold it.
    function reveal(assetId) {
        const index = app.assets.rowOf(assetId)
        if (index < 0)
            return false
        wheelScroll.stop()
        grid.cancelFlick()
        grid.forceLayout()
        const before = grid.contentY
        grid.positionViewAtIndex(index, GridView.Contain)
        return Math.abs(grid.contentY - before) > 0.5
    }
    function returnToAsset(assetId) {
        grid.forceActiveFocus()
        if (assetId === app.assets.currentId && reveal(assetId) && !listMode) {
            highlightedId = assetId
            highlight.restart()
        }
    }
    property var highlightedId: 0
    property real glow: 0
    // The preview is still fading out on top (160 ms) when this starts, so the
    // frame first holds at full strength until the grid is in plain view.
    SequentialAnimation {
        id: highlight
        onFinished: root.highlightedId = 0

        PropertyAction {
            target: root
            property: "glow"
            value: 1
        }
        PauseAnimation {
            duration: 500
        }
        NumberAnimation {
            target: root
            property: "glow"
            to: 0
            duration: 700
            easing.type: Easing.InQuad
        }
    }

    // `extend` (Shift) selects everything on the way.
    function moveSelection(delta, extend) {
        const current = app.assets.rowOf(app.assets.currentId)
        const target = Math.max(0, Math.min(app.assets.count - 1, current < 0 ? 0 : current + delta))
        app.assets.select(target, false, extend === true)
        grid.positionViewAtIndex(target, GridView.Contain)
    }

    // In a narrow window the list gives up columns, so that the names stay
    // readable. The format goes first: the end of the name tells it, too.
    readonly property bool formatColumn: width >= 670
    readonly property bool sizeColumn: width >= 608

    function showMenuForReview() {
        contextMenu.popup(root, 420, 160)
    }

    // Deepest darkroom canvas behind all thumbnails and rows.
    Rectangle {
        anchors.fill: parent
        color: Theme.canvas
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
            onTriggered: {
                files.copyPath(app.assets.currentId)
                root.feedback("已复制完整文件路径")
            }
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

    // Sticky column header for list view, aligned with rowComponent's columns.
    Rectangle {
        id: listHeader
        visible: root.listMode && app.assets.count > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: visible ? 30 : 0
        color: Theme.canvas

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 34
            spacing: 14

            Text {
                Layout.preferredWidth: 80
                text: "缩略图"
                color: Theme.textSecondary
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Text {
                Layout.fillWidth: true
                text: "素材名称"
                color: Theme.textSecondary
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Item {
                Layout.preferredWidth: 14
            }
            Text {
                Layout.preferredWidth: 110
                horizontalAlignment: Text.AlignRight
                text: "分辨率"
                color: Theme.textSecondary
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Text {
                visible: root.formatColumn
                Layout.preferredWidth: 48
                horizontalAlignment: Text.AlignHCenter
                text: "格式"
                color: Theme.textSecondary
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Text {
                visible: root.sizeColumn
                Layout.preferredWidth: 72
                horizontalAlignment: Text.AlignRight
                text: "文件大小"
                color: Theme.textSecondary
                font.pixelSize: 11
                font.weight: Font.Medium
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

    GridView {
        id: grid
        objectName: "assetGridView"

        // The room for thumbnails: 12 to the left, and to the right a lane
        // for the scroll bar, clear of the thumbnails.
        readonly property int room: root.width - 32
        // Let two columns run up to 20% below the requested size. At the
        // minimum window width a single Ctrl+wheel step up still gives one.
        readonly property int columns: root.listMode ? 1 : root.heldColumns
            || Math.max(room >= 1.6 * root.tileSize ? 2 : 1, Math.floor(room / root.tileSize))

        // Thumbnails are exactly as wide as asked for, so the size follows the
        // slider smoothly instead of jumping whenever a column fits or drops
        // out. What is left of the row is shared between both sides.
        x: 12 + Math.floor((room - width) / 2)
        width: root.listMode ? room : columns * cellWidth
        anchors.top: listHeader.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: root.listMode ? 6 : 10
        anchors.bottomMargin: 4
        clip: true
        focus: true
        model: app.assets
        cellWidth: root.listMode ? room : Math.min(root.tileSize, Math.floor(room / columns))
        cellHeight: root.listMode ? 52 : Math.round((cellWidth - 16) / 2) + 46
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
        // A mouse wheel moves one row of thumbnails per notch, or two of the
        // much lower list rows (the built-in step is far too little here). Touchpads keep
        // their own pixel-exact scrolling.
        WheelHandler {
            acceptedModifiers: Qt.NoModifier
            acceptedDevices: PointerDevice.Mouse
            onWheel: event => {
                const from = wheelScroll.running ? wheelScroll.to : grid.contentY
                const step = grid.cellHeight * (root.listMode ? 2 : 1) * event.angleDelta.y / 120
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
            const extend = (event.modifiers & Qt.ShiftModifier) !== 0
            const page = columns * Math.max(1, Math.floor(height / cellHeight))
            if (event.key === Qt.Key_Right)
                root.moveSelection(1, extend)
            else if (event.key === Qt.Key_Left)
                root.moveSelection(-1, extend)
            else if (event.key === Qt.Key_Down)
                root.moveSelection(columns, extend)
            else if (event.key === Qt.Key_Up)
                root.moveSelection(-columns, extend)
            else if (event.key === Qt.Key_PageDown)
                root.moveSelection(page, extend)
            else if (event.key === Qt.Key_PageUp)
                root.moveSelection(-page, extend)
            else if (event.key === Qt.Key_Home)
                root.moveSelection(-app.assets.count, extend)
            else if (event.key === Qt.Key_End)
                root.moveSelection(app.assets.count, extend)
            else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && app.assets.currentId)
                root.openRequested(app.assets.currentId)
            else if (event.key === Qt.Key_A && (event.modifiers & Qt.ControlModifier))
                app.assets.selectAll()
            else if (event.key === Qt.Key_Delete && app.assets.selectionCount > 0 && !files.selectionInShared())
                files.busy ? files.explainBusy() : root.trashRequested()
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
            required property bool temporary
            required property bool favorite
            required property bool missing
            required property bool selected

            readonly property bool broken: error !== "" && !missing
            readonly property var parts: detail.split(" · ")
            readonly property string formatCode: parts.length >= 2 ? parts[parts.length - 2] : ""
            readonly property string fileSize: parts.length >= 1 ? parts[parts.length - 1] : ""
            // "EXR · 16K" for a 16384-wide image; just the format until the size is known.
            readonly property string badge: {
                if (missing && thumbnail !== "")
                    return "文件不见了"
                if (broken || thumbnail === "")
                    return ""
                const width = parseInt(resolution)
                return width >= 1536 ? formatCode + " · " + Math.round(width / 1024) + "K" : formatCode
            }
            readonly property string facts: parts.slice(-2).join(" · ")
            readonly property bool tileHovered: tileMouse.containsMouse

            width: grid.cellWidth
            height: grid.cellHeight

            Loader {
                anchors.fill: parent
                sourceComponent: root.listMode ? rowComponent : tileComponent
            }

            // Frameless gallery tile: crisp rounded 2:1 HDRI preview directly on
            // the darkroom canvas, with filename and file size neatly below.
            Component {
                id: tileComponent
                Item {
                    Rectangle {
                        id: picture
                        x: 8
                        y: 6
                        width: parent.width - 16
                        height: Math.round(width / 2)
                        color: tile.broken ? Theme.dangerSoft : Theme.thumbWell

                        // Subtle darkroom shimmer while a newly imported thumbnail is being built.
                        Item {
                            id: shimmerBox
                            anchors.fill: parent
                            clip: true
                            visible: tile.thumbnail === "" && !tile.broken && !tile.missing

                            Rectangle {
                                id: shimmerBand
                                width: Math.max(64, parent.width * 0.48)
                                height: parent.height
                                x: -width
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: "transparent" }
                                    GradientStop { position: 0.5; color: Theme.dark ? "#14ffffff" : "#80ffffff" }
                                    GradientStop { position: 1.0; color: "transparent" }
                                }

                                NumberAnimation on x {
                                    running: shimmerBox.visible
                                    loops: Animation.Infinite
                                    from: -shimmerBand.width
                                    to: shimmerBox.width
                                    duration: 1350
                                    easing.type: Easing.InOutQuad
                                }
                            }
                        }

                        Image {
                            anchors.fill: parent
                            source: tile.thumbnail
                            retainWhileLoading: true
                            asynchronous: true
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 512
                            opacity: tile.missing ? 0.35 : status === Image.Ready || status === Image.Loading ? 1 : 0

                            Behavior on opacity {
                                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                            }
                        }

                        // Subtle bottom scrim so corner badges stay readable over bright skies.
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 30
                            visible: tile.thumbnail !== "" && !tile.broken
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: "transparent" }
                                GradientStop { position: 1.0; color: "#8c000000" }
                            }
                        }

                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 24
                            spacing: 6
                            visible: tile.thumbnail === ""

                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                visible: tile.broken
                                width: 28
                                height: 28
                                radius: 14
                                color: Theme.dangerSoft
                                Icon {
                                    anchors.centerIn: parent
                                    name: "alert"
                                    size: 16
                                    color: Theme.danger
                                }
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                color: tile.broken ? Theme.textPrimary : Theme.textSecondary
                                font.pixelSize: 12
                                font.weight: tile.broken ? Font.DemiBold : Font.Normal
                                text: tile.missing ? "文件不见了" : tile.temporary ? "暂时读不到，稍后自动重试"
                                    : tile.broken ? "文件损坏或格式不支持" : "正在生成缩略图…"
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                visible: tile.broken && picture.height > 110
                                color: Theme.danger
                                font.pixelSize: 11
                                text: tile.error
                            }
                        }

                        // Rounds the image corners seamlessly into the darkroom canvas.
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -Theme.radius
                            radius: Theme.radius * 2
                            color: "transparent"
                            border.width: Theme.radius
                            border.color: Theme.canvas
                        }

                        // Subtle outer aura when selected.
                        Rectangle {
                            visible: tile.selected
                            anchors.fill: parent
                            anchors.margins: -3
                            radius: Theme.radius + 3
                            color: "transparent"
                            border.width: 2
                            border.color: root.highlightedId === tile.assetId
                                ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, Theme.accentGlow.a + 0.7 * root.glow)
                                : Theme.accentGlow
                        }

                        // Crisp hairline border: keeps dark night HDRIs legible and highlights focus.
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: tile.selected ? -1 : 0
                            radius: Theme.radius + (tile.selected ? 1 : 0)
                            color: "transparent"
                            border.width: tile.selected ? 2 : 1
                            border.color: tile.selected ? Theme.accent
                                : tile.broken ? Theme.dangerLine
                                : tile.tileHovered ? Theme.borderStrong : Theme.line

                            Behavior on border.color {
                                ColorAnimation { duration: 110 }
                            }
                        }

                        // Format and resolution badge (e.g. EXR · 16K).
                        Rectangle {
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 7
                            visible: tile.badge !== ""
                            width: badgeText.implicitWidth + 12
                            height: 19
                            radius: 5
                            color: Theme.scrim
                            border.width: 1
                            border.color: Theme.scrimLine
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                text: tile.badge
                                color: tile.missing ? "#e5b54b" : Theme.onImage
                                font.pixelSize: 10
                                font.weight: Font.DemiBold

                                Binding {
                                    target: badgeText
                                    property: "font.family"
                                    when: !tile.missing
                                    value: Theme.monoFamily
                                }
                            }
                        }
                    }

                    // Caption row directly beneath the frameless image.
                    RowLayout {
                        x: 9
                        y: picture.y + picture.height + 8
                        width: parent.width - 18
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            text: tile.name
                            elide: Text.ElideMiddle
                            color: tile.selected ? Theme.textPrimary : Theme.textBody
                            font.pixelSize: 13
                            font.weight: tile.selected ? Font.DemiBold : Font.Medium
                        }
                        Text {
                            visible: parent.width > 180
                            // Avoid repeating the format when the image corner badge already shows it.
                            text: tile.badge !== "" && !tile.missing ? tile.fileSize : tile.facts
                            color: tile.selected ? Theme.accentInk : Theme.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 11
                        }
                    }
                }
            }

            // List mode: rounded thumbnail, name, and monospace facts aligned under listHeader.
            Component {
                id: rowComponent
                Rectangle {
                    id: rowBg
                    anchors.fill: parent
                    anchors.topMargin: 2
                    anchors.bottomMargin: 2
                    radius: Theme.radius
                    color: tile.selected ? Theme.listSelected
                        : tileMouse.containsMouse ? Theme.listHover : Theme.canvas
                    border.width: tile.selected ? 1 : 0
                    border.color: Theme.accentLine

                    Behavior on color {
                        ColorAnimation { duration: 100 }
                    }

                    // Slim left accent indicator on selected rows.
                    Rectangle {
                        visible: tile.selected
                        x: 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: 2.5
                        height: parent.height - 16
                        radius: 2
                        color: Theme.accent
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 14
                        spacing: 14

                        Rectangle {
                            Layout.preferredWidth: 80
                            Layout.preferredHeight: 36
                            color: tile.broken ? Theme.dangerSoft : Theme.thumbWell

                            Image {
                                anchors.fill: parent
                                source: tile.thumbnail
                                retainWhileLoading: true
                                asynchronous: true
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 256
                                opacity: tile.missing ? 0.35 : status === Image.Ready || status === Image.Loading ? 1 : 0

                                Behavior on opacity {
                                    NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                                }
                            }
                            Icon {
                                anchors.centerIn: parent
                                visible: tile.broken
                                name: "alert"
                                size: 15
                                color: Theme.danger
                            }
                            // Corner mask matches the opaque row fill and stays 2 px clear of rowBg's border.
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: -4
                                radius: 8
                                color: "transparent"
                                border.width: 4
                                border.color: rowBg.color
                            }
                            Rectangle {
                                anchors.fill: parent
                                radius: 4
                                color: "transparent"
                                border.width: 1
                                border.color: tile.broken ? Theme.dangerLine : Theme.fieldLine
                            }
                        }

                        Text {
                            objectName: "listName"
                            Layout.fillWidth: true
                            text: tile.name
                            elide: Text.ElideMiddle
                            color: Theme.textPrimary
                            font.weight: tile.selected ? Font.DemiBold : Font.Medium
                        }
                        Text {
                            visible: tile.broken || tile.missing
                            Layout.maximumWidth: 280
                            elide: Text.ElideRight
                            text: tile.missing ? "文件不见了" : tile.error
                            color: tile.missing ? Theme.warning : Theme.danger
                            font.pixelSize: 12
                        }
                        Icon {
                            opacity: tile.favorite ? 1 : 0
                            name: "star"
                            filled: true
                            color: Theme.sun
                            size: 14
                        }
                        Text {
                            Layout.preferredWidth: 110
                            horizontalAlignment: Text.AlignRight
                            text: tile.resolution !== "" ? tile.resolution : "—"
                            color: Theme.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 12
                        }
                        Item {
                            visible: root.formatColumn
                            Layout.preferredWidth: 48
                            Layout.preferredHeight: 20
                            Rectangle {
                                anchors.centerIn: parent
                                visible: tile.formatCode !== ""
                                width: fmtLabel.implicitWidth + 12
                                height: 20
                                radius: 5
                                color: Theme.veil(0.07)
                                Text {
                                    id: fmtLabel
                                    anchors.centerIn: parent
                                    text: tile.formatCode
                                    color: tile.formatCode === "EXR" ? Theme.exrBadge : Theme.hdrBadge
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                        Text {
                            visible: root.sizeColumn
                            Layout.preferredWidth: 72
                            horizontalAlignment: Text.AlignRight
                            text: tile.fileSize
                            color: tile.selected ? Theme.accentInk : Theme.textSecondary
                            font.family: Theme.monoFamily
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
                // The star takes plain clicks only. Dragging, double-clicking and
                // Ctrl / Shift selection that start on it work as anywhere on the tile.
                // dragStarted is cleared on release, before the click arrives.
                property bool dragged: false
                property bool starPressed: false
                property bool starToggled: false
                readonly property bool overStar: containsMouse && onStar(mouseX, mouseY)
                function onStar(x, y) {
                    return favBadge.visible && x >= favBadge.x && x < favBadge.x + favBadge.width
                        && y >= favBadge.y && y < favBadge.y + favBadge.height
                }
                function toggleFavorite() {
                    const next = !tile.favorite
                    // Says so only once it is saved; a failure shows in the status bar.
                    if (app.setFavorite(tile.assetId, next))
                        root.feedback(next ? "已加入收藏" : "已取消收藏")
                }
                cursorShape: overStar ? Qt.PointingHandCursor : Qt.ArrowCursor
                onPositionChanged: event => {
                    if (!(event.buttons & Qt.LeftButton) || dragStarted || tile.missing)
                        return
                    if (Math.abs(event.x - pressedAt.x) + Math.abs(event.y - pressedAt.y) < 12)
                        return
                    dragStarted = true
                    dragged = true
                    if (!tile.selected)
                        app.assets.select(tile.index)
                    files.dragSelection()
                }
                onReleased: dragStarted = false
                onPressed: event => {
                    pressedAt = Qt.point(event.x, event.y)
                    dragStarted = false
                    dragged = false
                    grid.forceActiveFocus()
                    starPressed = event.button === Qt.LeftButton && onStar(event.x, event.y)
                        && !(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))
                    // A click on the star leaves the selection alone.
                    if (starPressed)
                        return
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
                    if (starPressed && !dragged) {
                        starToggled = true
                        toggleFavorite()
                        return
                    }
                    // A plain click on one of several selected tiles narrows the selection to it.
                    if (event.button === Qt.LeftButton && !dragged && app.assets.selectionCount > 1
                            && !(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)))
                        app.assets.select(tile.index)
                }
                onDoubleClicked: event => {
                    if (event.button !== Qt.LeftButton || tile.missing)
                        return
                    // The first click of a double-click on the star toggled it: put that back.
                    if (starPressed && starToggled) {
                        starToggled = false
                        app.setFavorite(tile.assetId, !tile.favorite)
                    }
                    if (starPressed && !tile.selected)
                        app.assets.select(tile.index)
                    root.openRequested(tile.assetId)
                }
            }

            // Quick favourite toggle at the top-right corner of the image. It only draws;
            // tileMouse handles the mouse (see starPressed there).
            Rectangle {
                id: favBadge
                objectName: "favoriteStar"
                anchors.right: parent.right
                anchors.rightMargin: 15
                anchors.top: parent.top
                anchors.topMargin: 13
                z: 2
                width: 24
                height: 24
                radius: 12
                opacity: tile.favorite ? 1 : tile.tileHovered ? 0.92 : 0
                visible: !root.listMode && !tile.missing
                scale: tileMouse.overStar ? (tileMouse.pressed ? 0.88 : 1.08) : 1.0
                color: tileMouse.overStar ? "#dc1a1d24" : "#b80c0d10"
                border.width: 1
                border.color: tile.favorite ? Theme.accentLine : tileMouse.overStar ? "#2bffffff" : Theme.scrimLine

                Behavior on opacity {
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    NumberAnimation { duration: 100; easing.type: Easing.OutCubic }
                }
                Behavior on border.color {
                    ColorAnimation { duration: 110 }
                }

                Icon {
                    anchors.centerIn: parent
                    name: "star"
                    filled: tile.favorite
                    color: tile.favorite || tileMouse.overStar ? "#f0b354" : Theme.onImage
                    size: 12
                }

                HsToolTip {
                    parent: favBadge
                    visible: tileMouse.overStar && !tileMouse.pressed
                    delay: 450
                    text: tile.favorite ? "取消收藏" : "加入收藏"
                }
            }
        }
    }

    // Shown when there is nothing to list.
    Column {
        anchors.centerIn: parent
        spacing: 10
        visible: app.assets.count === 0

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 48
            height: 48
            radius: 24
            color: Theme.field
            border.width: 1
            border.color: Theme.line
            Icon {
                anchors.centerIn: parent
                name: app.folders.length === 0 ? "folder" : "image"
                size: 22
                color: Theme.textSecondary
            }
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            color: Theme.textPrimary
            font.pixelSize: 15
            font.weight: Font.Medium
            text: app.folders.length === 0 ? "图库还是空的" : "这里没有符合条件的素材"
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            color: Theme.textSecondary
            font.pixelSize: 12
            visible: app.folders.length === 0 || root.hasActiveFilters
            text: app.folders.length === 0
                ? "在左边“文件夹”旁点 +，添加存放 HDR / EXR 的文件夹"
                : "当前筛选条件没有匹配到素材，可以一键清除后查看全部"
        }
        HsButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: app.folders.length > 0 && root.hasActiveFilters
            kind: "tinted"
            iconName: "close"
            text: "清除筛选条件"
            onClicked: root.clearFiltersRequested()
        }
    }
}
