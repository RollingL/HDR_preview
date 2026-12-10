import QtQuick
import QtQuick.Controls.Basic

// Asks for a short name (new collection, rename).
HsDialog {
    id: root

    property alias text: field.text
    signal submitted(string name)

    width: 360
    acceptEnabled: field.text.trim() !== ""
    onAboutToShow: {
        field.selectAll()
        field.forceActiveFocus()
    }
    onAccepted: root.submitted(field.text.trim())

    HsTextField {
        id: field
        width: parent.width
        placeholderText: "名称"
        onAccepted: {
            if (root.acceptEnabled)
                root.accept()
        }
    }
}
