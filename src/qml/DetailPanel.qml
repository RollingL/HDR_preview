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
        Layout.topMargin: 10
        color: Theme.textSecondary
        font.pixelSize: 12
    }
    component Fact: RowLayout {
        property string label
        property string value
        Layout.fillWidth: true
        spacing: 0
        Text {
            Layout.preferredWidth: 64
            text: label
            color: Theme.textSecondary
        }
        Text {
            Layout.fillWidth: true
            text: value
            color: Theme.textPrimary
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideLeft
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !root.hasAsset && !root.many
        color: Theme.textSecondary
        text: "选中一个素材查看详情"
    }

    ScrollView {
        anchors.fill: parent
        anchors.margins: 18
        anchors.bottomMargin: 0
        contentWidth: availableWidth
        clip: true
        visible: root.hasAsset || root.many

        ColumnLayout {
            width: parent.width
            spacing: 8

            // --- Several assets selected ---
            Text {
                visible: root.many
                Layout.fillWidth: true
                color: Theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
                text: "已选中 " + app.assets.selectionCount + " 个素材"
            }
            Text {
                visible: root.many
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                font.pixelSize: 12
                text: "下面的收藏、标签和合集操作会应用到全部选中的素材。"
            }

            // --- One asset ---
            // Name and folder can be selected with the mouse and copied; the
            // button copies the complete path in one go.
            RowLayout {
                visible: !root.many
                Layout.fillWidth: true
                spacing: 4
                TextEdit {
                    Layout.fillWidth: true
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    color: Theme.textPrimary
                    selectionColor: Theme.accentSoft
                    selectedTextColor: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    text: root.hasAsset ? root.asset.name : ""
                }
                HsButton {
                    Layout.alignment: Qt.AlignTop
                    kind: "ghost"
                    iconName: "copy"
                    implicitWidth: 26
                    implicitHeight: 26
                    Accessible.name: "复制文件名"
                    ToolTip.visible: hovered
                    ToolTip.text: "复制文件名"
                    onClicked: files.copyText(root.asset.name)
                }
            }
            RowLayout {
                visible: !root.many
                Layout.fillWidth: true
                Layout.topMargin: -4
                spacing: 4
                TextEdit {
                    Layout.fillWidth: true
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    color: Theme.textSecondary
                    selectionColor: Theme.accentSoft
                    selectedTextColor: Theme.textPrimary
                    font.pixelSize: 12
                    text: root.hasAsset ? root.asset.directory : ""
                }
                HsButton {
                    Layout.alignment: Qt.AlignTop
                    kind: "ghost"
                    iconName: "copy"
                    implicitWidth: 26
                    implicitHeight: 26
                    Accessible.name: "复制完整路径"
                    ToolTip.visible: hovered
                    ToolTip.text: "复制完整路径"
                    onClicked: files.copyPath(root.asset.id)
                }
            }
            Rectangle {
                visible: !root.many
                Layout.fillWidth: true
                Layout.topMargin: 6
                Layout.bottomMargin: 10
                implicitHeight: width / 2
                color: Theme.imageWell
                Image {
                    anchors.fill: parent
                    source: root.hasAsset ? root.asset.thumbnail : ""
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                }
                // Rounds the picture's corners (see AssetGrid).
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -Theme.radius
                    radius: Theme.radius * 2
                    color: "transparent"
                    border.width: Theme.radius
                    border.color: Theme.panel
                }
            }
            Fact {
                visible: !root.many
                label: "分辨率"
                value: {
                    if (!root.hasAsset || root.asset.resolution === "")
                        return "还不知道"
                    const width = parseInt(root.asset.resolution)
                    return root.asset.resolution.replace("×", " × ") + (width >= 1536 ? "（" + Math.round(width / 1024) + "K）" : "")
                }
            }
            Fact {
                visible: !root.many
                label: "格式"
                value: root.hasAsset ? root.asset.format : ""
            }
            Fact {
                visible: !root.many
                label: "大小"
                value: root.hasAsset ? root.asset.size : ""
            }
            Text {
                visible: !root.many && root.hasAsset && (root.asset.missing || root.asset.error !== "")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.warning
                font.pixelSize: 12
                text: !root.hasAsset ? "" : root.asset.missing ? "文件不在原来的位置了。标签和备注还保留着，文件回来后会自动恢复。"
                    : "无法读取：" + root.asset.error
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 8
                HsButton {
                    readonly property bool on: !root.many && root.hasAsset && root.asset.favorite
                    Layout.fillWidth: true
                    kind: on ? "tinted" : "plain"
                    iconName: "star"
                    iconFilled: on
                    iconColor: on ? Theme.accent : contentColor
                    text: root.many ? "全部收藏" : on ? "已收藏" : "收藏"
                    onClicked: app.setSelectionFavorite(root.many ? true : !root.asset.favorite)
                }
                HsButton {
                    visible: root.many
                    Layout.fillWidth: true
                    text: "取消收藏"
                    onClicked: app.setSelectionFavorite(false)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 8
                implicitHeight: 1
                color: Theme.line
            }
            Heading {
                Layout.topMargin: 4
                text: "标签"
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

            Heading {
                text: "备注"
                visible: !root.many
            }
            TextArea {
                id: noteArea
                visible: !root.many
                Layout.fillWidth: true
                Layout.preferredHeight: 92
                wrapMode: TextEdit.Wrap
                color: Theme.textPrimary
                placeholderTextColor: Theme.textSecondary
                selectionColor: Theme.accent
                selectedTextColor: Theme.inkOnAccent
                leftPadding: 10
                rightPadding: 10
                topPadding: 8
                placeholderText: "写点什么，比如拍摄地点、适合的场景…"
                background: Rectangle {
                    radius: Theme.radius
                    color: Theme.field
                    border.width: noteArea.activeFocus ? 1 : 0
                    border.color: Theme.accent
                }
                onTextChanged: {
                    if (activeFocus)
                        noteTimer.restart()
                }
                onActiveFocusChanged: {
                    if (!activeFocus)
                        root.flushNote()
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
            }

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
