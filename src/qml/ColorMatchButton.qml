import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Toolbar control for ordering the library by colour: pick a colour and the
// assets closest to it come first. Nothing is hidden. The small cross takes
// the colour away again and the usual sort order returns.
Item {
    id: root

    // Without its label, for narrow windows.
    property bool compact: false

    signal previewStarted()
    signal previewCanceled()

    function open(custom = false) {
        picker.open()
        picker.custom = custom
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

    readonly property string activeColorName: {
        if (!app.matchingColor)
            return ""
        for (let i = 0; i < presets.length; ++i) {
            if (Qt.colorEqual(app.matchColor, presets[i].color))
                return presets[i].name
        }
        return "自定义"
    }

    // What the label adds to the width, and the width with the label, whether
    // or not it shows now: the toolbar decides from these when to go compact.
    readonly property real labelExtra: label.implicitWidth + content.spacing + 6
    readonly property real compactWidth: 14 + (app.matchingColor ? content.spacing + 16 : 0) + 16
    readonly property real fullWidth: compactWidth + labelExtra

    implicitWidth: button.implicitWidth
    implicitHeight: Theme.controlHeight

    component SpectrumIcon: Image {
        source: "qrc:/icons/colorWheel.svg"
        sourceSize: Qt.size(48, 48)
    }

    Button {
        id: button
        objectName: "colorButton"
        anchors.fill: parent
        implicitWidth: content.implicitWidth + (root.compact ? 16 : 22)
        focusPolicy: Qt.TabFocus
        Accessible.name: "按颜色排序"
        onClicked: picker.visible ? picker.close() : picker.open()

        HsToolTip {
            parent: button
            visible: button.hovered && !picker.visible
            delay: 600
            text: app.matchingColor ? "现在按颜色接近程度排序，点一下换颜色" : "按颜色排序：选一个颜色，素材按接近程度排列"
        }

        background: Rectangle {
            radius: Theme.radius
            color: app.matchingColor ? Theme.accentSoft : button.down ? Theme.pressed : button.hovered ? Theme.raised : Theme.field
            border.width: 1
            border.color: app.matchingColor ? Theme.accentLine : button.visualFocus ? Theme.accent
                : button.hovered ? Theme.borderStrong : Theme.fieldLine

            Behavior on color {
                ColorAnimation { duration: 110 }
            }
            Behavior on border.color {
                ColorAnimation { duration: 110 }
            }
        }
        contentItem: Item {
            RowLayout {
                id: content
                anchors.centerIn: parent
                spacing: 7

                Item {
                    implicitWidth: 14
                    implicitHeight: 14
                    SpectrumIcon {
                        anchors.fill: parent
                        visible: !app.matchingColor
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: 7
                        border.color: Theme.borderStrong
                        color: app.matchingColor ? app.matchColor : "transparent"
                        visible: app.matchingColor
                    }
                }
                Text {
                    id: label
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
        objectName: "colorPicker"
        y: root.height + 6
        width: 320
        padding: 16
        margins: 8
        property bool custom: false
        property bool previewing: false

        function discard() {
            if (previewing) {
                app.assets.cancelColorPreview()
                previewing = false
                root.previewCanceled()
            }
            custom = false
        }

        // The popup takes the keyboard while it is open: Tab walks through the
        // colours, Enter or Space picks one, Esc closes.
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onOpened: {
            if (!custom)
                presetRepeater.itemAt(0).forceActiveFocus(Qt.TabFocusReason)
        }
        onAboutToHide: discard()
        onClosed: button.forceActiveFocus(Qt.TabFocusReason)

        enter: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    from: 0.0
                    to: 1.0
                    duration: 130
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "scale"
                    from: 0.96
                    to: 1.0
                    duration: 130
                    easing.type: Easing.OutCubic
                }
            }
        }

        // No fade-out, for the keyboard focus: see HsDialog.

        background: Rectangle {
            color: Theme.raised
            radius: Theme.radius + 2
            border.width: 1
            border.color: Theme.borderStrong
        }
        contentItem: ColumnLayout {
            spacing: 12

            Loader {
                id: editor
                active: picker.custom
                visible: active
                focus: active
                Layout.fillWidth: true
                sourceComponent: CustomColorPicker {
                    onPreview: value => {
                        if (!picker.previewing) {
                            picker.previewing = true
                            root.previewStarted()
                        }
                        app.assets.previewMatchColor(value)
                    }
                    onAccepted: value => {
                        app.matchColor = value
                        picker.previewing = false
                        picker.close()
                    }
                    onBack: {
                        picker.discard()
                        customButton.forceActiveFocus(Qt.TabFocusReason)
                    }
                    onCanceled: picker.close()
                }
            }

            RowLayout {
                visible: !picker.custom
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: "按颜色接近度排序"
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
                Rectangle {
                    implicitWidth: chipRow.implicitWidth + 12
                    implicitHeight: 20
                    radius: 5
                    color: app.matchingColor ? Theme.accentSoft : Theme.field
                    border.width: 1
                    border.color: app.matchingColor ? Theme.accentLine : Theme.line

                    RowLayout {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Rectangle {
                            visible: app.matchingColor
                            implicitWidth: 8
                            implicitHeight: 8
                            radius: 4
                            color: app.matchingColor ? app.matchColor : "transparent"
                            border.width: 1
                            border.color: Theme.veil(0.22)
                        }
                        Text {
                            text: app.matchingColor
                                ? root.activeColorName + " " + app.matchColor.toString().toUpperCase()
                                : "未启用"
                            color: app.matchingColor ? Theme.accentInk : Theme.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 10
                        }
                    }
                }
            }
            GridLayout {
                visible: !picker.custom
                Layout.alignment: Qt.AlignHCenter
                columns: 6
                rowSpacing: 10
                columnSpacing: 14
                Repeater {
                    id: presetRepeater
                    model: root.presets
                    AbstractButton {
                        id: preset
                        required property var modelData
                        readonly property bool chosen: app.matchingColor && Qt.colorEqual(app.matchColor, modelData.color)
                        readonly property bool ringed: chosen || visualFocus
                        implicitWidth: 32
                        implicitHeight: 32
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: modelData.name
                        scale: pressed ? 0.92 : hovered ? 1.1 : 1.0
                        Keys.onReturnPressed: clicked()
                        Keys.onEnterPressed: clicked()
                        onClicked: {
                            app.matchColor = modelData.color
                            picker.close()
                        }

                        Behavior on scale {
                            NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
                        }

                        HsToolTip {
                            parent: preset
                            visible: preset.hovered
                            delay: 350
                            text: preset.modelData.name + " · " + preset.modelData.color.toUpperCase()
                        }

                        // Double-ring indicator: dark gap keeps warm yellow and white legible.
                        background: Item {
                            Rectangle {
                                anchors.fill: parent
                                radius: 16
                                color: "transparent"
                                border.width: 2
                                border.color: preset.ringed ? Theme.accent : "transparent"

                                Behavior on border.color {
                                    ColorAnimation { duration: 110 }
                                }
                            }
                            Rectangle {
                                anchors.centerIn: parent
                                width: preset.ringed ? 24 : 28
                                height: width
                                radius: width / 2
                                color: preset.modelData.color
                                border.width: 1
                                border.color: preset.hovered && !preset.ringed ? Theme.textPrimary : "#38ffffff"

                                Behavior on width {
                                    NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
                                }
                            }
                        }
                        HoverHandler {
                            cursorShape: Qt.PointingHandCursor
                        }
                    }
                }
            }
            RowLayout {
                visible: !picker.custom
                Layout.fillWidth: true
                spacing: 8
                HsButton {
                    id: customButton
                    objectName: "customColorButton"
                    Layout.fillWidth: true
                    text: "自定义颜色…"
                    onClicked: picker.custom = true
                    contentItem: Item {
                        Row {
                            anchors.centerIn: parent
                            spacing: 7
                            SpectrumIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 16
                                height: 16
                            }
                            Text {
                                text: customButton.text
                                color: customButton.contentColor
                            }
                        }
                    }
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
}
