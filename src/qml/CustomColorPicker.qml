import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: root
    objectName: "customColorPicker"
    spacing: 12

    signal back()
    signal canceled()
    signal preview(color value)
    signal accepted(color value)

    property real hue: 0
    property real saturation: 0
    property real brightness: 1
    readonly property color trial: Qt.hsva(hue, saturation, brightness, 1).toString()
    readonly property bool valid: validHex(hex.text)

    function validHex(text) {
        return /^#?[0-9a-fA-F]{6}$/.test(text)
    }

    // At most 20 previews/s. Above twice the target catalogue size, or if
    // reordering and updating the grid already took a frame, wait for release.
    // Keep keyboard and HEX edits responsive without a pointer release.
    property bool slowPreview: false
    readonly property bool releaseOnly: slowPreview || app.assets.count > 20000
    readonly property bool deferDrag: releaseOnly && (wheel.dragging || level.pressed)

    // Throttle rather than debounce: even a continuous drag produces previews.
    // A release flushes the latest sample immediately. Closing the picker
    // unloads this component, so queued samples cannot undo a cancel.
    Timer {
        id: refresh
        interval: 50
        onTriggered: if (!root.deferDrag) root.flush()
    }

    function schedulePreview() {
        hex.text = trial.toString().toUpperCase()
        if (!deferDrag && !refresh.running)
            refresh.start()
    }
    function flush() {
        refresh.stop()
        const started = Date.now()
        preview(trial)
        if (Date.now() - started >= 16)
            slowPreview = true
    }
    function selectColor(value: color) {
        if (value.hsvHue >= 0)
            hue = value.hsvHue
        saturation = value.hsvSaturation
        brightness = value.hsvValue
    }
    function apply() {
        if (valid) {
            flush()
            accepted(trial)
        }
    }
    function focusWheel() {
        wheel.forceActiveFocus(Qt.TabFocusReason)
    }
    Component.onCompleted: {
        selectColor(app.matchingColor ? app.matchColor : "#5b9bea")
        hex.text = trial.toString().toUpperCase()
        focusWheel()
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        HsButton {
            objectName: "colorBack"
            iconName: "back"
            kind: "ghost"
            implicitWidth: 26
            implicitHeight: 26
            Accessible.name: "返回预设颜色"
            tip: "返回预设颜色"
            onClicked: root.back()
        }
        Text {
            Layout.fillWidth: true
            text: "自定义颜色"
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: Theme.textPrimary
        }
        Rectangle {
            implicitWidth: modeRow.implicitWidth + 12
            implicitHeight: 20
            radius: 5
            color: Theme.field
            border.width: 1
            border.color: Theme.line

            RowLayout {
                id: modeRow
                anchors.centerIn: parent
                spacing: 5
                Rectangle {
                    implicitWidth: 6
                    implicitHeight: 6
                    radius: 3
                    color: root.releaseOnly ? Theme.warning : Theme.good
                }
                Text {
                    text: root.releaseOnly ? "松手更新排序" : "实时预览"
                    color: Theme.textSecondary
                    font.pixelSize: 10
                }
            }
        }
    }

    ColorWheel {
        id: wheel
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: Math.min(272, Math.max(196, Window.height - 310))
        Layout.preferredHeight: width
        hue: root.hue
        saturation: root.saturation
        brightness: root.brightness
        onMoved: (h, s) => {
            root.hue = h
            root.saturation = s
            root.schedulePreview()
        }
        onReleased: root.flush()
        Keys.onReturnPressed: root.apply()
        Keys.onEnterPressed: root.apply()
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Icon {
            name: "sun"
            size: 15
            color: Theme.textSecondary
        }
        Slider {
            id: level
            objectName: "colorBrightness"
            Layout.fillWidth: true
            implicitHeight: 24
            Accessible.name: "亮度"
            value: root.brightness
            stepSize: 0.01
            onMoved: {
                root.brightness = value
                root.schedulePreview()
            }
            onPressedChanged: if (!pressed) root.flush()
            Keys.onReturnPressed: root.apply()
            Keys.onEnterPressed: root.apply()

            background: Rectangle {
                x: level.leftPadding
                y: (level.height - height) / 2
                width: level.availableWidth
                height: 10
                radius: height / 2
                border.width: 1
                border.color: level.visualFocus ? Theme.accent : Theme.fieldLine
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "black" }
                    GradientStop { position: 1; color: Qt.hsva(root.hue, root.saturation, 1, 1) }
                }
            }
            handle: Rectangle {
                x: level.leftPadding + level.visualPosition * (level.availableWidth - width)
                y: (level.height - height) / 2
                implicitWidth: 16
                implicitHeight: 16
                radius: 8
                color: Theme.imageWell
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: 7
                    color: root.trial
                    border.width: 2
                    border.color: "white"
                }
            }
        }
        Text {
            text: Math.round(root.brightness * 100) + "%"
            Layout.preferredWidth: 36
            horizontalAlignment: Text.AlignRight
            color: Theme.textBody
            font.family: Theme.monoFamily
            font.pixelSize: 12
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        HsTextField {
            id: hex
            objectName: "colorHex"
            Layout.fillWidth: true
            implicitHeight: 32
            leftPadding: 44
            font.family: Theme.monoFamily
            font.pixelSize: 13
            color: root.valid ? Theme.textPrimary : Theme.danger
            Accessible.name: "十六进制颜色值"
            onTextEdited: {
                refresh.stop()
                // textEdited can run before the textChanged binding catches up.
                if (root.validHex(text)) {
                    root.selectColor(text.startsWith("#") ? text : "#" + text)
                    refresh.start()
                }
            }
            onAccepted: root.apply()
            onActiveFocusChanged: if (!activeFocus && root.valid) text = root.trial.toString().toUpperCase()
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: "HEX"
                font.family: Theme.monoFamily
                font.pixelSize: 11
                color: Theme.textSecondary
            }
        }

        // Unified rounded swatch: left half restores the committed colour when active,
        // right half previews the trial colour, separated by a single 1 px divider.
        Item {
            implicitWidth: app.matchingColor ? 76 : 52
            implicitHeight: 32

            Button {
                id: restore
                objectName: "colorRestore"
                visible: app.matchingColor
                x: 0
                y: 0
                width: 38
                height: 32
                padding: 0
                Accessible.name: "恢复原色"
                onClicked: {
                    root.selectColor(app.matchColor)
                    root.schedulePreview()
                    root.flush()
                }
                background: Rectangle {
                    topLeftRadius: Theme.radius
                    bottomLeftRadius: Theme.radius
                    topRightRadius: 0
                    bottomRightRadius: 0
                    color: app.matchingColor ? app.matchColor : "transparent"
                }
                contentItem: Item {
                    Rectangle {
                        anchors.centerIn: parent
                        width: 20
                        height: 20
                        radius: 10
                        color: "#b00c0d10"
                        opacity: restore.hovered ? 0.92 : 0

                        Behavior on opacity {
                            NumberAnimation { duration: 110 }
                        }

                        Icon {
                            anchors.centerIn: parent
                            name: "refresh"
                            size: 11
                            color: Theme.textPrimary
                        }
                    }
                }
                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
                HsToolTip {
                    parent: restore
                    visible: restore.hovered
                    text: "点一下恢复原色 " + app.matchColor.toString().toUpperCase()
                }
            }
            Rectangle {
                x: app.matchingColor ? 38 : 0
                y: 0
                width: app.matchingColor ? 38 : 52
                height: 32
                radius: Theme.radius
                topLeftRadius: app.matchingColor ? 0 : radius
                bottomLeftRadius: app.matchingColor ? 0 : radius
                color: root.trial
            }
            Rectangle {
                visible: app.matchingColor
                x: 38
                y: 1
                width: 1
                height: 30
                color: "#55000000"
                z: 1
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius
                color: "transparent"
                border.width: 1
                border.color: restore.hovered || restore.visualFocus ? Theme.borderStrong : Theme.fieldLine
                z: 2

                Behavior on border.color {
                    ColorAnimation { duration: 110 }
                }
            }
        }
    }

    Text {
        visible: !root.valid
        text: "请输入六位色值，如 #5B9BEA"
        color: Theme.danger
        font.pixelSize: 12
    }
    Rectangle {
        color: Theme.line
        Layout.fillWidth: true
        implicitHeight: 1
    }
    RowLayout {
        spacing: 8
        Layout.fillWidth: true

        HsButton {
            objectName: "colorCancel"
            Layout.fillWidth: true
            Layout.preferredWidth: 114
            implicitHeight: 32
            text: "取消"
            onClicked: root.canceled()
        }
        HsButton {
            objectName: "colorApply"
            Layout.fillWidth: true
            Layout.preferredWidth: 158
            implicitHeight: 32
            kind: "primary"
            text: "应用排序"
            iconName: "check"
            enabled: root.valid
            onClicked: root.apply()
        }
    }
}
