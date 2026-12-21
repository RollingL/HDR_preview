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
        clearPreviewTimer.stop()
        // Coming from the library the controls always show, also when the
        // last preview was left in clean mode a moment ago.
        previewPage.hudHidden = false
        previewPage.openAsset(assetId)
        pages.currentIndex = 1
        previewPage.forceActiveFocus()
    }
    function openFile(url) {
        clearPreviewTimer.stop()
        previewPage.hudHidden = false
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
        // Let the fade-out show the current image before releasing its GPU memory.
        clearPreviewTimer.restart()
        libraryPage.forceActiveFocus()
        libraryPage.resumed(previewPage.assetId)
    }

    Timer {
        id: clearPreviewTimer
        interval: 170
        onTriggered: {
            if (pages.currentIndex === 0)
                previewPage.clear()
        }
    }

    // Set once the user chose to quit although a note could not be saved.
    property bool closeAnyway: false
    // Set by main.cpp while the whole application is asked to quit (restart,
    // signing out of Windows): then the window must not hold it up.
    property bool quitting: false
    onClosing: close => {
        const userClosed = !quitting
        quitting = false
        // The window's close button sits where a "leave this picture" button
        // would be, so from the preview it goes back to the library; closing
        // the library is what quits.
        if (userClosed && pages.currentIndex === 1) {
            close.accepted = false
            closePreview()
            return
        }
        libraryPage.savePending()
        if (!closeAnyway && !libraryPage.saveNotes()) {
            close.accepted = false
            unsavedOnClose.open()
        }
    }

    HsMessage {
        id: unsavedOnClose
        objectName: "unsavedOnClose"
        title: "备注还没保存上"
        text: "有备注还没能保存到图库。"
        informativeText: "可能是图库数据暂时被别的程序占用。可以先回去，过一会儿再关；现在退出的话，这些还没保存的备注会丢失。"
        acceptText: "仍然退出"
        rejectText: "回去"
        danger: true
        onAccepted: {
            window.closeAnyway = true
            window.close()
        }
    }

    width: 1440
    height: 860
    // Sidebar 236 + the grid's minimum 500 + detail panel 300 + two dividers.
    minimumWidth: 1040
    minimumHeight: 540
    visible: true
    color: Theme.canvas
    title: pages.currentIndex === 1 ? previewPage.title + " — HDR Shelf" : "HDR Shelf"

    // Stock controls (menus, dialogs, tooltips) take their colours from here.
    palette.window: Theme.panelAlt
    palette.windowText: Theme.textPrimary
    palette.base: Theme.fieldDeep
    palette.alternateBase: Theme.raised
    palette.text: Theme.textPrimary
    palette.placeholderText: Theme.textSecondary
    palette.button: Theme.field
    palette.buttonText: Theme.textBody
    palette.light: Theme.raised
    palette.midlight: Theme.hover
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.inkOnAccent
    palette.mid: Theme.borderStrong
    palette.dark: Theme.textSecondary
    palette.toolTipBase: Theme.raised
    palette.toolTipText: Theme.textPrimary

    // Read by main.cpp to keep the native Windows title bar in step.
    readonly property bool darkTheme: Theme.dark
    readonly property color captionColor: Theme.panel

    Component.onCompleted: {
        const mode = app.preference("theme", "dark")
        Theme.mode = mode === "light" || mode === "system" ? mode : "dark"
        if (initialSource.toString() !== "")
            openFile(initialSource)
    }

    DropArea {
        anchors.fill: parent
        // Dropping a folder adds it to the library; dropping an image opens it.
        // Assets dragged out of this very window are not taken back in.
        onDropped: drop => {
            if (!drop.hasUrls || files.dragging)
                return
            let opened = false
            for (const url of drop.urls) {
                if (app.isFolder(url))
                    app.addFolder(url)
                else if (!opened && app.isImage(url)) {
                    opened = true
                    window.openFile(url)
                }
            }
        }
    }

    // Both pages stay instantiated so C++ screenshot hooks always find PreviewItem
    // and switching between library and full-screen preview cross-fades cleanly.
    Item {
        id: pages
        anchors.fill: parent
        property int currentIndex: 0

        LibraryPage {
            id: libraryPage
            objectName: "libraryPage"
            anchors.fill: parent
            focus: true
            visible: pages.currentIndex === 0 || previewPage.opacity < 1
            enabled: pages.currentIndex === 0
            onOpenRequested: assetId => window.openAsset(assetId)
            // A dialog that stepped aside for the preview has closed; closing can
            // give the keyboard back to the library, and the preview needs it.
            onDialogClosed: {
                if (pages.currentIndex === 1)
                    previewPage.forceActiveFocus()
            }
        }
        PreviewPage {
            id: previewPage
            objectName: "previewPage"
            anchors.fill: parent
            z: 1
            opacity: pages.currentIndex === 1 ? 1 : 0
            visible: pages.currentIndex === 1 || opacity > 0
            enabled: pages.currentIndex === 1
            onCloseRequested: window.closePreview()

            Behavior on opacity {
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
        }
    }
}
