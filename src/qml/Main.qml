import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import HDRShelf

// The application window: the library, with the preview layered on top of it
// while an image is open.
ApplicationWindow {
    id: window

    // A file passed on the command line or dropped on the window.
    property url initialSource

    function openAsset(assetId) {
        previewPage.showAsset(assetId)
        pages.currentIndex = 1
        previewPage.forceActiveFocus()
    }
    function openFile(url) {
        previewPage.showFile(url)
        pages.currentIndex = 1
        previewPage.forceActiveFocus()
    }
    // For --screenshot --show <what>: opens a menu or dialog so it can be reviewed.
    function showForReview(what) {
        libraryPage.showForReview(what)
    }
    function closePreview() {
        pages.currentIndex = 0
        previewPage.clear() // frees the image's memory
        libraryPage.forceActiveFocus()
    }

    width: 1440
    height: 860
    minimumWidth: 960
    minimumHeight: 540
    visible: true
    color: Theme.window
    title: pages.currentIndex === 1 ? previewPage.title + " — HDR Shelf" : "HDR Shelf"

    // Stock controls (menus, dialogs, tooltips) take their colours from here.
    palette.window: Theme.panel
    palette.windowText: Theme.textPrimary
    palette.base: Theme.field
    palette.alternateBase: Theme.raised
    palette.text: Theme.textPrimary
    palette.placeholderText: Theme.textSecondary
    palette.button: Theme.field
    palette.buttonText: Theme.textBody
    palette.light: Theme.raised
    palette.midlight: Theme.hover
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.inkOnAccent
    palette.mid: Theme.fieldLine
    palette.dark: Theme.textSecondary
    palette.toolTipBase: Theme.raised
    palette.toolTipText: Theme.textPrimary

    Component.onCompleted: {
        if (initialSource.toString() !== "")
            openFile(initialSource)
    }

    DropArea {
        anchors.fill: parent
        onDropped: drop => {
            if (drop.hasUrls)
                window.openFile(drop.urls[0])
        }
    }

    StackLayout {
        id: pages
        anchors.fill: parent

        LibraryPage {
            id: libraryPage
            focus: true
            onOpenRequested: assetId => window.openAsset(assetId)
        }
        PreviewPage {
            id: previewPage
            onCloseRequested: window.closePreview()
        }
    }
}
