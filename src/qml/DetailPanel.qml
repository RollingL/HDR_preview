import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Right column: facts about the selected asset and what the user attached to
// it (favourite, tags, note, collections). With several assets selected it
// offers the actions that make sense for a group.
Rectangle {
    id: root

    signal openRequested(var assetId)
    signal feedback(string message)

    readonly property var asset: app.current
    readonly property bool hasAsset: asset.id !== undefined
    readonly property bool many: app.assets.selectionCount > 1
    readonly property string kBadge: {
        if (!hasAsset || asset.resolution === "")
            return ""
        const w = parseInt(asset.resolution)
        return w >= 1536 ? Math.round(w / 1024) + "K" : ""
    }
    property bool nameCopied: false
    property bool pathCopied: false
    property int hoveredSwatch: -1
    readonly property var hoveredColor: hasAsset && asset.colors !== undefined
        && hoveredSwatch >= 0 && hoveredSwatch < asset.colors.length
        ? asset.colors[hoveredSwatch] : null

    color: Theme.panel

    // The note is saved a moment after typing stops, and always before the
    // panel switches to another asset.
    property var noteAssetId: 0
    // True while the typed note is not in the database (saving failed).
    property bool noteUnsaved: false
    // Notes of other assets that could not be saved when the panel moved on
    // (asset id -> text). They are tried again every few seconds and come
    // back into the box when their asset is shown again: typed text is never
    // dropped because the database was busy for a moment.
    property var noteDrafts: ({})
    readonly property bool hasNoteDrafts: Object.keys(noteDrafts).length > 0
    function saveNote() {
        noteTimer.stop()
        if (noteAssetId)
            noteUnsaved = !app.setNote(noteAssetId, noteArea.text)
    }
    function flushNote() {
        if (noteTimer.running || noteUnsaved)
            saveNote()
    }
    function retryNoteDrafts() {
        const left = {}
        for (const key of Object.keys(noteDrafts)) {
            const id = Number(key)
            // An asset that is gone takes its note with it.
            if (app.assetName(id) !== "" && !app.setNote(id, noteDrafts[key]))
                left[key] = noteDrafts[key]
        }
        noteDrafts = left
    }
    // Tries to save everything that is typed. False when something still is
    // not in the database (the text is kept).
    function saveAllNotes() {
        flushNote()
        if (hasNoteDrafts)
            retryNoteDrafts()
        return !noteUnsaved && !hasNoteDrafts
    }
    function syncNote() {
        // Read the asset directly: bindings derived from it may not have updated yet.
        const shown = app.current
        const id = shown.id !== undefined ? shown.id : 0
        if (id !== noteAssetId) {
            flushNote()
            const drafts = Object.assign({}, noteDrafts)
            if (noteUnsaved && noteAssetId)
                drafts[noteAssetId] = noteArea.text
            const draft = drafts[id]
            delete drafts[id]
            noteDrafts = drafts
            noteAssetId = id
            // A note that failed to save earlier is shown instead of the saved one.
            noteUnsaved = draft !== undefined
            noteArea.text = draft !== undefined ? draft : id ? shown.note : ""
        } else if (!noteArea.activeFocus && id && !noteUnsaved) {
            noteArea.text = shown.note
        }
    }
    onAssetChanged: {
        syncNote()
        nameCopyReset.stop()
        pathCopyReset.stop()
        nameCopied = false
        pathCopied = false
        hoveredSwatch = -1
    }
    Component.onDestruction: saveAllNotes()

    Connections {
        target: app
        function onAboutToSwitchDataFolder() {
            if (!root.saveAllNotes())
                app.reportUnsaved("备注")
        }
    }

    Timer {
        id: noteTimer
        interval: 600
        onTriggered: root.saveNote()
    }
    Timer {
        interval: 5000
        repeat: true
        running: root.hasNoteDrafts
        onTriggered: root.retryNoteDrafts()
    }
    Timer {
        id: nameCopyReset
        interval: 1400
        onTriggered: root.nameCopied = false
    }
    Timer {
        id: pathCopyReset
        interval: 1400
        onTriggered: root.pathCopied = false
    }

    component Heading: Text {
        Layout.topMargin: 8
        color: Theme.textSecondary
        font.pixelSize: 11
        font.weight: Font.Medium
        font.letterSpacing: 0.5
    }

    component SpecCell: Rectangle {
        id: specCell
        required property string label
        required property string value
        Layout.fillWidth: true
        implicitHeight: 34
        radius: Theme.radiusSmall + 1
        color: Theme.field
        border.width: 1
        border.color: Theme.line

        Text {
            anchors.fill: parent
            anchors.margins: 5
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 9
            elide: Text.ElideRight
            text: specCell.value
            Accessible.name: specCell.label + " " + text
            color: Theme.textPrimary
            font.family: Theme.monoFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    // Empty state when nothing is selected.
    Column {
        anchors.centerIn: parent
        spacing: 10
        visible: !root.hasAsset && !root.many

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 42
            height: 42
            radius: 21
            color: Theme.field
            border.width: 1
            border.color: Theme.line
            Icon {
                anchors.centerIn: parent
                name: "image"
                size: 18
                color: Theme.textSecondary
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            color: Theme.textSecondary
            font.pixelSize: 12
            text: "选中一个素材查看详情"
        }
    }

    ScrollView {
        id: panelScroll
        anchors.fill: parent
        anchors.margins: 16
        anchors.bottomMargin: 0
        contentWidth: availableWidth
        clip: true
        visible: root.hasAsset || root.many
        ScrollBar.vertical: HsScrollBar {}

        ColumnLayout {
            width: parent.width
            spacing: 10

            // --- Several assets selected ---
            Rectangle {
                visible: root.many
                Layout.fillWidth: true
                implicitHeight: multiCol.implicitHeight + 22
                radius: Theme.radius
                color: Theme.field
                border.width: 1
                border.color: Theme.accentLine

                ColumnLayout {
                    id: multiCol
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        text: "已选中 " + app.assets.selectionCount + " 个素材"
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        lineHeight: 1.3
                        text: "下面的收藏、标签和合集操作会应用到全部选中的素材。"
                    }
                }
            }

            // --- One asset: hero preview on top (double-click to open full preview) ---
            Rectangle {
                visible: !root.many
                Layout.fillWidth: true
                implicitHeight: Math.round(width / 2)
                color: Theme.imageWell

                Image {
                    anchors.fill: parent
                    source: root.hasAsset ? root.asset.thumbnail : ""
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    opacity: status === Image.Ready ? 1 : 0

                    Behavior on opacity {
                        NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                    }
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 30
                    visible: root.hasAsset && root.asset.thumbnail !== ""
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 1.0; color: "#88000000" }
                    }
                }
                // Rounds the picture's corners seamlessly into Theme.panel.
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -Theme.radius
                    radius: Theme.radius * 2
                    color: "transparent"
                    border.width: Theme.radius
                    border.color: Theme.panel
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radius
                    color: "transparent"
                    border.width: 1
                    border.color: heroMouse.containsMouse && root.hasAsset && !root.asset.missing
                        ? Theme.borderStrong : Theme.fieldLine

                    Behavior on border.color {
                        ColorAnimation { duration: 110 }
                    }
                }
                // Subtle hover affordance telling the user double-click opens full preview.
                Rectangle {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: 7
                    width: heroHintRow.implicitWidth + 12
                    height: 19
                    radius: 5
                    color: "#c80c0d10"
                    border.width: 1
                    border.color: "#22ffffff"
                    opacity: heroMouse.containsMouse && root.hasAsset && !root.asset.missing ? 1 : 0
                    visible: opacity > 0.01

                    Behavior on opacity {
                        NumberAnimation { duration: 130; easing.type: Easing.OutCubic }
                    }

                    Row {
                        id: heroHintRow
                        anchors.centerIn: parent
                        spacing: 4
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "eye"
                            size: 10
                            color: Theme.accent
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "双击预览"
                            color: Theme.textPrimary
                            font.pixelSize: 10
                        }
                    }
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 7
                    visible: root.hasAsset && root.asset.format !== ""
                    width: heroBadge.implicitWidth + 12
                    height: 19
                    radius: 5
                    color: "#c80c0d10"
                    border.width: 1
                    border.color: "#22ffffff"
                    Text {
                        id: heroBadge
                        anchors.centerIn: parent
                        text: root.hasAsset ? (root.kBadge !== "" ? root.asset.format + " · " + root.kBadge : root.asset.format) : ""
                        color: Theme.textPrimary
                        font.family: Theme.monoFamily
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }
                }
                MouseArea {
                    id: heroMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: root.hasAsset && !root.asset.missing ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onDoubleClicked: {
                        if (root.hasAsset && !root.asset.missing)
                            root.openRequested(root.asset.id)
                    }
                }
            }

            // Name (mouse-selectable) + framed copy button with instant confirmation.
            RowLayout {
                visible: !root.many
                Layout.fillWidth: true
                spacing: 6

                TextEdit {
                    Layout.fillWidth: true
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    color: Theme.textPrimary
                    selectionColor: Theme.accentSoft
                    selectedTextColor: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    text: root.hasAsset ? root.asset.name : ""
                }
                HsButton {
                    Layout.alignment: Qt.AlignTop
                    iconName: root.nameCopied ? "check" : "copy"
                    iconColor: root.nameCopied ? Theme.good : contentColor
                    implicitWidth: 26
                    implicitHeight: 26
                    Accessible.name: "复制文件名"
                    tip: root.nameCopied ? "已复制文件名" : "复制文件名"
                    onClicked: {
                        files.copyText(root.asset.name)
                        root.nameCopied = true
                        nameCopyReset.restart()
                        root.feedback("已复制文件名")
                    }
                }
            }

            // Recessed path well with an unambiguous "复制路径" action and checkmark confirmation.
            Rectangle {
                visible: !root.many
                Layout.fillWidth: true
                implicitHeight: pathRow.implicitHeight + 10
                radius: Theme.radiusSmall
                color: Theme.fieldDeep
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    id: pathRow
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6
                    anchors.topMargin: 5
                    anchors.bottomMargin: 5
                    spacing: 6

                    // Only the idle display is shortened. Selecting or copying text
                    // works on the full directory, including the part off screen.
                    TextInput {
                        id: directoryField
                        objectName: "directoryField"
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        clip: true
                        readOnly: true
                        selectByMouse: true
                        autoScroll: activeFocus
                        color: Theme.textSecondary
                        selectionColor: Theme.accentSoft
                        selectedTextColor: Theme.textPrimary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                        readonly property string directory: root.hasAsset ? root.asset.directory : ""
                        text: {
                            if (activeFocus || metrics.advanceWidth(directory) <= width)
                                return directory
                            // Reserve space for three literal dots instead of a single ellipsis.
                            const room = width - metrics.advanceWidth("...") + metrics.advanceWidth("…")
                            return metrics.elidedText(directory, Qt.ElideRight, Math.max(0, room)).replace(/…$/, "...")
                        }
                        FontMetrics {
                            id: metrics
                            font: directoryField.font
                        }
                    }
                    HsButton {
                        objectName: "copyPathButton"
                        Layout.alignment: Qt.AlignVCenter
                        kind: "ghost"
                        implicitHeight: 22
                        leftPadding: 6
                        rightPadding: 6
                        font.pixelSize: 11
                        iconName: root.pathCopied ? "check" : ""
                        iconColor: root.pathCopied ? Theme.good : contentColor
                        text: root.pathCopied ? "已复制" : "复制路径"
                        tip: "复制完整文件路径"
                        onClicked: {
                            files.copyPath(root.asset.id)
                            root.pathCopied = true
                            pathCopyReset.restart()
                            root.feedback("已复制完整文件路径")
                        }
                    }
                }
            }

            // Give the exact pixel dimensions more space than the format code.
            RowLayout {
                visible: !root.many
                Layout.fillWidth: true
                spacing: 6

                SpecCell {
                    objectName: "resolutionCell"
                    Layout.preferredWidth: 102
                    label: "分辨率"
                    value: root.hasAsset && root.asset.resolution !== "" ? root.asset.resolution : "—"
                }
                SpecCell {
                    objectName: "formatCell"
                    Layout.preferredWidth: 53
                    label: "格式"
                    value: root.hasAsset && root.asset.format !== "" ? root.asset.format : "—"
                }
                SpecCell {
                    objectName: "sizeCell"
                    Layout.preferredWidth: 78
                    label: "大小"
                    value: root.hasAsset && root.asset.size !== "" ? root.asset.size : "—"
                }
            }

            // The picture's dominant colours, as wide as their share. Hover reads out
            // the share & hex; clicking orders the library by that colour.
            ColumnLayout {
                visible: !root.many && root.hasAsset && root.asset.colors !== undefined && root.asset.colors.length > 0
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    spacing: 6

                    Heading {
                        Layout.topMargin: 0
                        text: "主色"
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    Text {
                        id: swatchReadout
                        text: root.hoveredColor !== null
                            ? "占 " + root.hoveredColor.share + "% · " + root.hoveredColor.color.toString().toUpperCase()
                            : "点色块按相似色排序"
                        color: root.hoveredColor !== null ? Theme.accentInk : Theme.textSecondary
                        font.pixelSize: 11

                        Binding {
                            target: swatchReadout
                            property: "font.family"
                            when: root.hoveredColor !== null
                            value: Theme.monoFamily
                        }
                    }
                }
                Row {
                    id: swatchRow
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    spacing: 3
                    Repeater {
                        model: root.hasAsset && root.asset.colors !== undefined ? root.asset.colors : []
                        Rectangle {
                            id: swatch
                            required property var modelData
                            required property int index
                            // Every colour first gets enough width to be clicked;
                            // what is left of the row is shared out by area.
                            readonly property int count: root.hasAsset && root.asset.colors !== undefined ? root.asset.colors.length : 1
                            readonly property real spare: swatchRow.width - swatchRow.spacing * (count - 1) - 18 * count
                            readonly property bool matched: app.matchingColor && Qt.colorEqual(app.matchColor, modelData.color)
                            width: 18 + Math.max(0, spare) * modelData.share / 100
                            height: 22
                            y: swatchArea.containsMouse ? -2 : 0
                            radius: 5
                            color: modelData.color
                            border.width: matched ? 2 : 1
                            border.color: matched ? Theme.accent
                                : swatchArea.containsMouse ? Theme.textPrimary : Theme.fieldLine
                            Accessible.name: "主色，占 " + modelData.share + "%"

                            Behavior on y {
                                NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
                            }
                            Behavior on border.color {
                                ColorAnimation { duration: 110 }
                            }

                            // Dark inner inset keeps the amber active ring crisp over bright colours.
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 2
                                visible: swatch.matched
                                radius: 3
                                color: "transparent"
                                border.width: 1
                                border.color: "#cc0c0d0f"
                            }

                            HsToolTip {
                                parent: swatch
                                visible: swatchArea.containsMouse
                                delay: 380
                                text: "约占 " + swatch.modelData.share + "% · "
                                    + swatch.modelData.color.toString().toUpperCase()
                                    + (swatch.matched ? "（当前按此色排序）" : "，点一下按这个颜色排序")
                            }

                            MouseArea {
                                id: swatchArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onContainsMouseChanged: {
                                    if (containsMouse)
                                        root.hoveredSwatch = swatch.index
                                    else if (root.hoveredSwatch === swatch.index)
                                        root.hoveredSwatch = -1
                                }
                                onClicked: app.matchColor = swatch.modelData.color
                            }
                        }
                    }
                }
            }

            // Missing file or decode warning callout.
            Rectangle {
                visible: !root.many && root.hasAsset && (root.asset.missing || root.asset.error !== "")
                Layout.fillWidth: true
                implicitHeight: warnText.implicitHeight + 16
                radius: Theme.radiusSmall
                color: root.hasAsset && root.asset.missing ? Theme.accentSoft : Theme.dangerSoft
                border.width: 1
                border.color: root.hasAsset && root.asset.missing ? Theme.accentLine : Theme.dangerLine

                Text {
                    id: warnText
                    anchors.fill: parent
                    anchors.margins: 8
                    wrapMode: Text.Wrap
                    color: root.hasAsset && root.asset.missing ? Theme.warning : Theme.danger
                    font.pixelSize: 12
                    lineHeight: 1.3
                    text: !root.hasAsset ? "" : root.asset.missing
                        ? "文件不在原来的位置了。标签和备注还保留着，文件回来后会自动恢复。"
                        : "无法读取：" + root.asset.error
                }
            }

            // Favourite action.
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                HsButton {
                    readonly property bool on: !root.many && root.hasAsset && root.asset.favorite
                    Layout.fillWidth: true
                    implicitHeight: 34
                    kind: on ? "tinted" : "plain"
                    iconName: "star"
                    iconFilled: on
                    iconColor: on ? Theme.sun : contentColor
                    text: root.many ? "全部收藏" : on ? "已收藏" : "加入收藏"
                    onClicked: app.setSelectionFavorite(root.many ? true : !root.asset.favorite)
                }
                HsButton {
                    visible: root.many
                    Layout.fillWidth: true
                    implicitHeight: 34
                    text: "取消收藏"
                    onClicked: app.setSelectionFavorite(false)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 2
                implicitHeight: 1
                color: Theme.line
            }

            // --- Tags ---
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                Heading {
                    Layout.topMargin: 0
                    Layout.fillWidth: true
                    text: "标签"
                }
                Text {
                    visible: !root.many && root.hasAsset && root.asset.tags.length > 0
                    text: root.hasAsset ? root.asset.tags.length : ""
                    color: Theme.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: 11
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                visible: !root.many && root.hasAsset && root.asset.tags.length > 0
                Repeater {
                    model: root.hasAsset ? root.asset.tags : []
                    Chip {
                        required property string modelData
                        text: modelData
                        removable: true
                        onRemoved: app.removeTagFromSelection(modelData)
                    }
                }
            }
            HsTextField {
                id: tagField
                Layout.fillWidth: true
                placeholderText: root.many ? "给选中的素材加标签，回车确认" : "添加标签，回车确认"
                onAccepted: {
                    app.addTagToSelection(text)
                    text = ""
                }
            }

            // --- Note ---
            Heading {
                text: "备注"
                visible: !root.many
            }
            TextArea {
                id: noteArea
                objectName: "noteArea"
                visible: !root.many
                Layout.fillWidth: true
                Layout.preferredHeight: 88
                wrapMode: TextEdit.Wrap
                color: Theme.textPrimary
                placeholderTextColor: Theme.textSecondary
                selectionColor: Theme.accent
                selectedTextColor: Theme.inkOnAccent
                leftPadding: 10
                rightPadding: 10
                topPadding: 8
                bottomPadding: 8
                placeholderText: "写点什么，比如拍摄地点、适合的场景…"
                background: Rectangle {
                    radius: Theme.radius
                    color: Theme.fieldDeep
                    border.width: 1
                    border.color: noteArea.activeFocus ? Theme.accent : Theme.fieldLine

                    Behavior on border.color {
                        ColorAnimation { duration: 110 }
                    }
                }
                onTextChanged: {
                    if (activeFocus)
                        noteTimer.restart()
                }
                onActiveFocusChanged: {
                    if (!activeFocus)
                        root.flushNote()
                }
            }
            // The typed text stays in the box; nothing is lost by trying again.
            RowLayout {
                visible: root.noteUnsaved && !root.many
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: Theme.danger
                    font.pixelSize: 12
                    text: "备注还没保存上"
                }
                HsButton {
                    implicitHeight: 24
                    text: "再试一次"
                    onClicked: root.saveNote()
                }
            }

            // --- Collections ---
            Heading {
                text: "所在合集"
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                visible: !root.many && root.hasAsset && root.asset.collections.length > 0
                Repeater {
                    model: root.hasAsset ? root.asset.collections : []
                    Chip {
                        required property var modelData
                        text: modelData.name
                        round: false
                        swatch: Theme.swatch(modelData.id)
                        removable: true
                        onRemoved: app.removeSelectionFromCollection(modelData.id)
                    }
                }
            }
            HsComboBox {
                Layout.fillWidth: true
                Layout.bottomMargin: 18
                enabled: app.collections.length > 0
                model: app.collections
                textRole: "name"
                valueRole: "id"
                displayText: app.collections.length > 0 ? "加入合集…" : "还没有合集，可在左侧新建"
                onActivated: app.addSelectionToCollection(currentValue)
            }
        }
    }
}
