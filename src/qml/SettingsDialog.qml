import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The things that are set once rather than while working, on five pages:
// appearance, shared assets, library, data, about. View choices (grid or list, thumbnail
// size, tone mapping) are simply remembered where they are made.
HsDialog {
    id: root

    // Which page shows: 0 appearance, 1 shared assets, 2 library, 3 data, 4 about.
    property int page: 0

    width: Math.min(780, Overlay.overlay ? Overlay.overlay.width - 60 : 780)
    height: Math.min(520, Overlay.overlay ? Overlay.overlay.height - 60 : 520)
    padding: 0
    topPadding: 0
    // The pages carry their own headings and the close button.
    header: Item {}
    footer: Item {}

    FolderDialog {
        id: dataDialog
        title: "选择保存数据的位置"
        onAccepted: {
            confirmMove.target = selectedFolder
            confirmMove.toDefault = false
            confirmMove.open()
        }
    }
    // What the last change of the data did, in words.
    property string dataMessage

    // Moving and restarting happen in one step, so nothing can be changed
    // in between and then be missing from the new place.
    HsMessage {
        id: confirmMove
        property url target
        property bool toDefault: false
        title: "更改数据位置"
        text: toDefault ? "改回默认的数据位置并重启 HDR Shelf？" : "把图库数据放到这个位置并重启 HDR Shelf？"
        informativeText: (toDefault ? "" : decodeURIComponent(target.toString().replace(/^file:\/\/\/?/, "")) + "\n\n")
            + (app.errorText !== "" && toDefault
                ? "现在的图库数据打不开。默认位置如果还有以前的数据会直接使用，没有的话会从一个空图库开始。"
                : "那里已经有图库数据的话会直接使用，没有就把现在的数据复制过去。现在位置的数据原样保留，不会被删除。缩略图会重新生成。")
        acceptText: "更改并重启"
        onAccepted: {
            const problem = toDefault ? app.switchToDefaultDataFolder() : app.switchDataFolder(target)
            if (problem === "")
                app.restart()
            else
                root.dataMessage = problem
        }
    }

    HsMessage {
        id: confirmClear
        title: "清空数据"
        text: "清空图库里的全部数据？"
        informativeText: "会清除：已添加的文件夹列表、收藏、标签、备注、合集、最近预览和缩略图缓存。\n\n不会动：磁盘上的素材文件。\n\n清空后无法恢复。"
        acceptText: "清空"
        danger: true
        onAccepted: {
            const problem = app.clearLibrary()
            root.dataMessage = problem === "" ? "数据已清空。" : problem
        }
    }

    FolderDialog {
        id: sharedDialog
        title: "选择公用素材文件夹"
        onAccepted: files.setSharedFolder(selectedFolder)
    }

    // Grouped settings card container.
    component SettingCard: Rectangle {
        default property alias body: cardCol.data
        Layout.fillWidth: true
        implicitHeight: cardCol.implicitHeight + 28
        radius: Theme.radius + 2
        color: Theme.field
        border.width: 1
        border.color: Theme.line

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10
        }
    }

    // One setting: what it is, a line of explanation, and its control on the right.
    component Setting: RowLayout {
        property string title
        property string hint
        property bool dangerTitle: false
        default property alias controls: controlRow.data

        Layout.fillWidth: true
        spacing: 16
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: title
                color: dangerTitle ? Theme.danger : Theme.textPrimary
                font.weight: Font.Medium
            }
            Text {
                Layout.fillWidth: true
                visible: hint !== ""
                text: hint
                wrapMode: Text.Wrap
                color: Theme.textSecondary
                font.pixelSize: 12
                lineHeight: 1.35
            }
        }
        RowLayout {
            id: controlRow
            Layout.alignment: Qt.AlignTop
            spacing: 8
        }
    }

    // A recessed monospace path well: can be selected and copied.
    component PathBox: Rectangle {
        id: pathBox
        property alias text: pathText.text
        property bool empty: false
        Layout.fillWidth: true
        implicitHeight: pathText.implicitHeight + 16
        radius: Theme.radiusSmall
        color: Theme.fieldDeep
        border.width: 1
        border.color: Theme.line

        TextEdit {
            id: pathText
            anchors.fill: parent
            anchors.margins: 8
            anchors.leftMargin: 10
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.WrapAnywhere
            color: pathBox.empty ? Theme.textSecondary : Theme.textBody
            selectionColor: Theme.accentSoft
            selectedTextColor: Theme.textPrimary
            font.pixelSize: 12

            Binding {
                target: pathText
                property: "font.family"
                when: !pathBox.empty
                value: Theme.monoFamily
            }
        }
    }

    component MiniWindow: Rectangle {
        property bool looksDark: true
        radius: 5
        color: looksDark ? "#0c0d0f" : "#ffffff"
        border.width: 1
        border.color: Theme.fieldLine

        Rectangle {
            x: 1
            y: 1
            width: Math.round(parent.width * 0.26)
            height: parent.height - 2
            radius: 4
            color: parent.looksDark ? "#17191d" : "#eceef1"
        }
        Row {
            x: Math.round(parent.width * 0.26) + 9
            y: 10
            spacing: 6
            Repeater {
                model: ["#5b9bea", "#e8c75a", "#b987c9"]
                Rectangle {
                    required property string modelData
                    width: 26
                    height: 15
                    radius: 3
                    color: modelData
                    opacity: 0.85
                }
            }
        }
        Rectangle {
            x: Math.round(parent.width * 0.26) + 9
            y: 34
            width: 58
            height: 4
            radius: 2
            color: parent.looksDark ? "#2a2d35" : "#d5d8df"
        }
    }

    // One of the three colour modes: a miniature of the window and its name.
    component ThemeChoice: AbstractButton {
        id: choice
        property string mode
        readonly property bool chosen: Theme.mode === mode
        objectName: "themeChoice-" + mode
        implicitHeight: 112
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        onClicked: {
            Theme.mode = mode
            app.setPreference("theme", mode)
        }
        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }

        background: Rectangle {
            radius: Theme.radius
            color: choice.chosen ? Theme.accentSoft : choice.hovered ? Theme.hover : "transparent"
            border.width: 1
            border.color: choice.visualFocus ? Theme.accent : choice.chosen ? Theme.accentLine : Theme.fieldLine
        }
        contentItem: ColumnLayout {
            spacing: 8
            // A miniature of the window. "system" shows the dark one on the
            // left half and the light one on the right.
            Item {
                id: sample
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 4
                Layout.bottomMargin: 0

                MiniWindow {
                    anchors.fill: parent
                    looksDark: choice.mode !== "light"
                }
                Item {
                    visible: choice.mode === "system"
                    x: Math.round(parent.width / 2)
                    width: parent.width - x
                    height: parent.height
                    clip: true
                    MiniWindow {
                        x: -parent.x
                        width: sample.width
                        height: sample.height
                        looksDark: false
                    }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: 6
                spacing: 5
                Icon {
                    visible: choice.chosen
                    name: "check"
                    size: 12
                    color: Theme.accentInk
                }
                Text {
                    text: choice.text
                    color: choice.chosen ? Theme.accentInk : Theme.textBody
                    font.weight: choice.chosen ? Font.DemiBold : Font.Normal
                }
            }
        }
    }

    component PageTitle: Text {
        Layout.bottomMargin: 8
        color: Theme.textPrimary
        font.pixelSize: 17
        font.weight: Font.DemiBold
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Left navigation rail (L1 panel, darker than the L1.5 content surface).
        Rectangle {
            Layout.preferredWidth: 184
            Layout.fillHeight: true
            color: Theme.panel
            radius: Theme.radiusLarge
            // Square off the right side, which meets the content.
            Rectangle {
                anchors.right: parent.right
                width: parent.radius
                height: parent.height
                color: parent.color
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                anchors.topMargin: 18
                spacing: 3

                Text {
                    Layout.leftMargin: 10
                    Layout.bottomMargin: 10
                    text: "设置"
                    color: Theme.textSecondary
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    font.letterSpacing: 0.6
                }
                Repeater {
                    model: [{ icon: "sun", text: "外观" }, { icon: "shared", text: "公用素材" }, { icon: "grid", text: "图库" },
                            { icon: "database", text: "数据" }, { icon: "info", text: "关于" }]
                    SidebarItem {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        iconName: modelData.icon
                        text: modelData.text
                        selected: root.page === index
                        onClicked: root.page = index
                    }
                }
                Item {
                    Layout.fillHeight: true
                }
            }
        }
        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.line
        }

        // Right: the chosen settings page.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            HsButton {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 14
                z: 1
                kind: "ghost"
                iconName: "close"
                implicitWidth: 28
                implicitHeight: 28
                Accessible.name: "关闭"
                onClicked: root.close()
            }

            Connections {
                target: root
                function onPageChanged() {
                    pageFade.restart()
                }
            }

            NumberAnimation {
                id: pageFade
                target: settingsStack
                property: "opacity"
                from: 0.35
                to: 1.0
                duration: 140
                easing.type: Easing.OutCubic
            }

            StackLayout {
                id: settingsStack
                anchors.fill: parent
                anchors.margins: 24
                anchors.topMargin: 22
                currentIndex: root.page

                // --- Appearance ---
                ColumnLayout {
                    spacing: 12
                    PageTitle {
                        text: "外观"
                    }
                    SettingCard {
                        Setting {
                            title: "界面颜色"
                            hint: "“跟随系统”会随 Windows 的深色、浅色设置自动切换。预览图片的页面始终是深色，方便看清画面。"
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Repeater {
                                model: [{ mode: "dark", text: "深色" }, { mode: "light", text: "浅色" },
                                        { mode: "system", text: "跟随系统" }]
                                ThemeChoice {
                                    required property var modelData
                                    // The same starting width, so the three share the row equally.
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 100
                                    mode: modelData.mode
                                    text: modelData.text
                                }
                            }
                        }
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                }

                // --- Shared assets ---
                ColumnLayout {
                    spacing: 12
                    PageTitle {
                        text: "公用素材"
                    }
                    SettingCard {
                        Setting {
                            title: "公用素材文件夹"
                            hint: "团队共用的素材放在这里，可以是共享盘上的文件夹。右键素材选“复制到公用素材”就能把它放进来。"
                            HsButton {
                                kind: files.sharedFolder === "" ? "primary" : "plain"
                                text: files.sharedFolder === "" ? "选择…" : "更换…"
                                onClicked: sharedDialog.open()
                            }
                            HsButton {
                                visible: files.sharedFolder !== ""
                                text: "不再使用"
                                onClicked: files.clearSharedFolder()
                            }
                        }
                        PathBox {
                            empty: files.sharedFolder === ""
                            text: empty ? "还没有设置" : files.sharedFolder
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        Layout.rightMargin: 4
                        wrapMode: Text.Wrap
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        lineHeight: 1.35
                        text: "公用素材只出现在左侧“公用素材”一项里，查找重复文件时不参与比较，也不能从这里移到回收站。"
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                }

                // --- Library ---
                ColumnLayout {
                    spacing: 12
                    PageTitle {
                        text: "图库"
                    }
                    SettingCard {
                        Setting {
                            title: "重新扫描"
                            hint: "文件夹有变化时图库会自己更新。如果发现没跟上，可以手动再扫一遍；之前失败的缩略图也会重试。"
                            HsButton {
                                iconName: "refresh"
                                text: "重新扫描全部文件夹"
                                enabled: app.folderCount > 0
                                onClicked: app.rescanAll()
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Theme.radius + 2
                        color: Theme.field
                        border.width: 1
                        border.color: Theme.line

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 10

                            Setting {
                                title: "已排除的子文件夹"
                                hint: "这些子文件夹里的素材不会出现在图库里。在左侧右键一个子文件夹可以排除它。"
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: Theme.radiusSmall
                                color: Theme.fieldDeep
                                border.width: 1
                                border.color: Theme.line

                                Text {
                                    anchors.centerIn: parent
                                    visible: app.excludedFolders.length === 0
                                    color: Theme.textSecondary
                                    font.pixelSize: 12
                                    text: "没有排除任何子文件夹"
                                }
                                ListView {
                                    id: excludedList
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    clip: true
                                    spacing: 2
                                    model: app.excludedFolders
                                    ScrollBar.vertical: HsScrollBar {}
                                    delegate: RowLayout {
                                        required property string modelData
                                        width: excludedList.width - 12
                                        spacing: 8
                                        Icon {
                                            Layout.leftMargin: 6
                                            name: "eyeOff"
                                            size: 13
                                            color: Theme.textSecondary
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData
                                            elide: Text.ElideMiddle
                                            color: Theme.textBody
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 12
                                        }
                                        HsButton {
                                            kind: "ghost"
                                            implicitHeight: 26
                                            text: "恢复显示"
                                            onClicked: app.includeFolder(modelData)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // --- Data ---
                ColumnLayout {
                    spacing: 12
                    PageTitle {
                        text: "数据"
                    }
                    SettingCard {
                        Setting {
                            title: "数据位置"
                            hint: "收藏、标签、备注、合集和缩略图缓存保存在这里。素材文件本身不会被移动。更改位置后软件会自动重启。"
                            HsButton {
                                text: "更改…"
                                onClicked: dataDialog.open()
                            }
                            HsButton {
                                text: "恢复默认"
                                onClicked: {
                                    confirmMove.toDefault = true
                                    confirmMove.open()
                                }
                            }
                        }
                        PathBox {
                            text: app.dataFolder()
                        }
                    }
                    SettingCard {
                        Setting {
                            title: "清空数据"
                            dangerTitle: true
                            hint: "清除文件夹列表、收藏、标签、备注、合集、最近预览和缩略图缓存，从头开始。素材文件不受影响。清空后无法恢复。"
                            HsButton {
                                kind: "dangerSoft"
                                iconName: "trash"
                                text: "清空数据…"
                                onClicked: confirmClear.open()
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        visible: text !== ""
                        wrapMode: Text.Wrap
                        color: Theme.accentInk
                        font.pixelSize: 12
                        lineHeight: 1.35
                        text: root.dataMessage
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                }

                // --- About ---
                ColumnLayout {
                    spacing: 12
                    PageTitle {
                        text: "关于"
                    }
                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14

                            Image {
                                Layout.preferredWidth: 48
                                Layout.preferredHeight: 48
                                source: "qrc:/icons/app.svg"
                                sourceSize: Qt.size(96, 96)
                                smooth: true
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Text {
                                    text: "HDR Shelf"
                                    color: Theme.textPrimary
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    text: "版本 " + Qt.application.version
                                    color: Theme.textSecondary
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 12
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: Theme.textBody
                            font.pixelSize: 13
                            lineHeight: 1.4
                            text: "HDR / EXR 素材的预览与管理工具。全部功能离线可用，不会修改素材文件。"
                        }
                    }
                    SettingCard {
                        id: legacyCard
                        readonly property string text: app.legacySummary()
                        visible: text !== ""
                        Setting {
                            title: "旧版数据"
                            hint: legacyCard.text
                        }
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                }
            }
        }
    }
}
