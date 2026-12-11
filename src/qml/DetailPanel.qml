import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Right column: facts about the selected asset and what the user attached to
// it (favourite, tags, note, collections). With several assets selected it
// offers the actions that make sense for a group.
Rectangle {
    id: root

    readonly property var asset: app.current
    readonly property bool hasAsset: asset.id !== undefined
    readonly property bool many: app.assets.selectionCount > 1
    readonly property string kBadge: {
        if (!hasAsset || asset.resolution === "")
            return ""
        const w = parseInt(asset.resolution)
        return w >= 1536 ? Math.round(w / 1024) + "K" : ""
    }
    color: Theme.panel

    // The note is saved a moment after typing stops, and always before the
    // panel switches to another asset.
    property var noteAssetId: 0
    // True while the typed note is not in the database (saving failed).
    property bool noteUnsaved: false
    function saveNote() {
        noteTimer.stop()
        noteUnsaved = !app.setNote(noteAssetId, noteArea.text)
    }
    function flushNote() {
        if (noteTimer.running || noteUnsaved)
            saveNote()
    }
    function syncNote() {
        // Read the asset directly: bindings derived from it may not have updated yet.
        const shown = app.current
        const id = shown.id !== undefined ? shown.id : 0
        if (id !== noteAssetId) {
            flushNote()
            noteUnsaved = false
            noteAssetId = id
            noteArea.text = id ? shown.note : ""
        } else if (!noteArea.activeFocus && id && !noteUnsaved) {
            noteArea.text = shown.note
        }
    }
    onAssetChanged: syncNote()
    Component.onDestruction: flushNote()

    Connections {
        target: app
        function onAboutToSwitchDataFolder() {
            root.flushNote()
            if (root.noteUnsaved)
                app.reportUnsaved("备注")
        }
    }

    Timer {
        id: noteTimer
        interval: 600
        onTriggered: root.saveNote()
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
        property string label
        property string value
        property string subtext
        property bool monoSubtext: false
        Layout.fillWidth: true
        implicitHeight: 56
        radius: Theme.radiusSmall + 1
        color: Theme.field
        border.width: 1
        border.color: Theme.line

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 7
            spacing: 1

            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: specCell.label
                color: Theme.textSecondary
                font.pixelSize: 11
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                // A long value ("16384 × 8192") shrinks before it is cut off.
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 9
                text: specCell.value
                color: Theme.textPrimary
                font.family: Theme.monoFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            Text {
                id: subtextLabel
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                visible: specCell.subtext !== ""
                text: specCell.subtext
                color: Theme.textSecondary
                font.pixelSize: 10

                Binding {
                    target: subtextLabel
                    property: "font.family"
                    when: specCell.monoSubtext
                    value: Theme.monoFamily
                }
            }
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

            // --- One asset: hero preview on top ---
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
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 28
                    visible: root.hasAsset && root.asset.thumbnail !== ""
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 1.0; color: "#80000000" }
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
                    border.color: Theme.fieldLine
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
            }

            // Name (mouse-selectable) + framed copy button.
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
                    iconName: "copy"
                    implicitWidth: 26
                    implicitHeight: 26
                    Accessible.name: "复制文件名"
                    ToolTip.visible: hovered
                    ToolTip.text: "复制文件名"
                    onClicked: files.copyText(root.asset.name)
                }
            }

            // Recessed path well with an unambiguous "复制路径" action.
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

                    TextEdit {
                        Layout.fillWidth: true
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        color: Theme.textSecondary
                        selectionColor: Theme.accentSoft
                        selectedTextColor: Theme.textPrimary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                        text: root.hasAsset ? root.asset.directory : ""
                    }
                    HsButton {
                        Layout.alignment: Qt.AlignVCenter
                        kind: "ghost"
                        implicitHeight: 22
                        leftPadding: 6
                        rightPadding: 6
                        font.pixelSize: 11
                        text: "复制路径"
                        ToolTip.visible: hovered
                        ToolTip.text: "复制完整文件路径"
                        onClicked: files.copyPath(root.asset.id)
                    }
                }
            }

            // Three-column Bento instrument spec grid.
            RowLayout {
                visible: !root.many
                Layout.fillWidth: true
                spacing: 6

                SpecCell {
                    label: "分辨率"
                    value: !root.hasAsset || root.asset.resolution === "" ? "未知"
                        : root.kBadge !== "" ? root.kBadge : root.asset.resolution
                    subtext: !root.hasAsset ? "" : root.kBadge !== "" ? root.asset.resolution : "像素"
                    monoSubtext: root.kBadge !== ""
                }
                SpecCell {
                    label: "格式"
                    value: root.hasAsset && root.asset.format !== "" ? root.asset.format : "—"
                    subtext: "浮点原图"
                }
                SpecCell {
                    label: "大小"
                    value: root.hasAsset && root.asset.size !== "" ? root.asset.size : "—"
                    subtext: "磁盘占用"
                }
            }

            // The picture's dominant colours, as wide as their share. A click
            // orders the library by that colour.
            ColumnLayout {
                visible: !root.many && root.hasAsset && root.asset.colors !== undefined && root.asset.colors.length > 0
                Layout.fillWidth: true
                spacing: 6

                Heading {
                    text: "主色"
                }
                Row {
                    id: swatchRow
                    Layout.fillWidth: true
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
                            width: 18 + Math.max(0, spare) * modelData.share / 100
                            height: 22
                            radius: 5
                            color: modelData.color
                            border.width: 1
                            border.color: swatchArea.containsMouse ? Theme.textPrimary : Theme.fieldLine
                            Accessible.name: "主色，占 " + modelData.share + "%"
                            ToolTip.visible: swatchArea.containsMouse
                            ToolTip.delay: 400
                            ToolTip.text: "约占 " + modelData.share + "%，点一下按这个颜色排序"
                            MouseArea {
                                id: swatchArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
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
