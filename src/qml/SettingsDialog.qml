import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// The few things that are set once rather than while working. View choices
// (grid or list, thumbnail size, tone mapping) are simply remembered where
// they are made and need no entry here.
HsDialog {
    id: root

    title: "设置"
    width: 560
    acceptText: ""
    rejectText: "关闭"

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
            + "那里已经有图库数据的话会直接使用，没有就把现在的数据复制过去。现在位置的数据原样保留，不会被删除。缩略图会重新生成。"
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

    component Heading: Text {
        Layout.topMargin: 8
        color: Theme.textPrimary
        font.weight: Font.DemiBold
    }
    component Hint: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textSecondary
        font.pixelSize: 12
        lineHeight: 1.25
    }
    component PathText: TextEdit {
        Layout.fillWidth: true
        readOnly: true
        selectByMouse: true
        wrapMode: TextEdit.WrapAnywhere
        color: Theme.textBody
        selectionColor: Theme.accentSoft
        selectedTextColor: Theme.textPrimary
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Heading {
            Layout.topMargin: 0
            text: "公用素材文件夹"
        }
        Hint {
            text: "团队共用的素材放在这里。右键素材可以把它复制进来。"
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            PathText {
                text: files.sharedFolder === "" ? "还没有设置" : files.sharedFolder
                color: files.sharedFolder === "" ? Theme.textSecondary : Theme.textBody
            }
            HsButton {
                text: files.sharedFolder === "" ? "选择…" : "更换…"
                onClicked: sharedDialog.open()
            }
            HsButton {
                visible: files.sharedFolder !== ""
                text: "不再使用"
                onClicked: files.clearSharedFolder()
            }
        }

        Heading {
            text: "图库"
        }
        Hint {
            text: "文件夹有变化时图库会自己更新。如果发现没跟上，可以手动重新扫描一遍。"
        }
        HsButton {
            text: "重新扫描全部文件夹"
            enabled: app.folderCount > 0
            onClicked: app.rescanAll()
        }

        Heading {
            visible: app.excludedFolders.length > 0
            text: "已排除的子文件夹"
        }
        // A long list scrolls by itself instead of pushing the rest out of the window.
        ScrollView {
            id: excludedScroll
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(excludedColumn.implicitHeight, 132)
            visible: app.excludedFolders.length > 0
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical: HsScrollBar {
                parent: excludedScroll
                x: excludedScroll.width - width
                height: excludedScroll.height
                policy: excludedScroll.contentHeight > excludedScroll.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
            }
            ColumnLayout {
                id: excludedColumn
                width: parent.width - (excludedScroll.contentHeight > excludedScroll.height ? 14 : 0)
                spacing: 6
                Repeater {
                    model: app.excludedFolders
                    RowLayout {
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 8
                        PathText {
                            text: modelData
                        }
                        HsButton {
                            text: "恢复显示"
                            onClicked: app.includeFolder(modelData)
                        }
                    }
                }
            }
        }

        Heading {
            text: "数据位置"
        }
        Hint {
            text: "收藏、标签、备注、合集和缩略图缓存保存在这里。素材文件本身不会被移动。"
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            PathText {
                text: app.dataFolder()
            }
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
        Hint {
            visible: text !== ""
            color: Theme.accentInk
            text: root.dataMessage
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Hint {
                text: "清空图库的全部数据，从头开始。素材文件不受影响。"
            }
            HsButton {
                text: "清空数据…"
                onClicked: confirmClear.open()
            }
        }

        Hint {
            visible: text !== ""
            text: app.legacySummary()
        }

        Hint {
            Layout.topMargin: 10
            text: "HDR Shelf " + Qt.application.version
        }
    }
}
