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
            enabled: app.folders.length > 0
            onClicked: app.rescanAll()
        }

        Heading {
            text: "数据位置"
        }
        Hint {
            text: "收藏、标签、备注、合集和缩略图缓存保存在这里。素材文件本身不会被移动。"
        }
        PathText {
            text: app.dataFolder()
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
