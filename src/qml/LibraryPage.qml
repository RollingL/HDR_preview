import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The main screen: sidebar, toolbar with filters and sorting, the asset grid,
// status bar, and the detail panel.
Item {
    id: root

    signal openRequested(var assetId)
    // A dialog of this page has closed completely.
    signal dialogClosed()
    property real tileSize: 280
    property bool listMode: false
    property int sidebarWidth: 236
    property int detailWidth: 300
    property bool detailOpen: true
    property bool paneDragging: false
    property bool layoutReady: false

    // Keep the centre asset view at least 500 px wide at any window size.
    readonly property int effectiveSidebarWidth: Math.max(
        200, Math.min(sidebarWidth, Math.max(200, width - 500 - (detailOpen ? 270 : 0) - 2)))
    readonly property int effectiveDetailWidth: detailOpen
        ? Math.max(270, Math.min(detailWidth, Math.max(270, width - 500 - effectiveSidebarWidth - 2)))
        : 0

    readonly property bool favoritesFilterActive: app.favoritesOnly && app.scopeKind !== "favorites"
    // Filters hide assets; ordering by colour hides nothing. Both show in the bar.
    readonly property bool hidingFilters: app.search !== "" || app.formatFilter !== ""
        || app.minimumWidth > 0 || favoritesFilterActive
    readonly property bool hasActiveFilters: hidingFilters || app.matchingColor
    readonly property bool colorOnlyActive: app.matchingColor && !hidingFilters

    // What the status bar has to warn about: data that could not be opened,
    // or a change that could not be saved.
    readonly property string trouble: app.errorText !== "" ? app.errorText : app.problemText

    function clearAllFilters() {
        app.search = ""
        app.formatFilter = ""
        app.minimumWidth = 0
        app.favoritesOnly = false
        if (app.matchingColor)
            app.clearMatchColor()
    }

    function colorLabel(color) {
        const presets = colorButton.presets
        for (let i = 0; i < presets.length; ++i) {
            if (Qt.colorEqual(color, presets[i].color))
                return presets[i].name
        }
        return color.toString().toUpperCase()
    }

    // View and layout preferences are remembered across restarts.
    onTileSizeChanged: saveTileSize.restart()
    onListModeChanged: if (layoutReady) app.setPreference("listMode", listMode ? "1" : "0")
    onDetailOpenChanged: if (layoutReady) app.setPreference("detailOpen", detailOpen ? "1" : "0")
    Component.onCompleted: {
        tileSize = Math.max(140, Math.min(420, Number(app.preference("tileSize", "280")) || 280))
        listMode = app.preference("listMode", "0") === "1"
        sidebarWidth = Math.max(200, Math.min(340, Number(app.preference("sidebarWidth", "236")) || 236))
        detailWidth = Math.max(270, Math.min(400, Number(app.preference("detailWidth", "300")) || 300))
        detailOpen = app.preference("detailOpen", "1") !== "0"
        Qt.callLater(() => { root.layoutReady = true })
    }
    // Dragging the slider changes the size many times a second.
    Timer {
        id: saveTileSize
        interval: 400
        onTriggered: app.setPreference("tileSize", String(Math.round(root.tileSize)))
    }
    // Saved the moment a drag ends: the window may close right after.
    function savePaneWidths() {
        app.setPreference("sidebarWidth", String(root.sidebarWidth))
        app.setPreference("detailWidth", String(root.detailWidth))
    }
    // Called when the window closes: nothing waits for a timer.
    function savePending() {
        savePaneWidths()
        if (saveTileSize.running) {
            saveTileSize.stop()
            app.setPreference("tileSize", String(Math.round(root.tileSize)))
        }
    }

    // Called before the window closes. False when a typed note could not be saved.
    function saveNotes() {
        return detailPanel.saveAllNotes()
    }

    Shortcut {
        sequence: "Ctrl+I"
        // Not while the preview fades in over this page, which is still visible then.
        enabled: root.enabled
        onActivated: root.detailOpen = !root.detailOpen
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
        objectName: "duplicatesDialog"
        // The dialog steps aside for the preview and comes back afterwards.
        onOpenRequested: assetId => {
            root.resumeDuplicates = true
            duplicatesDialog.keepResults = true
            duplicatesDialog.close()
            root.openRequested(assetId)
        }
        onClosed: root.dialogClosed()
    }
    property bool resumeDuplicates: false
    // Called when the preview closes and this page shows again.
    function resumed(assetId) {
        if (resumeDuplicates) {
            resumeDuplicates = false
            // Back before the dialog had faded out, its onClosed never ran:
            // the results were kept for this return only.
            duplicatesDialog.keepResults = false
            duplicatesDialog.open()
        } else if (assetId) {
            grid.returnToAsset(assetId)
        }
    }

    // 1 px visual hairline with a wider invisible hit strip and amber hover guide.
    component SplitterHandle: Item {
        id: handle
        property string tip: ""
        signal dragStarted()
        signal dragMoved(real delta)
        signal dragEnded()
        signal resetRequested()

        Layout.preferredWidth: 1
        Layout.fillHeight: true
        z: 5

        Rectangle {
            anchors.fill: parent
            color: Theme.line
        }
        Rectangle {
            x: 0
            width: 2
            height: parent.height
            color: Theme.accent
            opacity: dragArea.pressed ? 0.95 : dragArea.containsMouse ? 0.7 : 0

            Behavior on opacity {
                NumberAnimation { duration: 120 }
            }
        }
        MouseArea {
            id: dragArea
            anchors.fill: parent
            anchors.leftMargin: -3
            anchors.rightMargin: -3
            hoverEnabled: true
            cursorShape: Qt.SplitHCursor
            property real startX: 0
            onPressed: event => {
                startX = mapToItem(root, event.x, 0).x
                handle.dragStarted()
            }
            onPositionChanged: event => {
                if (pressed)
                    handle.dragMoved(mapToItem(root, event.x, 0).x - startX)
            }
            onReleased: handle.dragEnded()
            // The handle went away mid-drag (the panel was folded): no release follows.
            onCanceled: handle.dragEnded()
            onDoubleClicked: handle.resetRequested()
        }
        HsToolTip {
            parent: handle
            visible: handle.tip !== "" && dragArea.containsMouse && !dragArea.pressed
            delay: 750
            text: handle.tip
        }
    }

    component ToolbarDivider: Rectangle {
        implicitWidth: 1
        implicitHeight: 16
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
        else if (what === "color" || what === "wheel")
            colorButton.open(what === "wheel")
        else if (what === "colorBlue")
            app.matchColor = "#5b9bea"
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
            Layout.preferredWidth: root.effectiveSidebarWidth
            Layout.fillHeight: true
            onDuplicatesRequested: duplicatesDialog.open()
            onSettingsRequested: settingsDialog.open()

            Behavior on Layout.preferredWidth {
                enabled: root.layoutReady && !root.paneDragging
                NumberAnimation { id: sidebarSlide; duration: 180; easing.type: Easing.OutCubic }
            }
        }

        SplitterHandle {
            objectName: "sidebarHandle"
            property int startWidth: 236
            tip: "拖动调整左侧栏宽度，双击恢复默认"
            onDragStarted: {
                startWidth = root.effectiveSidebarWidth
                root.paneDragging = true
            }
            onDragMoved: delta => {
                const maxW = Math.min(340, Math.max(200, root.width - 500 - (root.detailOpen ? 270 : 0) - 2))
                root.sidebarWidth = Math.max(200, Math.min(maxW, Math.round(startWidth + delta)))
            }
            onDragEnded: {
                root.paneDragging = false
                root.savePaneWidths()
            }
            onResetRequested: {
                root.sidebarWidth = 236
                root.savePaneWidths()
                toast.show("已重置左侧栏宽度")
            }
        }

        ColumnLayout {
            id: centre
            objectName: "centre"
            Layout.fillWidth: true
            Layout.fillHeight: true
            // The window never gets narrower than sidebar + this + detail panel
            // (see Main.qml), so the detail panel is never pushed out of view.
            Layout.minimumWidth: 500
            spacing: 0
            // The switch between grid and list and the detail panel's button at
            // the end of the toolbar always keep their place. What is left over
            // decides the rest: as the window narrows the size slider goes first,
            // then the buttons' labels, then the size filter. All widths here are
            // the full ones, so nothing depends on what is showing now.
            readonly property real toolbarRoom: width - 32
            // Exact width added when the favourites button expands from icon-only to icon + label
            // (14 px icon + 6 px spacing + 24 px padding - 34 px compact width = 10 px, plus 4 px margin).
            readonly property real favoritesExtra: favoritesMetrics.advanceWidth + 14
            readonly property real needBare: 90 + 5 + 88 + sortDirection.implicitWidth
                + colorButton.compactWidth + (Theme.controlHeight + 4)
                + viewSwitch.implicitWidth + detailToggle.implicitWidth + 8 * 8
            readonly property real needWithSize: needBare + 108 + 8
            readonly property real needWithLabels: needWithSize + 6 + 24 + colorButton.labelExtra + favoritesExtra
            readonly property real needWithSlider: needWithLabels + 132 + 8
            readonly property bool showSizeFilter: toolbarRoom >= needWithSize
            readonly property bool compact: toolbarRoom < needWithLabels
            readonly property bool showSizeSlider: !root.listMode && toolbarRoom >= needWithSlider

            TextMetrics {
                id: favoritesMetrics
                font: favoritesButton.font
                text: "仅收藏"
            }

            // Dedicated chrome bar so scrolling thumbnails clip crisply beneath it.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                color: Theme.panel

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 8

                    HsComboBox {
                        Layout.preferredWidth: centre.compact ? 90 : 96
                        active: app.formatFilter !== ""
                        model: [{ text: "全部格式", value: "" }, { text: "HDR", value: "hdr" }, { text: "EXR", value: "exr" }]
                        textRole: "text"
                        valueRole: "value"
                        currentIndex: app.formatFilter === "hdr" ? 1 : app.formatFilter === "exr" ? 2 : 0
                        onActivated: app.formatFilter = currentValue
                    }
                    HsComboBox {
                        Layout.preferredWidth: 108
                        visible: centre.showSizeFilter
                        active: app.minimumWidth > 0
                        model: [{ text: "全部尺寸", value: 0 }, { text: "4K 及以上", value: 4096 },
                                { text: "8K 及以上", value: 8192 }, { text: "16K 及以上", value: 16384 }]
                        textRole: "text"
                        valueRole: "value"
                        currentIndex: app.minimumWidth >= 16384 ? 3 : app.minimumWidth >= 8192 ? 2 : app.minimumWidth >= 4096 ? 1 : 0
                        onActivated: app.minimumWidth = currentValue
                    }

                    ToolbarDivider {
                        Layout.leftMargin: 2
                        Layout.rightMargin: 2
                    }

                    HsComboBox {
                        id: sortBox
                        Layout.preferredWidth: centre.compact ? 88 : 112
                        // Ordering by colour takes the place of the usual order.
                        enabled: app.scopeKind !== "recent" && !app.matchingColor
                        model: ["按名称", "按分辨率", "按文件大小", "按修改时间", "按添加时间"]
                        currentIndex: app.sortKey
                        onActivated: index => app.sortKey = index
                    }
                    HsButton {
                        id: sortDirection
                        enabled: app.scopeKind !== "recent" && !app.matchingColor
                        implicitWidth: Theme.controlHeight
                        iconName: app.sortDescending ? "sortDesc" : "sortAsc"
                        Accessible.name: "排序方向"
                        tip: app.sortDescending ? "现在从大到小，点一下反过来" : "现在从小到大，点一下反过来"
                        onClicked: app.sortDescending = !app.sortDescending
                    }

                    ColorMatchButton {
                        id: colorButton
                        onPreviewStarted: grid.beginColorPreview()
                        onPreviewCanceled: grid.restoreColorScroll()
                        compact: centre.compact
                    }

                    HsButton {
                        id: favoritesButton
                        readonly property bool on: app.favoritesOnly || app.scopeKind === "favorites"
                        // "Favourites" scope already shows nothing else.
                        enabled: app.scopeKind !== "favorites"
                        kind: on ? "tinted" : "plain"
                        iconName: "star"
                        iconFilled: on
                        iconColor: on ? Theme.sun : Theme.textSecondary
                        text: centre.compact ? "" : "仅收藏"
                        Accessible.name: "仅收藏"
                        tip: "仅收藏：只显示当前位置里收藏过的素材"
                        tipDelay: 600
                        onClicked: app.favoritesOnly = !app.favoritesOnly
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    // Thumbnail size. Ctrl + wheel over the grid does the same.
                    RowLayout {
                        spacing: 6
                        visible: centre.showSizeSlider
                        Icon {
                            name: "zoomOut"
                            size: 14
                            color: Theme.textSecondary
                        }
                        HsSlider {
                            id: sizeSlider
                            objectName: "sizeSlider"
                            implicitWidth: 92
                            from: 140
                            to: 420
                            value: root.tileSize
                            Accessible.name: "缩略图大小"
                            onMoved: root.tileSize = value

                            HsToolTip {
                                parent: sizeSlider
                                visible: sizeSlider.hovered && !sizeSlider.pressed
                                text: "缩略图大小（也可以按住 Ctrl 滚动鼠标滚轮）"
                            }
                        }
                        Icon {
                            name: "zoomIn"
                            size: 14
                            color: Theme.textSecondary
                        }
                    }

                    // Segmented switch with a sliding indicator between grid and list modes.
                    Rectangle {
                        id: viewSwitch
                        objectName: "viewSwitch"
                        implicitWidth: 64
                        implicitHeight: Theme.controlHeight
                        radius: Theme.radius
                        color: Theme.fieldDeep
                        border.width: 1
                        border.color: Theme.fieldLine

                        Rectangle {
                            x: root.listMode ? 33 : 3
                            y: 3
                            width: 28
                            height: parent.height - 6
                            radius: Theme.radiusSmall
                            color: Theme.raised
                            border.width: 1
                            border.color: Theme.fieldLine

                            Behavior on x {
                                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                            }
                        }

                        Row {
                            anchors.centerIn: parent
                            spacing: 2
                            Repeater {
                                model: [{ icon: "grid", list: false, tip: "网格" }, { icon: "list", list: true, tip: "列表" }]
                                Item {
                                    id: segBtn
                                    required property var modelData
                                    readonly property bool active: root.listMode === modelData.list

                                    width: 28
                                    height: Theme.controlHeight - 6

                                    Icon {
                                        anchors.centerIn: parent
                                        name: segBtn.modelData.icon
                                        size: 14
                                        color: segBtn.active ? Theme.accent
                                            : segMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary

                                        Behavior on color {
                                            ColorAnimation { duration: 120 }
                                        }
                                    }
                                    MouseArea {
                                        id: segMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.listMode = segBtn.modelData.list
                                    }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: segBtn.modelData.tip
                                    HsToolTip {
                                        parent: segBtn
                                        visible: segMouse.containsMouse
                                        text: segBtn.modelData.tip
                                    }
                                }
                            }
                        }
                    }

                    // Collapses or restores the right detail panel so the grid can take the full width.
                    HsButton {
                        id: detailToggle
                        objectName: "detailToggle"
                        implicitWidth: Theme.controlHeight
                        kind: root.detailOpen ? "tinted" : "plain"
                        iconName: "panelRight"
                        iconColor: root.detailOpen ? Theme.accentInk : Theme.textSecondary
                        Accessible.name: root.detailOpen ? "收起详情栏" : "展开详情栏"
                        tip: root.detailOpen ? "收起详情栏（Ctrl+I）" : "展开详情栏（Ctrl+I）"
                        onClicked: root.detailOpen = !root.detailOpen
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

            // On-demand active filter & colour-order ribbon: takes zero height while idle.
            Rectangle {
                id: filterRibbon
                Layout.fillWidth: true
                Layout.preferredHeight: root.hasActiveFilters ? 36 : 0
                clip: true
                color: Theme.panel
                opacity: root.hasActiveFilters ? 1 : 0
                visible: Layout.preferredHeight > 0 || root.hasActiveFilters

                Behavior on Layout.preferredHeight {
                    NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 140 }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 8

                    Text {
                        text: root.colorOnlyActive ? "颜色排序" : "当前筛选"
                        color: Theme.textSecondary
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }

                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: chipRow.implicitWidth
                        contentHeight: height
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Row {
                            id: chipRow
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6

                            Chip {
                                visible: app.search !== ""
                                selected: true
                                removable: true
                                text: "搜索：" + app.search
                                onRemoved: app.search = ""
                            }
                            Chip {
                                visible: app.formatFilter !== ""
                                selected: true
                                removable: true
                                text: "格式：" + app.formatFilter.toUpperCase()
                                onRemoved: app.formatFilter = ""
                            }
                            Chip {
                                visible: app.minimumWidth > 0
                                selected: true
                                removable: true
                                text: "分辨率：" + Math.round(app.minimumWidth / 1024) + "K+"
                                onRemoved: app.minimumWidth = 0
                            }
                            Chip {
                                visible: root.favoritesFilterActive
                                selected: true
                                removable: true
                                text: "仅看收藏"
                                onRemoved: app.favoritesOnly = false
                            }
                            Chip {
                                visible: app.matchingColor
                                selected: true
                                removable: true
                                swatch: app.matchingColor ? app.matchColor : "transparent"
                                text: "颜色：" + (app.matchingColor ? root.colorLabel(app.matchColor) : "")
                                onRemoved: app.clearMatchColor()
                            }
                        }
                    }

                    HsButton {
                        kind: "ghost"
                        implicitHeight: 24
                        leftPadding: 8
                        rightPadding: 8
                        font.pixelSize: 12
                        text: "清空筛选"
                        onClicked: root.clearAllFilters()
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

            // Asset grid + floating non-blocking toast pill anchored over the bottom of the grid.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                AssetGrid {
                    id: grid
                    anchors.fill: parent
                    listMode: root.listMode
                    paneSliding: sidebarSlide.running || detailSlide.running
                    hasActiveFilters: root.hidingFilters
                    focus: true
                    tileSize: root.tileSize
                    onResizeRequested: steps => root.tileSize = Math.max(sizeSlider.from, Math.min(sizeSlider.to, root.tileSize + steps * 30))
                    onOpenRequested: assetId => root.openRequested(assetId)
                    onCopyToRequested: copyTarget.open()
                    onTrashRequested: confirmTrash.open()
                    onClearFiltersRequested: root.clearAllFilters()
                    onFeedback: msg => toast.show(msg)
                    onNewCollectionRequested: {
                        newCollection.text = ""
                        newCollection.open()
                    }
                }

                HsToast {
                    id: toast
                    objectName: "toast"
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    z: 20
                }
            }

            // Grounded studio status footer.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                Layout.maximumHeight: 30
                color: Theme.panel

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: Theme.line
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 9

                    Item {
                        implicitWidth: 12
                        implicitHeight: 12
                        readonly property color dotColor: root.trouble !== "" ? Theme.danger
                            : files.busy ? Theme.accent : Theme.good

                        Rectangle {
                            id: statusHalo
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            radius: 6
                            color: parent.dotColor
                            opacity: 0.22

                            SequentialAnimation {
                                running: files.busy
                                loops: Animation.Infinite
                                onRunningChanged: {
                                    if (!running) {
                                        statusHalo.scale = 1.0
                                        statusHalo.opacity = 0.22
                                    }
                                }
                                ParallelAnimation {
                                    NumberAnimation {
                                        target: statusHalo
                                        property: "scale"
                                        from: 1.0
                                        to: 1.55
                                        duration: 750
                                        easing.type: Easing.InOutSine
                                    }
                                    NumberAnimation {
                                        target: statusHalo
                                        property: "opacity"
                                        from: 0.42
                                        to: 0.08
                                        duration: 750
                                        easing.type: Easing.InOutSine
                                    }
                                }
                                ParallelAnimation {
                                    NumberAnimation {
                                        target: statusHalo
                                        property: "scale"
                                        from: 1.55
                                        to: 1.0
                                        duration: 750
                                        easing.type: Easing.InOutSine
                                    }
                                    NumberAnimation {
                                        target: statusHalo
                                        property: "opacity"
                                        from: 0.08
                                        to: 0.42
                                        duration: 750
                                        easing.type: Easing.InOutSine
                                    }
                                }
                            }
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 6
                            height: 6
                            radius: 3
                            color: parent.dotColor
                        }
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
                        implicitHeight: 22
                        text: "取消"
                        onClicked: files.cancel()
                    }
                    Text {
                        visible: !files.busy && app.assets.selectionCount > 1
                        text: "已选 " + app.assets.selectionCount + " 项 ·"
                        color: Theme.accentInk
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                    Text {
                        visible: !files.busy
                        text: "共 " + app.assets.count + " 个素材"
                        color: Theme.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                }
            }
        }

        SplitterHandle {
            visible: root.detailOpen
            objectName: "detailHandle"
            property int startWidth: 300
            tip: "拖动调整详情栏宽度，双击恢复默认"
            onDragStarted: {
                startWidth = root.effectiveDetailWidth
                root.paneDragging = true
            }
            onDragMoved: delta => {
                const maxW = Math.min(400, Math.max(270, root.width - 500 - root.effectiveSidebarWidth - 2))
                root.detailWidth = Math.max(270, Math.min(maxW, Math.round(startWidth - delta)))
            }
            onDragEnded: {
                root.paneDragging = false
                root.savePaneWidths()
            }
            onResetRequested: {
                root.detailWidth = 300
                root.savePaneWidths()
                toast.show("已重置详情栏宽度")
            }
        }

        Item {
            id: detailContainer
            property int lastOpenWidth: 300
            Layout.preferredWidth: root.effectiveDetailWidth
            Layout.fillHeight: true
            clip: true
            visible: Layout.preferredWidth > 0 || root.detailOpen

            Connections {
                target: root
                function onEffectiveDetailWidthChanged() {
                    if (root.detailOpen && root.effectiveDetailWidth >= 270)
                        detailContainer.lastOpenWidth = root.effectiveDetailWidth
                }
            }

            Behavior on Layout.preferredWidth {
                enabled: root.layoutReady && !root.paneDragging
                NumberAnimation { id: detailSlide; duration: 180; easing.type: Easing.OutCubic }
            }

            DetailPanel {
                id: detailPanel
                objectName: "detailPanel"
                width: root.detailOpen ? Math.max(270, root.effectiveDetailWidth) : detailContainer.lastOpenWidth
                height: parent.height
                opacity: root.detailOpen ? 1 : 0
                enabled: root.detailOpen
                onOpenRequested: assetId => root.openRequested(assetId)
                onFeedback: msg => toast.show(msg)

                Behavior on opacity {
                    NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                }
            }
        }
    }
}
