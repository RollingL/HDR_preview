import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

// Toolbar control for ordering the library by colour: pick a colour and the
// assets closest to it come first. Nothing is hidden. The small cross takes
// the colour away again and the usual sort order returns.
Item {
    id: root

    // Without its label, for narrow windows.
    property bool compact: false

    // The picker opens itself; for --show color.
    function open() {
        picker.open()
    }

    // Colours HDRIs are usually looked for by, by row: skies, nature, warm light, neutrals.
    readonly property var presets: [
        { name: "天蓝", color: "#5b9bea" }, { name: "深蓝", color: "#1f3f7a" },
        { name: "青色", color: "#3fb8c4" }, { name: "草绿", color: "#5c9a3c" },
        { name: "暖黄", color: "#e8c75a" }, { name: "橙色", color: "#ee8a3a" },
        { name: "红色", color: "#d2483e" }, { name: "粉紫", color: "#b987c9" },
        { name: "棕色", color: "#7a5a3c" }, { name: "白色", color: "#f2f2f2" },
        { name: "灰色", color: "#808080" }, { name: "黑色", color: "#141414" }
    ]

    implicitWidth: button.implicitWidth
    implicitHeight: Theme.controlHeight

    Button {
        id: button
        anchors.fill: parent
        implicitWidth: content.implicitWidth + (root.compact ? 16 : 22)
        focusPolicy: Qt.TabFocus
        Accessible.name: "按颜色排序"
        ToolTip.visible: hovered && !picker.visible
        ToolTip.delay: 600
        ToolTip.text: app.matchingColor ? "现在按颜色接近程度排序，点一下换颜色" : "按颜色排序：选一个颜色，素材按接近程度排列"
        onClicked: picker.visible ? picker.close() : picker.open()

        background: Rectangle {
            radius: Theme.radiusSmall
            color: app.matchingColor ? Theme.accentSoft : button.down ? Theme.pressed : button.hovered ? Theme.raised : Theme.field
            border.width: 1
            border.color: app.matchingColor ? Theme.accentLine : button.visualFocus ? Theme.accent : Theme.fieldLine
        }
        contentItem: Item {
            RowLayout {
                id: content
                anchors.centerIn: parent
                spacing: 7

                // The chosen colour, or a hint of a spectrum when none is chosen.
                Rectangle {
                    implicitWidth: 14
                    implicitHeight: 14
                    radius: 7
                    border.width: 1
                    border.color: Theme.borderStrong
                    color: app.matchingColor ? app.matchColor : "transparent"
                    gradient: app.matchingColor ? null : spectrum
                    Gradient {
                        id: spectrum
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#5b9bea" }
                        GradientStop { position: 0.5; color: "#e8c75a" }
                        GradientStop { position: 1.0; color: "#d2483e" }
                    }
                }
                Text {
                    visible: !root.compact
                    text: app.matchingColor ? "按颜色" : "颜色"
                    color: app.matchingColor ? Theme.accentInk : Theme.textBody
                    font: button.font
                }
                // Back to the usual order.
                Item {
                    visible: app.matchingColor
                    implicitWidth: 16
                    implicitHeight: 16
                    Rectangle {
                        anchors.fill: parent
                        radius: 8
                        color: clearArea.containsMouse ? Theme.overlayControlHover : "transparent"
                    }
                    Icon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 10
                        color: Theme.accentInk
                    }
                    MouseArea {
                        id: clearArea
                        anchors.fill: parent
                        anchors.margins: -3
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.clearMatchColor()
                    }
                }
            }
        }
    }

    Popup {
        id: picker
        y: root.height + 6
        padding: 12
        // The popup takes the keyboard while it is open: Tab walks through the
        // colours, Enter or Space picks one, Esc closes.
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onOpened: presetRepeater.itemAt(0).forceActiveFocus(Qt.TabFocusReason)
        onClosed: button.forceActiveFocus(Qt.TabFocusReason)

        background: Rectangle {
            color: Theme.raised
            radius: Theme.radius
            border.width: 1
            border.color: Theme.borderStrong
        }
        contentItem: ColumnLayout {
            spacing: 10

            Text {
                text: "选一个颜色，越接近的素材排得越前"
                color: Theme.textSecondary
                font.pixelSize: 12
            }
            GridLayout {
                columns: 6
                rowSpacing: 8
                columnSpacing: 8
                Repeater {
                    id: presetRepeater
                    model: root.presets
                    AbstractButton {
                        id: preset
                        required property var modelData
                        readonly property bool chosen: app.matchingColor && Qt.colorEqual(app.matchColor, modelData.color)
                        implicitWidth: 30
                        implicitHeight: 30
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: modelData.name
                        ToolTip.visible: hovered
                        ToolTip.delay: 400
                        ToolTip.text: modelData.name
                        Keys.onReturnPressed: clicked()
                        Keys.onEnterPressed: clicked()
                        onClicked: {
                            app.matchColor = modelData.color
                            picker.close()
                        }
                        background: Rectangle {
                            radius: width / 2
                            color: preset.modelData.color
                            border.width: preset.chosen || preset.visualFocus ? 2 : 1
                            border.color: preset.chosen || preset.visualFocus ? Theme.accent
                                : preset.hovered ? Theme.textPrimary : Theme.borderStrong
                        }
                        HoverHandler {
                            cursorShape: Qt.PointingHandCursor
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                HsButton {
                    text: "自定义颜色…"
                    onClicked: {
                        picker.close()
                        customDialog.selectedColor = app.matchingColor ? app.matchColor : "#5b9bea"
                        customDialog.open()
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                HsButton {
                    visible: app.matchingColor
                    kind: "ghost"
                    text: "取消颜色排序"
                    onClicked: {
                        app.clearMatchColor()
                        picker.close()
                    }
                }
            }
        }
    }

    ColorDialog {
        id: customDialog
        title: "选择要匹配的颜色"
        onAccepted: app.matchColor = selectedColor
    }
}
