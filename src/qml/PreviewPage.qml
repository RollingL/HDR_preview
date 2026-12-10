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
        preview.source = url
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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top bar: back to the library, file name, previous / next.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 44
            color: Theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 12
                spacing: 8

                Button {
                    text: "← 返回图库"
                    onClicked: root.closeRequested()
                }
                Label {
                    Layout.fillWidth: true
                    text: root.title
                    elide: Text.ElideMiddle
                    font.pixelSize: 15
                }
                Button {
                    visible: root.assetId !== 0
                    text: root.favorite ? "★ 已收藏" : "☆ 收藏"
                    onClicked: app.setFavorite(root.assetId, !root.favorite)
                }
                Button {
                    visible: root.assetId !== 0
                    text: "上一张"
                    enabled: root.row > 0
                    onClicked: root.step(-1)
                }
                Button {
                    visible: root.assetId !== 0
                    text: "下一张"
                    enabled: root.row >= 0 && root.row < app.assets.count - 1
                    onClicked: root.step(1)
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }

        PreviewItem {
            id: preview

            Layout.fillWidth: true
            Layout.fillHeight: true

            Binding on exposure {
                when: autoExposure.checked
                value: preview.autoExposureValue
            }

            // Empty, loading and error states.
            Column {
                anchors.centerIn: parent
                spacing: 12
                visible: preview.status !== PreviewItem.Ready

                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: preview.status === PreviewItem.Error ? Theme.danger : Theme.textSecondary
                    font.pixelSize: 15
                    text: preview.status === PreviewItem.Error ? preview.errorString
                        : preview.status === PreviewItem.Loading ? "正在读取…"
                        : ""
                }
                ProgressBar {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 260
                    visible: preview.status === PreviewItem.Loading
                    value: preview.progress
                }
            }

            // Shown while the proxy is on screen and the sharp image is uploading.
            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 12
                radius: 6
                color: "#b0000000"
                visible: preview.status === PreviewItem.Ready && !preview.sharp
                implicitWidth: sharpening.implicitWidth + 20
                implicitHeight: sharpening.implicitHeight + 10

                Label {
                    id: sharpening
                    anchors.centerIn: parent
                    color: Theme.textPrimary
                    text: "正在载入高清图像 " + Math.round(preview.progress * 100) + "%"
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 56
            color: Theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 12

                Row {
                    spacing: 0
                    Button {
                        text: "二维"
                        checkable: true
                        autoExclusive: true
                        checked: !preview.panorama
                        onClicked: preview.panorama = false
                    }
                    Button {
                        text: "360°"
                        checkable: true
                        autoExclusive: true
                        enabled: preview.panoramaAvailable
                        checked: preview.panorama
                        onClicked: preview.panorama = true
                    }
                }

                Label {
                    text: "曝光"
                    color: Theme.textSecondary
                }
                Slider {
                    id: exposureSlider
                    Layout.preferredWidth: 200
                    from: -10
                    to: 10
                    stepSize: 0.05
                    value: preview.exposure
                    onMoved: {
                        autoExposure.checked = false
                        preview.exposure = value
                    }
                }
                Label {
                    Layout.preferredWidth: 64
                    text: (preview.exposure >= 0 ? "+" : "") + preview.exposure.toFixed(2) + " EV"
                }
                CheckBox {
                    id: autoExposure
                    text: "自动"
                }

                ComboBox {
                    Layout.preferredWidth: 130
                    model: ["Reinhard", "线性截断"]
                    currentIndex: preview.toneMapping
                    onActivated: index => preview.toneMapping = index
                }

                Button {
                    text: preview.panorama ? "重置视角" : "适应窗口"
                    onClicked: preview.resetView()
                }
                Button {
                    text: "100%"
                    visible: !preview.panorama
                    onClicked: preview.actualSize()
                }
                Label {
                    visible: !preview.panorama && preview.status === PreviewItem.Ready
                    color: Theme.textSecondary
                    text: "缩放 " + Math.round(preview.zoom * 100) + "%"
                }
                Label {
                    text: "?"
                    color: Theme.textSecondary
                    font.pixelSize: 15
                    HoverHandler {
                        id: helpHover
                    }
                    ToolTip.visible: helpHover.hovered
                    ToolTip.text: "空格：二维 / 360°　F：适应窗口　1：100%\n↑ ↓：调曝光　A：自动曝光\n← →：上一张 / 下一张　Esc：返回图库"
                }

                Item {
                    Layout.fillWidth: true
                }

                Label {
                    color: Theme.textSecondary
                    elide: Text.ElideLeft
                    Layout.maximumWidth: 420
                    text: {
                        if (preview.imageDescription === "")
                            return ""
                        let parts = [preview.imageDescription]
                        if (preview.sharp)
                            parts.push("显存 " + preview.textureDescription)
                        return parts.join("  ·  ")
                    }
                }
            }
        }
    }
}
