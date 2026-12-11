import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import HDRShelf

// Full-window preview of one image: flat or 360°, with exposure controls.
// Opened from the library; Esc returns, the arrow keys step through the list.
FocusScope {
    id: root

    // 0 when a file was opened directly instead of from the library.
    property var assetId: 0
    property string title
    // Bumped whenever the list or the asset's data may have changed.
    property int revision: 0
    readonly property int row: (revision, assetId !== 0 ? app.assets.rowOf(assetId) : -1)
    readonly property bool favorite: (revision, assetId !== 0 && app.current.id === assetId && app.current.favorite)
    signal closeRequested()

    function showAsset(id) {
        assetId = id
        title = app.assetName(id)
        resetExposure()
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
        preview.source = url
    }
    // Every image starts at 0 EV: an adjustment made for the last one would
    // mislead on the next. (With "自动" ticked the suggested value applies.)
    function resetExposure() {
        if (!autoExposure.checked)
            preview.exposure = 0
    }
    function clear() {
        preview.source = ""
    }
    function step(delta) {
        const next = app.assets.idAt(row + delta)
        if (next)
            showAsset(next)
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
        else if (event.key === Qt.Key_Space && preview.panoramaAvailable)
            preview.panorama = !preview.panorama
        else if (event.key === Qt.Key_F)
            preview.resetView()
        else if (event.key === Qt.Key_1 && !preview.panorama)
            preview.actualSize()
        else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
            autoExposure.checked = false
            preview.exposure = Math.max(-10, Math.min(10, preview.exposure + (event.key === Qt.Key_Up ? 0.25 : -0.25)))
        } else if (event.key === Qt.Key_A)
            autoExposure.checked = !autoExposure.checked
        else
            return
        event.accepted = true
    }

    // Panels float over the image; this is their shared backdrop.
    component Plate: Rectangle {
        radius: 8
        color: Theme.overlay
        // Clicks on a panel must not reach the image underneath.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: event => event.accepted = true
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.imageWell
    }

    PreviewItem {
        id: preview

        anchors.fill: parent

        Binding on exposure {
            when: autoExposure.checked
            value: preview.autoExposureValue
        }

        // Empty, loading and error states.
        Column {
            anchors.centerIn: parent
            spacing: 12
            visible: preview.status !== PreviewItem.Ready

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: preview.status === PreviewItem.Error ? Theme.danger : Theme.textSecondary
                font.pixelSize: 15
                text: preview.status === PreviewItem.Error ? preview.errorString
                    : preview.status === PreviewItem.Loading ? "正在读取…"
                    : ""
            }
            HsProgressBar {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 260
                visible: preview.status === PreviewItem.Loading
                value: preview.progress
            }
        }
    }

    // Top: back, what is open, favourite, previous / next.
    RowLayout {
        id: topBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 14
        spacing: 10

        HsButton {
            focusPolicy: Qt.TabFocus
            kind: "overlay"
            implicitHeight: 36
            iconName: "back"
            text: "图库"
            onClicked: root.closeRequested()
        }
        Plate {
            Layout.maximumWidth: root.width - 330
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
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                }
                Text {
                    visible: preview.imageDescription !== ""
                    text: preview.imageDescription.split(" · ").join("　")
                    color: Theme.textBody
                    font.pixelSize: 12
                }
                Text {
                    visible: root.row >= 0
                    text: "第 " + (root.row + 1) + " 张，共 " + app.assets.count + " 张"
                    color: Theme.textBody
                    font.pixelSize: 12
                }
            }
        }
        Item {
            Layout.fillWidth: true
        }
        HsButton {
            focusPolicy: Qt.TabFocus
            visible: root.assetId !== 0
            kind: "overlay"
            implicitHeight: 36
            implicitWidth: 44
            iconName: "star"
            iconFilled: root.favorite
            iconColor: root.favorite ? Theme.sun : Theme.textBody
            Accessible.name: root.favorite ? "取消收藏" : "收藏"
            ToolTip.visible: hovered
            ToolTip.text: root.favorite ? "取消收藏" : "收藏"
            onClicked: app.setFavorite(root.assetId, !root.favorite)
        }
        HsButton {
            focusPolicy: Qt.TabFocus
            visible: root.assetId !== 0
            kind: "overlay"
            implicitHeight: 36
            implicitWidth: 44
            iconName: "back"
            enabled: root.row > 0
            Accessible.name: "上一张"
            ToolTip.visible: hovered
            ToolTip.text: "上一张（←）"
            onClicked: root.step(-1)
        }
        HsButton {
            focusPolicy: Qt.TabFocus
            visible: root.assetId !== 0
            kind: "overlay"
            implicitHeight: 36
            implicitWidth: 44
            iconName: "forward"
            enabled: root.row >= 0 && root.row < app.assets.count - 1
            Accessible.name: "下一张"
            ToolTip.visible: hovered
            ToolTip.text: "下一张（→）"
            onClicked: root.step(1)
        }
    }

    // Bottom left: the light the image gives, as a mirror ball and a matte ball,
    // computed from the file's own pixels (see hdr::makeLightProbe).
    Row {
        id: lighting

        // The probe pictures were made at the automatic exposure.
        readonly property real gain: Math.pow(2, preview.exposure - preview.autoExposureValue)
        readonly property real yaw: preview.panorama ? preview.yaw * Math.PI / 180 : 0

        anchors.left: parent.left
        anchors.bottom: controls.top
        anchors.leftMargin: 18
        anchors.bottomMargin: 14
        spacing: 12
        visible: preview.environmentProbe !== "" && preview.status === PreviewItem.Ready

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
        LightBall {
            environment: environmentPicture
            irradiance: irradiancePicture
            gain: lighting.gain
            yaw: lighting.yaw
            mirror: 1
        }
        LightBall {
            environment: environmentPicture
            irradiance: irradiancePicture
            gain: lighting.gain
            yaw: lighting.yaw
            mirror: 0
        }
    }

    // Bottom right, clear of the buttons in the top bar: which way a 360° view is looking.
    Plate {
        anchors.right: parent.right
        anchors.bottom: controls.top
        anchors.rightMargin: 18
        anchors.bottomMargin: 14
        visible: preview.panorama && preview.status === PreviewItem.Ready
        implicitWidth: 76
        implicitHeight: 92

        Column {
            anchors.centerIn: parent
            spacing: 5
            Compass {
                yaw: preview.yaw
                fieldOfView: preview.fieldOfView
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "视角 " + Math.round(preview.fieldOfView) + "°"
                color: Theme.textBody
                font.pixelSize: 11
            }
        }
    }

    // Top left, under the bar: image state (still sharpening, what is on the
    // graphics card, or a warning that only a reduced image could be shown).
    Plate {
        anchors.left: parent.left
        anchors.top: topBar.bottom
        anchors.leftMargin: 14
        anchors.topMargin: 10
        // The plain texture facts are only for wide windows; progress and warnings always show.
        visible: stateText.text !== "" && (!preview.sharp || root.width > 1560)
        implicitWidth: stateText.implicitWidth + 20
        implicitHeight: 28

        Text {
            id: stateText
            anchors.centerIn: parent
            color: preview.degraded ? Theme.warning : Theme.textBody
            font.pixelSize: 12
            text: preview.status !== PreviewItem.Ready ? ""
                : preview.degraded ? preview.textureDescription
                : !preview.sharp ? "正在载入高清图像 " + Math.round(preview.progress * 100) + "%"
                : "显存 " + preview.textureDescription.split(" · ").join("　")
        }
    }

    // Bottom: view mode, exposure, tone mapping, view reset.
    Plate {
        id: controls
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        width: Math.min(1040, parent.width - 28)
        implicitHeight: 64
        radius: 12

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 14

            Rectangle {
                implicitWidth: 130
                implicitHeight: 40
                radius: 8
                color: Theme.imageWell

                Row {
                    anchors.centerIn: parent
                    spacing: 0
                    Repeater {
                        model: [{ text: "平面", panorama: false }, { text: "360°", panorama: true }]
                        HsButton {
                            focusPolicy: Qt.TabFocus
                            required property var modelData
                            readonly property bool on: preview.panorama === modelData.panorama
                            width: 62
                            implicitHeight: 34
                            kind: on ? "primary" : "ghost"
                            text: modelData.text
                            enabled: !modelData.panorama || preview.panoramaAvailable
                            onClicked: preview.panorama = modelData.panorama
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: "曝光"
                        color: Theme.textBody
                        font.pixelSize: 12
                    }
                    Text {
                        text: (preview.exposure >= 0 ? "+" : "−") + Math.abs(preview.exposure).toFixed(2) + " EV"
                        color: Theme.sun
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: preview.status === PreviewItem.Ready && !autoExposure.checked
                        text: "自动建议 " + (preview.autoExposureValue >= 0 ? "+" : "−") + Math.abs(preview.autoExposureValue).toFixed(1) + " EV"
                        color: Theme.textSecondary
                        font.pixelSize: 12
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

            CheckBox {
                focusPolicy: Qt.TabFocus
                id: autoExposure
                text: "自动"
                // Remembered across restarts, like the tone mapping.
                checked: app.preference("autoExposure", "0") === "1"
                onCheckedChanged: app.setPreference("autoExposure", checked ? "1" : "0")
                spacing: 7
                indicator: Rectangle {
                    x: autoExposure.leftPadding
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16
                    height: 16
                    radius: 4
                    color: autoExposure.checked ? Theme.accent : Theme.field
                    border.width: autoExposure.checked ? 0 : 1
                    border.color: "#6e6e6e"
                    Text {
                        anchors.centerIn: parent
                        visible: autoExposure.checked
                        text: "✓"
                        color: Theme.inkOnAccent
                        font.pixelSize: 12
                        font.weight: Font.Bold
                    }
                }
                contentItem: Text {
                    leftPadding: autoExposure.indicator.width + autoExposure.spacing
                    text: autoExposure.text
                    color: Theme.textBody
                    verticalAlignment: Text.AlignVCenter
                }
            }
            HsComboBox {
                focusPolicy: Qt.TabFocus
                Layout.preferredWidth: 118
                implicitHeight: 40
                model: ["Reinhard", "线性截断"]
                currentIndex: preview.toneMapping
                onActivated: index => {
                    preview.toneMapping = index
                    app.setPreference("toneMapping", String(index))
                }
                Component.onCompleted: preview.toneMapping = Number(app.preference("toneMapping", "0"))
            }
            HsButton {
                focusPolicy: Qt.TabFocus
                implicitHeight: 40
                text: preview.panorama ? "重置视角" : "适应窗口"
                onClicked: preview.resetView()
            }
            HsButton {
                focusPolicy: Qt.TabFocus
                implicitHeight: 40
                visible: !preview.panorama
                text: preview.status === PreviewItem.Ready ? Math.round(preview.zoom * 100) + "%" : "100%"
                ToolTip.visible: hovered
                ToolTip.text: "点一下按原始大小显示（1）"
                onClicked: preview.actualSize()
            }
            Text {
                text: "?"
                color: Theme.textSecondary
                font.pixelSize: 15
                HoverHandler {
                    id: helpHover
                }
                ToolTip.visible: helpHover.hovered
                ToolTip.text: "空格：平面 / 360°　F：适应窗口　1：原始大小\n↑ ↓：调曝光　A：自动曝光\n← →：上一张 / 下一张　Esc：返回图库"
            }
        }
    }
}
