import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import HDRShelf

// Full-window preview of one image: flat or 360°, with floating optical HUD
// controls. Opened from the library; Esc returns, arrow keys step through.
FocusScope {
    id: root

    // 0 when a file was opened directly instead of from the library.
    property var assetId: 0
    property string title
    // Bumped whenever the list or the asset's data may have changed.
    property int revision: 0
    // Hides all floating HUD chrome for unobstructed inspection (toggled via H).
    property bool hudHidden: false
    onHudHiddenChanged: adjustment.hide()
    // The list as it was when the preview was opened. Stepping follows this
    // and not the live list: looking at an image can move it there ("最近预览"
    // puts it first, un-favouriting drops it from "收藏"), and following that
    // would bounce between the same two images.
    property var order: []
    readonly property int position: assetId !== 0 ? order.indexOf(assetId) : -1
    readonly property bool favorite: (revision, assetId !== 0 && app.current.id === assetId && app.current.favorite)
    signal closeRequested()

    // Opens `id` from the library and remembers the list's order for stepping.
    function openAsset(id) {
        order = app.assets.ids()
        showAsset(id)
    }
    function showAsset(id) {
        assetId = id
        title = app.assetName(id)
        resetExposure()
        standIn.source = app.thumbnailUrl(id)
        preview.source = app.fileUrl(id)
        app.recordPreview(id)
        const index = app.assets.rowOf(id)
        if (index >= 0)
            app.assets.select(index)
    }
    function showFile(url) {
        assetId = 0
        const text = decodeURIComponent(url.toString())
        title = text.substring(text.lastIndexOf("/") + 1)
        resetExposure()
        standIn.source = ""
        preview.source = url
    }
    // Every image starts at 0 EV: an adjustment made for the last one would
    // mislead on the next. (With "自动" active the suggested value applies.)
    function resetExposure() {
        if (!autoExposure.checked)
            preview.exposure = 0
    }
    function clear() {
        hudHidden = false
        order = []
        preview.source = ""
    }
    // The next asset in the remembered order that still exists, or 0.
    function neighbour(delta) {
        for (let index = position + delta; position >= 0 && index >= 0 && index < order.length; index += delta) {
            if (app.assetName(order[index]) !== "")
                return order[index]
        }
        return 0
    }
    function step(delta) {
        const next = neighbour(delta)
        if (next)
            showAsset(next)
    }

    readonly property string exposureText: (preview.exposure >= 0 ? "+" : "−")
        + Math.abs(preview.exposure).toFixed(2) + " EV"
    readonly property string zoomText: Math.round(preview.zoom * 100) + "%"
    readonly property string fovText: "FOV " + Math.round(preview.fieldOfView) + "°"

    // Only intentional adjustments interrupt clean mode, never loading,
    // moving the image or fitting it after a resize.
    function showAdjustment(exposure) {
        if (!hudHidden || preview.imageSize.width <= 0)
            return
        if (exposure)
            adjustment.show((autoExposure.checked ? "自动 " : "") + exposureText, "eye", Theme.night.accent)
        else
            adjustment.show(preview.panorama ? fovText : zoomText, preview.panorama ? "globe" : "zoomIn", Theme.night.accent)
    }

    Connections {
        target: app
        function onCurrentChanged() { root.revision++ }
    }
    Connections {
        target: app.assets
        function onCountChanged() { root.revision++ }
    }

    // A mouse click gives the controls here no keyboard focus (focusPolicy:
    // Qt.TabFocus), so the keys below keep reaching this page; otherwise Space
    // would press whichever button was clicked last. Tab still reaches them.
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape)
            root.closeRequested()
        else if (event.key === Qt.Key_Left)
            root.step(-1)
        else if (event.key === Qt.Key_Right)
            root.step(1)
        else if (event.key === Qt.Key_Space && preview.panoramaAvailable) {
            adjustment.hide()
            preview.panorama = !preview.panorama
        } else if (event.key === Qt.Key_F) {
            preview.resetView()
            root.showAdjustment(false)
        } else if (event.key === Qt.Key_1 && !preview.panorama) {
            preview.actualSize()
            root.showAdjustment(false)
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
            autoExposure.checked = false
            preview.exposure = Math.max(-10, Math.min(10, preview.exposure + (event.key === Qt.Key_Up ? 0.25 : -0.25)))
            root.showAdjustment(true)
        } else if (event.key === Qt.Key_A) {
            autoExposure.checked = !autoExposure.checked
            root.showAdjustment(true)
        } else if (event.key === Qt.Key_H)
            root.hudHidden = !root.hudHidden
        else
            return
        event.accepted = true
    }

    // Floating obsidian glass backdrop shared across preview HUD surfaces.
    component Plate: Rectangle {
        radius: 10
        color: Theme.night.overlay
        border.width: 1
        border.color: Theme.night.overlayBorder
        // Clicks on a panel must not reach the image underneath.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: event => event.accepted = true
        }
    }

    component HudDivider: Rectangle {
        implicitWidth: 1
        implicitHeight: 16
        color: Theme.night.overlayBorder
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.night.imageWell
    }

    PreviewItem {
        id: preview
        onWheelZoomed: root.showAdjustment(false)
        onSourceChanged: adjustment.hide()

        anchors.fill: parent

        Binding on exposure {
            when: autoExposure.checked
            value: preview.autoExposureValue
        }

        // The thumbnail stands in, dimmed, until the image itself is there: a
        // step to the next image answers at once instead of going black.
        Image {
            id: standIn
            objectName: "previewStandIn"
            anchors.fill: parent
            visible: preview.status === PreviewItem.Loading && !preview.panorama
            opacity: 0.45
            fillMode: Image.PreserveAspectFit
        }
        Rectangle {
            anchors.centerIn: parent
            width: stateColumn.width + 40
            height: stateColumn.height + 28
            radius: 10
            visible: standIn.visible && standIn.status === Image.Ready
            color: Theme.night.overlay
        }

        // Empty, loading and error states.
        Column {
            id: stateColumn
            anchors.centerIn: parent
            spacing: 12
            visible: preview.status !== PreviewItem.Ready

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: preview.status === PreviewItem.Error ? Theme.night.danger : Theme.night.textSecondary
                font.pixelSize: 15
                text: preview.status === PreviewItem.Error ? preview.errorString
                    : preview.status === PreviewItem.Loading ? "正在读取…"
                    : ""
            }
            HsProgressBar {
                night: true
                anchors.horizontalCenter: parent.horizontalCenter
                width: 260
                visible: preview.status === PreviewItem.Loading
                value: preview.progress
            }
        }
    }

    HsToast {
        id: adjustment
        objectName: "previewAdjustment"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        duration: 800
    }

    // Subtle restore pill shown in the top-right corner while HUD chrome is hidden.
    Plate {
        id: restoreHudPill
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 14
        z: 6
        radius: 16
        implicitHeight: 32
        implicitWidth: restoreRow.implicitWidth + 20
        opacity: root.hudHidden ? (restoreMouse.containsMouse ? 0.96 : 0.42) : 0
        visible: opacity > 0.01

        Behavior on opacity {
            NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
        }

        Row {
            id: restoreRow
            anchors.centerIn: parent
            spacing: 6
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "eye"
                size: 13
                color: restoreMouse.containsMouse ? Theme.night.accent : Theme.night.textBody
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "显示界面 (H)"
                color: Theme.night.textPrimary
                font.pixelSize: 12
            }
        }
        MouseArea {
            id: restoreMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.hudHidden = false
        }
    }

    // Top HUD: back, info pill, and grouped favourite + prev/next + clean-HUD cluster.
    RowLayout {
        id: topBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: root.hudHidden ? -20 : 14
        spacing: 10
        opacity: root.hudHidden ? 0 : 1
        enabled: !root.hudHidden

        Behavior on opacity {
            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
        }
        Behavior on anchors.topMargin {
            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
        }

        HsButton {
            night: true
            focusPolicy: Qt.TabFocus
            kind: "overlay"
            implicitHeight: 36
            iconName: "back"
            text: "图库"
            onClicked: root.closeRequested()
        }

        Plate {
            Layout.maximumWidth: root.width - 370
            implicitHeight: 36
            implicitWidth: facts.implicitWidth + 28

            RowLayout {
                id: facts
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 12

                Text {
                    Layout.fillWidth: true
                    text: root.title
                    color: Theme.night.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                }
                HudDivider {
                    visible: preview.imageDescription !== ""
                }
                Text {
                    visible: preview.imageDescription !== ""
                    text: preview.imageDescription
                    color: Theme.night.textBody
                    font.family: Theme.monoFamily
                    font.pixelSize: 12
                }
                HudDivider {
                    visible: root.position >= 0
                }
                Text {
                    visible: root.position >= 0
                    text: (root.position + 1) + " / " + root.order.length
                    color: Theme.night.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: 12
                }
            }
        }

        Item {
            Layout.fillWidth: true
        }

        // Unified floating action cluster for favourite, stepping, and hiding HUD chrome.
        Plate {
            implicitHeight: 36
            implicitWidth: navCluster.implicitWidth + 8

            RowLayout {
                id: navCluster
                anchors.centerIn: parent
                spacing: 2

                HsButton {
                    night: true
                    visible: root.assetId !== 0
                    focusPolicy: Qt.TabFocus
                    kind: "ghost"
                    implicitHeight: 28
                    implicitWidth: 34
                    iconName: "star"
                    iconFilled: root.favorite
                    iconColor: root.favorite ? Theme.night.sun : Theme.night.textBody
                    Accessible.name: root.favorite ? "取消收藏" : "收藏"
                    tip: root.favorite ? "取消收藏" : "收藏"
                    onClicked: app.setFavorite(root.assetId, !root.favorite)
                }
                HudDivider {
                    visible: root.assetId !== 0
                    Layout.leftMargin: 2
                    Layout.rightMargin: 2
                }
                HsButton {
                    night: true
                    visible: root.assetId !== 0
                    focusPolicy: Qt.TabFocus
                    kind: "ghost"
                    implicitHeight: 28
                    implicitWidth: 32
                    iconName: "back"
                    enabled: (root.revision, root.neighbour(-1) !== 0)
                    Accessible.name: "上一张"
                    tip: "上一张（←）"
                    onClicked: root.step(-1)
                }
                HsButton {
                    night: true
                    visible: root.assetId !== 0
                    focusPolicy: Qt.TabFocus
                    kind: "ghost"
                    implicitHeight: 28
                    implicitWidth: 32
                    iconName: "forward"
                    enabled: (root.revision, root.neighbour(1) !== 0)
                    Accessible.name: "下一张"
                    tip: "下一张（→）"
                    onClicked: root.step(1)
                }
                HudDivider {
                    visible: root.assetId !== 0
                    Layout.leftMargin: 2
                    Layout.rightMargin: 2
                }
                HsButton {
                    night: true
                    focusPolicy: Qt.TabFocus
                    kind: "ghost"
                    implicitHeight: 28
                    implicitWidth: 32
                    iconName: "eyeOff"
                    iconColor: Theme.night.textBody
                    Accessible.name: "隐藏界面浮层"
                    tip: "纯净模式：隐藏界面浮层（H）"
                    onClicked: root.hudHidden = true
                }
            }
        }
    }

    // Top left, under the bar: image state (still sharpening, GPU texture facts,
    // or a warning that only a reduced image could be shown).
    Plate {
        anchors.left: parent.left
        anchors.top: topBar.bottom
        anchors.leftMargin: 14
        anchors.topMargin: 8
        radius: 7
        // Clean mode hides progress and plain facts, never a warning.
        opacity: root.hudHidden && !preview.degraded && preview.status !== PreviewItem.Error ? 0 : 1
        // The plain texture facts are only for wide windows; progress and warnings always show.
        visible: stateText.text !== "" && (!preview.sharp || root.width > 1560) && opacity > 0.01
        implicitWidth: stateRow.implicitWidth + 20
        implicitHeight: 26

        Behavior on opacity {
            NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
        }

        RowLayout {
            id: stateRow
            anchors.centerIn: parent
            spacing: 7

            Item {
                implicitWidth: 12
                implicitHeight: 12
                readonly property color dotColor: preview.degraded ? Theme.night.warning : !preview.sharp ? Theme.night.accent : Theme.night.good
                readonly property bool pulsing: preview.status === PreviewItem.Ready && !preview.sharp && !preview.degraded

                Rectangle {
                    id: sharpHalo
                    anchors.centerIn: parent
                    width: 12
                    height: 12
                    radius: 6
                    color: parent.dotColor
                    opacity: parent.pulsing ? 0.35 : 0.2

                    SequentialAnimation {
                        running: sharpHalo.parent.pulsing
                        loops: Animation.Infinite
                        onRunningChanged: {
                            if (!running) {
                                sharpHalo.scale = 1.0
                                sharpHalo.opacity = 0.2
                            }
                        }
                        ParallelAnimation {
                            NumberAnimation {
                                target: sharpHalo
                                property: "scale"
                                from: 1.0
                                to: 1.55
                                duration: 750
                                easing.type: Easing.InOutSine
                            }
                            NumberAnimation {
                                target: sharpHalo
                                property: "opacity"
                                from: 0.42
                                to: 0.08
                                duration: 750
                                easing.type: Easing.InOutSine
                            }
                        }
                        ParallelAnimation {
                            NumberAnimation {
                                target: sharpHalo
                                property: "scale"
                                from: 1.55
                                to: 1.0
                                duration: 750
                                easing.type: Easing.InOutSine
                            }
                            NumberAnimation {
                                target: sharpHalo
                                property: "opacity"
                                from: 0.08
                                to: 0.42
                                duration: 750
                                easing.type: Easing.InOutSine
                            }
                        }
                    }
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 6
                    height: 6
                    radius: 3
                    color: parent.dotColor
                }
            }
            Text {
                id: stateText
                color: preview.degraded ? Theme.night.warning : Theme.night.textBody
                font.family: Theme.monoFamily
                font.pixelSize: 11
                text: preview.status !== PreviewItem.Ready ? ""
                    : preview.degraded ? preview.textureDescription
                    : !preview.sharp ? "正在载入高清图像 " + Math.round(preview.progress * 100) + "%"
                    : "显存 " + preview.textureDescription
            }
        }
    }

    // Bottom left: the light the image gives, as a mirror ball and a matte ball,
    // computed from the file's own pixels (see hdr::makeLightProbe).
    Item {
        id: lighting

        // The probe pictures were made at the automatic exposure.
        readonly property real gain: Math.pow(2, preview.exposure - preview.autoExposureValue)
        readonly property real yaw: preview.panorama ? preview.yaw * Math.PI / 180 : 0

        anchors.left: parent.left
        anchors.bottom: controls.top
        anchors.leftMargin: 18
        anchors.bottomMargin: 4
        width: probeRow.implicitWidth
        height: probeRow.implicitHeight
        opacity: root.hudHidden ? 0 : 1
        enabled: !root.hudHidden
        visible: preview.environmentProbe !== "" && preview.status === PreviewItem.Ready && opacity > 0.01

        Behavior on opacity {
            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
        }

        HoverHandler {
            id: probeHover
        }

        Image {
            id: environmentPicture
            smooth: false // sphere.frag reads single texels and blends them itself
            source: preview.environmentProbe
            visible: false
        }
        Image {
            id: irradiancePicture
            smooth: false // sphere.frag reads single texels and blends them itself
            source: preview.irradianceProbe
            visible: false
        }

        Row {
            id: probeRow
            spacing: 12

            Column {
                spacing: 4
                LightBall {
                    environment: environmentPicture
                    irradiance: irradiancePicture
                    gain: lighting.gain
                    yaw: lighting.yaw
                    mirror: 1
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: mirrorLabel.implicitWidth + 10
                    height: 18
                    radius: 5
                    color: Theme.night.scrim
                    opacity: probeHover.hovered ? 0.9 : 0
                    Behavior on opacity { NumberAnimation { duration: 150 } }
                    Text {
                        id: mirrorLabel
                        anchors.centerIn: parent
                        text: "镜面"
                        color: Theme.night.onImageBody
                        font.pixelSize: 11
                    }
                }
            }

            Column {
                spacing: 4
                LightBall {
                    environment: environmentPicture
                    irradiance: irradiancePicture
                    gain: lighting.gain
                    yaw: lighting.yaw
                    mirror: 0
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: matteLabel.implicitWidth + 10
                    height: 18
                    radius: 5
                    color: Theme.night.scrim
                    opacity: probeHover.hovered ? 0.9 : 0
                    Behavior on opacity { NumberAnimation { duration: 150 } }
                    Text {
                        id: matteLabel
                        anchors.centerIn: parent
                        text: "灰球"
                        color: Theme.night.onImageBody
                        font.pixelSize: 11
                    }
                }
            }
        }
    }

    // Bottom right: optical compass showing 360° heading and field of view.
    Plate {
        anchors.right: parent.right
        anchors.bottom: controls.top
        anchors.rightMargin: 18
        anchors.bottomMargin: 14
        radius: 12
        opacity: root.hudHidden ? 0 : 1
        enabled: !root.hudHidden
        visible: preview.panorama && preview.status === PreviewItem.Ready && opacity > 0.01
        implicitWidth: 82
        implicitHeight: 94

        Behavior on opacity {
            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
        }

        Column {
            anchors.centerIn: parent
            spacing: 5
            Compass {
                anchors.horizontalCenter: parent.horizontalCenter
                yaw: preview.yaw
                fieldOfView: preview.fieldOfView
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.fovText
                color: Theme.night.textBody
                font.family: Theme.monoFamily
                font.pixelSize: 11
            }
        }
    }

    // Floating keyboard shortcuts popover above the bottom-right help icon.
    Plate {
        id: shortcutCard
        opacity: helpHover.hovered && !root.hudHidden ? 1 : 0
        visible: opacity > 0.01
        anchors.right: controls.right
        anchors.bottom: controls.top
        anchors.bottomMargin: 10
        radius: 12
        implicitWidth: 244
        implicitHeight: shortcutCol.implicitHeight + 22
        z: 5

        Behavior on opacity {
            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
        }

        ColumnLayout {
            id: shortcutCol
            anchors.fill: parent
            anchors.margins: 12
            spacing: 6

            Text {
                text: "键盘快捷键"
                color: Theme.night.textPrimary
                font.pixelSize: 12
                font.weight: Font.DemiBold
                Layout.bottomMargin: 2
            }
            Repeater {
                model: [
                    { label: "平面 / 360° 切换", key: "Space" },
                    { label: "适应窗口 / 原始大小", key: "F / 1" },
                    { label: "微调曝光 / 自动曝光", key: "↑ ↓ / A" },
                    { label: "上一张 / 下一张", key: "← →" },
                    { label: "隐藏 / 显示界面", key: "H" },
                    { label: "返回图库", key: "Esc" }
                ]
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: modelData.label
                        color: Theme.night.textSecondary
                        font.pixelSize: 12
                    }
                    Text {
                        text: modelData.key
                        color: Theme.night.textPrimary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                }
            }
        }
    }

    // Bottom floating optical dock: view mode, light meter, auto EV, tone mapping, zoom.
    Plate {
        id: controls
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.hudHidden ? -26 : 16
        width: Math.min(1040, parent.width - 28)
        implicitHeight: 66
        radius: 14
        opacity: root.hudHidden ? 0 : 1
        enabled: !root.hudHidden

        Behavior on opacity {
            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
        }
        Behavior on anchors.bottomMargin {
            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            // Segmented Flat / 360° switch with a smooth sliding amber knob.
            Rectangle {
                implicitWidth: 128
                implicitHeight: 38
                radius: 9
                color: "#70000000"
                border.width: 1
                border.color: Theme.night.line

                Rectangle {
                    x: preview.panorama ? 65 : 3
                    y: 3
                    width: 60
                    height: 32
                    radius: Theme.radiusSmall
                    color: Theme.night.accent

                    Behavior on x {
                        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                    }
                }

                Row {
                    anchors.centerIn: parent
                    spacing: 2
                    Repeater {
                        model: [{ text: "平面", panorama: false }, { text: "360°", panorama: true }]
                        AbstractButton {
                            id: modeBtn
                            focusPolicy: Qt.TabFocus
                            required property var modelData
                            readonly property bool on: preview.panorama === modelData.panorama
                            width: 60
                            height: 32
                            enabled: !modelData.panorama || preview.panoramaAvailable
                            opacity: enabled ? 1 : 0.4
                            Accessible.name: modelData.text
                            onClicked: preview.panorama = modelData.panorama

                            background: Rectangle {
                                radius: Theme.radiusSmall
                                color: !modeBtn.on && modeBtn.hovered ? Theme.night.overlayControl : "transparent"
                                border.width: modeBtn.visualFocus ? 1 : 0
                                border.color: Theme.night.accent

                                Behavior on color {
                                    ColorAnimation { duration: 110 }
                                }
                            }
                            contentItem: Text {
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                text: modeBtn.modelData.text
                                color: modeBtn.on ? Theme.night.inkOnAccent
                                    : modeBtn.hovered ? Theme.night.textPrimary : Theme.night.textBody
                                font.weight: modeBtn.on ? Font.DemiBold : Font.Normal

                                Behavior on color {
                                    ColorAnimation { duration: 120 }
                                }
                            }
                            HoverHandler {
                                cursorShape: modeBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            }
                        }
                    }
                }
            }

            // Light-meter exposure column.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: "曝光"
                        color: Theme.night.textSecondary
                        font.pixelSize: 12
                    }
                    Text {
                        text: root.exposureText
                        color: Math.abs(preview.exposure) < 0.01 ? Theme.night.textPrimary : Theme.night.sun
                        font.family: Theme.monoFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: preview.status === PreviewItem.Ready && !autoExposure.checked
                        text: "自动建议 " + (preview.autoExposureValue >= 0 ? "+" : "−") + Math.abs(preview.autoExposureValue).toFixed(1) + " EV"
                        color: Theme.night.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                }
                ExposureRuler {
                    Layout.fillWidth: true
                    implicitHeight: 28
                    value: preview.exposure
                    onMoved: value => {
                        autoExposure.checked = false
                        preview.exposure = value
                    }
                }
            }

            // Unified pill toggle for automatic exposure (replaces raw checkbox).
            Button {
                id: autoExposure
                focusPolicy: Qt.TabFocus
                checkable: true
                // Remembered across restarts, like the tone mapping.
                checked: app.preference("autoExposure", "0") === "1"
                onCheckedChanged: app.setPreference("autoExposure", checked ? "1" : "0")
                implicitHeight: 36
                leftPadding: 11
                rightPadding: 12
                implicitWidth: autoRow.implicitWidth + leftPadding + rightPadding
                Accessible.name: "自动曝光"

                HsToolTip {
                    night: true
                    parent: autoExposure
                    visible: autoExposure.hovered
                    text: "自动曝光（A）"
                }

                contentItem: Item {
                    implicitWidth: autoRow.implicitWidth
                    implicitHeight: autoRow.implicitHeight
                    Row {
                        id: autoRow
                        anchors.centerIn: parent
                        spacing: 7
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 7
                            height: 7
                            radius: 4
                            color: autoExposure.checked ? Theme.night.accent : Theme.night.textSecondary
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "自动"
                            color: autoExposure.checked ? Theme.night.accentInk : Theme.night.textBody
                            font.weight: autoExposure.checked ? Font.DemiBold : Font.Normal
                        }
                    }
                }
                background: Rectangle {
                    radius: Theme.radius
                    color: autoExposure.checked ? Theme.night.accentSoft
                        : autoExposure.hovered ? Theme.night.overlayControlHover : Theme.night.overlayControl
                    border.width: 1
                    border.color: autoExposure.visualFocus ? Theme.night.accent
                        : autoExposure.checked ? Theme.night.accentLine : Theme.night.overlayBorder

                    Behavior on color {
                        ColorAnimation { duration: 110 }
                    }
                }
            }

            HudDivider {
                implicitHeight: 24
            }

            HsComboBox {
                night: true
                focusPolicy: Qt.TabFocus
                overlay: true
                Layout.preferredWidth: 116
                implicitHeight: 36
                model: ["Reinhard", "线性截断"]
                currentIndex: preview.toneMapping
                onActivated: index => {
                    preview.toneMapping = index
                    app.setPreference("toneMapping", String(index))
                }
                Component.onCompleted: preview.toneMapping = Number(app.preference("toneMapping", "0"))
            }
            HsButton {
                night: true
                focusPolicy: Qt.TabFocus
                kind: "overlayCtrl"
                implicitHeight: 36
                text: preview.panorama ? "重置视角" : "适应窗口"
                onClicked: preview.resetView()
            }
            HsButton {
                night: true
                focusPolicy: Qt.TabFocus
                kind: "overlayCtrl"
                implicitHeight: 36
                visible: !preview.panorama
                font.family: Theme.monoFamily
                font.pixelSize: 12
                text: preview.status === PreviewItem.Ready ? root.zoomText : "100%"
                tip: "点一下按原始大小显示（1）"
                onClicked: preview.actualSize()
            }

            // Circular help icon button; hovering reveals the shortcutCard popover.
            Rectangle {
                implicitWidth: 32
                implicitHeight: 32
                radius: 16
                color: helpHover.hovered ? Theme.night.overlayControlHover : Theme.night.overlayControl
                border.width: 1
                border.color: helpHover.hovered ? Theme.night.borderStrong : Theme.night.overlayBorder

                Behavior on color {
                    ColorAnimation { duration: 110 }
                }

                Icon {
                    anchors.centerIn: parent
                    name: "help"
                    size: 15
                    color: helpHover.hovered ? Theme.night.textPrimary : Theme.night.textSecondary
                }
                HoverHandler {
                    id: helpHover
                }
            }
        }
    }
}
