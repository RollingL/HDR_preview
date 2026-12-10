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
    signal openRequested(var assetId)

    color: Theme.surface

    // The note is saved a moment after typing stops, and always before the
    // panel switches to another asset.
    property var noteAssetId: 0
    function flushNote() {
        if (noteTimer.running) {
            noteTimer.stop()
            app.setNote(noteAssetId, noteArea.text)
        }
    }
    function syncNote() {
        // Read the asset directly: bindings derived from it may not have updated yet.
        const shown = app.current
        const id = shown.id !== undefined ? shown.id : 0
        if (id !== noteAssetId) {
            flushNote()
            noteAssetId = id
            noteArea.text = id ? shown.note : ""
        } else if (!noteArea.activeFocus && id) {
            noteArea.text = shown.note
        }
    }
    onAssetChanged: syncNote()
    Component.onDestruction: flushNote()

    Timer {
        id: noteTimer
        interval: 600
        onTriggered: app.setNote(root.noteAssetId, noteArea.text)
    }

    component Heading: Label {
        Layout.topMargin: 12
        color: Theme.textSecondary
        font.pixelSize: 12
    }

    component Chip: Rectangle {
        property string text
        signal removed()

        implicitHeight: 24
        implicitWidth: chipRow.implicitWidth + 14
        radius: 12
        color: Theme.raised

        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6
            Label {
                text: parent.parent.text
                font.pixelSize: 12
            }
            Label {
                text: "×"
                color: Theme.textSecondary
                font.pixelSize: 12
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    onClicked: parent.parent.parent.removed()
                }
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: !root.hasAsset && !root.many
        color: Theme.textSecondary
        text: "选中一个素材查看详情"
    }

    ScrollView {
        anchors.fill: parent
        anchors.margins: 12
        contentWidth: availableWidth
        clip: true
        visible: root.hasAsset || root.many

        ColumnLayout {
            width: parent.width
            spacing: 6

            // --- Several assets selected ---
            Label {
                visible: root.many
                Layout.fillWidth: true
                font.pixelSize: 15
                text: "已选中 " + app.assets.selectionCount + " 个素材"
            }
            Label {
                visible: root.many
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                font.pixelSize: 12
                text: "下面的收藏、标签和合集操作会应用到全部选中的素材。"
            }

            // --- One asset ---
            Rectangle {
                visible: !root.many
                Layout.fillWidth: true
                implicitHeight: width / 2
                radius: 4
                color: "#0c0c0d"
                clip: true
                Image {
                    anchors.fill: parent
                    source: root.hasAsset ? root.asset.thumbnail : ""
                    asynchronous: true
                    fillMode: Image.PreserveAspectFit
                }
            }
            Label {
                visible: !root.many
                Layout.fillWidth: true
                Layout.topMargin: 4
                wrapMode: Text.WrapAnywhere
                font.pixelSize: 15
                text: root.hasAsset ? root.asset.name : ""
            }
            Label {
                visible: !root.many
                Layout.fillWidth: true
                color: Theme.textSecondary
                text: root.hasAsset ? [root.asset.resolution, root.asset.format, root.asset.size].join("  ·  ") : ""
            }
            Label {
                visible: !root.many
                Layout.fillWidth: true
                wrapMode: Text.WrapAnywhere
                color: Theme.textSecondary
                font.pixelSize: 12
                text: root.hasAsset ? root.asset.directory : ""
            }
            Label {
                visible: !root.many && root.hasAsset && (root.asset.missing || root.asset.error !== "")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.warning
                text: !root.hasAsset ? "" : root.asset.missing ? "文件不在原来的位置了。标签和备注还保留着，文件回来后会自动恢复。"
                    : "无法读取：" + root.asset.error
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 8
                Button {
                    visible: !root.many
                    Layout.fillWidth: true
                    text: "打开预览"
                    enabled: root.hasAsset && !root.asset.missing
                    onClicked: root.openRequested(root.asset.id)
                }
                Button {
                    Layout.fillWidth: true
                    text: root.many ? "★ 全部收藏" : root.hasAsset && root.asset.favorite ? "★ 已收藏" : "☆ 收藏"
                    onClicked: app.setSelectionFavorite(root.many ? true : !root.asset.favorite)
                }
                Button {
                    visible: root.many
                    Layout.fillWidth: true
                    text: "取消收藏"
                    onClicked: app.setSelectionFavorite(false)
                }
            }

            Heading {
                text: "标签"
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                visible: !root.many
                Repeater {
                    model: root.hasAsset ? root.asset.tags : []
                    Chip {
                        required property string modelData
                        text: modelData
                        onRemoved: app.removeTagFromSelection(modelData)
                    }
                }
            }
            TextField {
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
                Layout.preferredHeight: 96
                wrapMode: TextEdit.Wrap
                placeholderText: "写点什么，比如拍摄地点、适合的场景…"
                onTextChanged: {
                    if (activeFocus)
                        noteTimer.restart()
                }
                onActiveFocusChanged: {
                    if (!activeFocus)
                        root.flushNote()
                }
            }

            Heading {
                text: "合集"
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                visible: !root.many
                Repeater {
                    model: root.hasAsset ? root.asset.collections : []
                    Chip {
                        required property var modelData
                        text: modelData.name
                        onRemoved: app.removeSelectionFromCollection(modelData.id)
                    }
                }
            }
            ComboBox {
                Layout.fillWidth: true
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
