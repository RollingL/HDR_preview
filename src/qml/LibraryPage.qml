import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The main screen: sidebar, toolbar with filters and sorting, the asset grid,
// status bar, and the detail panel.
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
        else if (what === "color")
            colorButton.open()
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
            // In a narrow window the toolbar's buttons drop their labels, so
            // the switch between grid and list at its end always stays in view.
            readonly property bool compact: width < 720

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
                        Layout.preferredWidth: 100
                        active: currentIndex > 0
                        model: [{ text: "全部格式", value: "" }, { text: "HDR", value: "hdr" }, { text: "EXR", value: "exr" }]
                        textRole: "text"
                        valueRole: "value"
                        onActivated: app.formatFilter = currentValue
                    }
                    HsComboBox {
                        Layout.preferredWidth: 112
                        visible: centre.width >= 600
                        active: currentIndex > 0
                        model: [{ text: "全部尺寸", value: 0 }, { text: "4K 及以上", value: 4096 },
                                { text: "8K 及以上", value: 8192 }, { text: "16K 及以上", value: 16384 }]
                        textRole: "text"
                        valueRole: "value"
                        onActivated: app.minimumWidth = currentValue
                    }

                    ToolbarDivider {
                        Layout.leftMargin: 2
                        Layout.rightMargin: 2
                    }

                    HsComboBox {
                        id: sortBox
                        Layout.preferredWidth: centre.compact ? 104 : 118
                        // Ordering by colour takes the place of the usual order.
                        enabled: app.scopeKind !== "recent" && !app.matchingColor
                        model: ["按名称", "按分辨率", "按文件大小", "按修改时间", "按添加时间"]
                        currentIndex: app.sortKey
                        onActivated: index => app.sortKey = index
                    }
                    HsButton {
                        enabled: app.scopeKind !== "recent" && !app.matchingColor
                        implicitWidth: Theme.controlHeight
                        iconName: app.sortDescending ? "sortDesc" : "sortAsc"
                        Accessible.name: "排序方向"
                        ToolTip.visible: hovered
                        ToolTip.text: app.sortDescending ? "现在从大到小，点一下反过来" : "现在从小到大，点一下反过来"
                        onClicked: app.sortDescending = !app.sortDescending
                    }

                    ColorMatchButton {
                        id: colorButton
                        compact: centre.compact
                    }

                    HsButton {
                        readonly property bool on: app.favoritesOnly || app.scopeKind === "favorites"
                        // "Favourites" scope already shows nothing else.
                        enabled: app.scopeKind !== "favorites"
                        kind: on ? "tinted" : "plain"
                        iconName: "star"
                        iconFilled: on
                        iconColor: on ? Theme.sun : Theme.textSecondary
                        text: centre.compact ? "" : "仅收藏"
                        Accessible.name: "仅收藏"
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: "仅收藏：只显示当前位置里收藏过的素材"
                        onClicked: app.favoritesOnly = !app.favoritesOnly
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
                            size: 14
                            color: Theme.textSecondary
                        }
                        HsSlider {
                            id: sizeSlider
                            implicitWidth: 108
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
                            size: 14
                            color: Theme.textSecondary
                        }
                    }

                    // Segmented switch between large thumbnails and tabular list rows.
                    Rectangle {
                        implicitWidth: viewToggle.implicitWidth + 6
                        implicitHeight: Theme.controlHeight
                        radius: Theme.radius
                        color: Theme.fieldDeep
                        border.width: 1
                        border.color: Theme.fieldLine

                        Row {
                            id: viewToggle
                            anchors.centerIn: parent
                            spacing: 2
                            Repeater {
                                model: [{ icon: "grid", list: false, tip: "网格" }, { icon: "list", list: true, tip: "列表" }]
                                Rectangle {
                                    id: segBtn
                                    required property var modelData
                                    readonly property bool active: root.listMode === modelData.list

                                    width: 28
                                    height: Theme.controlHeight - 6
                                    radius: Theme.radiusSmall
                                    color: active ? Theme.raised : segMouse.containsMouse ? Theme.hover : "transparent"

                                    Behavior on color {
                                        ColorAnimation { duration: 110 }
                                    }

                                    Icon {
                                        anchors.centerIn: parent
                                        name: segBtn.modelData.icon
                                        size: 14
                                        color: segBtn.active ? Theme.accent : Theme.textSecondary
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
                                    ToolTip.visible: segMouse.containsMouse
                                    ToolTip.text: segBtn.modelData.tip
                                }
                            }
                        }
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
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            radius: 6
                            color: parent.dotColor
                            opacity: 0.22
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

        Separator {
            vertical: true
        }
        DetailPanel {
            Layout.preferredWidth: 300
            Layout.fillHeight: true
        }
    }
}
