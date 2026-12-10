import QtQuick

// A mirror or matte ball lit by a panorama (see sphere.frag). `environment`
// and `irradiance` are Images showing PreviewItem's two probe pictures.
ShaderEffect {
    id: root

    property var environment
    property var irradiance
    property real gain: 1
    property real yaw: 0
    property real mirror: 1

    implicitWidth: 84
    implicitHeight: 84
    fragmentShader: "qrc:/shaders/sphere.frag.qsb"
}
