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
        spacing: 4
        HsButton {
            objectName: "colorBack"
            iconName: "back"
            kind: "ghost"
            implicitWidth: 28
            Accessible.name: "返回预设颜色"
            onClicked: root.back()
        }
        Text {
            Layout.fillWidth: true
            text: "自定义颜色"
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: Theme.textPrimary
        }
        Text {
            text: root.releaseOnly ? "松手更新排序" : "实时预览"
            color: Theme.textSecondary
            font.pixelSize: 11
        }
        HsButton {
            iconName: "close"
            kind: "ghost"
            implicitWidth: 28
            Accessible.name: "关闭"
            onClicked: root.canceled()
        }
    }

    ColorWheel {
        id: wheel
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: Math.min(276, Math.max(190, Window.height - 330))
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
        spacing: 12

        Icon {
            name: "sun"
            size: 19
        }
        Slider {
            id: level
            objectName: "colorBrightness"
            Layout.fillWidth: true
            implicitHeight: 26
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
                height: 11
                radius: height / 2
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
                implicitWidth: 18
                implicitHeight: 18
                radius: 9
                color: Theme.imageWell
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: 8
                    color: root.trial
                    border.width: 2
                    border.color: "white"
                }
            }
        }
        Text {
            text: Math.round(root.brightness * 100) + "%"
            Layout.preferredWidth: 38
            horizontalAlignment: Text.AlignRight
            color: Theme.textBody
            font.family: Theme.monoFamily
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        HsTextField {
            id: hex
            objectName: "colorHex"
            Layout.fillWidth: true
            implicitHeight: 36
            leftPadding: 51
            font.family: Theme.monoFamily
            font.pixelSize: 15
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
                anchors.leftMargin: 11
                anchors.verticalCenter: parent.verticalCenter
                text: "HEX"
                font.family: Theme.monoFamily
                font.pixelSize: 12
                color: Theme.textSecondary
            }
        }

        Row {
            // The left half keeps the committed colour even while the grid moves.
            Button {
                id: restore
                objectName: "colorRestore"
                visible: app.matchingColor
                width: 39
                height: 36
                Accessible.name: "恢复原色"
                onClicked: {
                    root.selectColor(app.matchColor)
                    root.schedulePreview()
                    root.flush()
                }
                background: Rectangle {
                    topLeftRadius: Theme.radius
                    bottomLeftRadius: Theme.radius
                    color: app.matchingColor ? app.matchColor : "transparent"
                    border.color: restore.hovered || restore.visualFocus ? Theme.textPrimary : Theme.fieldLine
                }
                HsToolTip {
                    visible: restore.hovered
                    text: "恢复原色 " + app.matchColor.toString().toUpperCase()
                }
            }
            Rectangle {
                width: app.matchingColor ? 39 : 56
                height: 36
                radius: Theme.radius
                topLeftRadius: app.matchingColor ? 0 : radius
                bottomLeftRadius: app.matchingColor ? 0 : radius
                color: root.trial
                border.color: Theme.fieldLine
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
        spacing: 10
        Layout.fillWidth: true

        HsButton {
            objectName: "colorCancel"
            Layout.fillWidth: true
            Layout.preferredWidth: 118
            implicitHeight: 35
            text: "取消"
            onClicked: root.canceled()
        }
        HsButton {
            objectName: "colorApply"
            Layout.fillWidth: true
            Layout.preferredWidth: 156
            implicitHeight: 35
            kind: "primary"
            text: "应用排序"
            iconName: "check"
            enabled: root.valid
            onClicked: root.apply()
        }
    }
}
