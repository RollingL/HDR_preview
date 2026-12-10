import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import HDRShelf

// Stage 2 prototype: a single-image preview window used to prove the new
// loading and rendering pipeline. The library UI is built around it later.
ApplicationWindow {
    id: window

    property url initialSource

    readonly property color surface: "#1b1b1d"
    readonly property color line: "#2c2c30"
    readonly property color textPrimary: "#e8e8ea"
    readonly property color textSecondary: "#9a9aa2"
    readonly property color accent: "#4c9bff"

    function fileName(url) {
        const text = decodeURIComponent(url.toString())
        return text.substring(text.lastIndexOf("/") + 1)
    }

    width: 1280
    height: 800
    minimumWidth: 720
    minimumHeight: 420
    visible: true
    color: "#131313"
    title: preview.source.toString() !== "" ? fileName(preview.source) + " — HDR Shelf" : "HDR Shelf"

    palette.window: surface
    palette.windowText: textPrimary
    palette.base: "#232326"
    palette.text: textPrimary
    palette.button: "#2a2a2e"
    palette.buttonText: textPrimary
    palette.highlight: accent
    palette.highlightedText: "#ffffff"
    palette.mid: line
    palette.dark: textSecondary

    FileDialog {
        id: openDialog
        title: "打开 HDR / EXR"
        nameFilters: ["HDR 图像 (*.hdr *.exr)"]
        onAccepted: preview.source = selectedFile
    }

    DropArea {
        anchors.fill: parent
        onDropped: drop => {
            if (drop.hasUrls)
                preview.source = drop.urls[0]
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PreviewItem {
            id: preview

            Layout.fillWidth: true
            Layout.fillHeight: true
            source: window.initialSource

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
                    color: preview.status === PreviewItem.Error ? "#ff7b72" : window.textSecondary
                    font.pixelSize: 15
                    text: preview.status === PreviewItem.Error ? preview.errorString
                        : preview.status === PreviewItem.Loading ? "正在读取…"
                        : "把 HDR 或 EXR 文件拖到这里，或点击“打开”"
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
                    color: window.textPrimary
                    text: "正在载入高清图像 " + Math.round(preview.progress * 100) + "%"
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: window.line
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 56
            color: window.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 12

                Button {
                    text: "打开…"
                    onClicked: openDialog.open()
                }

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
                    color: window.textSecondary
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

                Item {
                    Layout.fillWidth: true
                }

                Label {
                    color: window.textSecondary
                    elide: Text.ElideLeft
                    Layout.maximumWidth: 420
                    text: {
                        if (preview.imageDescription === "")
                            return ""
                        let parts = [preview.imageDescription]
                        if (preview.sharp)
                            parts.push("显存 " + preview.textureDescription, preview.loadMilliseconds + " ms")
                        return parts.join("  ·  ")
                    }
                }
            }
        }
    }
}
