import QtQuick
import QtQuick.Controls.Basic

// Asks for a short name (new collection, rename).
Dialog {
    id: root

    property alias text: field.text
    signal submitted(string name)

    anchors.centerIn: Overlay.overlay
    modal: true
    width: 360
    standardButtons: Dialog.Ok | Dialog.Cancel
    onAboutToShow: {
        field.selectAll()
        field.forceActiveFocus()
    }
    onAccepted: {
        if (field.text.trim() !== "")
            root.submitted(field.text.trim())
    }

    HsTextField {
        id: field
        width: parent.width
        placeholderText: "名称"
        onAccepted: root.accept()
    }
}
