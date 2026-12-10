import QtQuick

// A mirror or matte ball lit by a panorama (see sphere.frag).
ShaderEffect {
    id: root

    // The panorama: an Image with `mipmap: true`.
    property var source
    property real gain: 1
    property real yaw: 0
    property real mirror: 1

    implicitWidth: 84
    implicitHeight: 84
    fragmentShader: "qrc:/shaders/sphere.frag.qsb"
}
