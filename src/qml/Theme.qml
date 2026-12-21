pragma Singleton
import QtQuick

// Colours, radii and typography shared across HDR Shelf. The colours are in
// ColorSet.qml; each has a dark value ("Obsidian Amber": neutral near-black
// tiers that keep colour perception neutral for HDRI review) and a light one
// (white content area, pale grey panels, a deeper amber legible on white).
ColorSet {
    // "dark", "light" or "system" (follow the operating system). Main.qml
    // loads the remembered choice before the first frame and saves changes.
    property string mode: "dark"
    dark: mode === "dark" || (mode !== "light" && Qt.styleHints.colorScheme !== Qt.ColorScheme.Light)
    // Native parts (file dialogs, the title bar) take their look from Qt's own
    // colour scheme; "Unknown" hands that back to the operating system, which
    // is also what makes Qt report the system's choice above.
    onModeChanged: Qt.styleHints.colorScheme = mode === "light" ? Qt.ColorScheme.Light
        : mode === "system" ? Qt.ColorScheme.Unknown : Qt.ColorScheme.Dark

    // The dark colours whatever the mode. A control that can sit on the
    // preview page takes a `night` flag and picks its palette as
    // `night ? Theme.night : Theme`.
    readonly property ColorSet night: ColorSet {}

    // --- Geometry & typography ---
    readonly property int radius: 8
    readonly property int radiusSmall: 6
    readonly property int radiusLarge: 12
    readonly property int controlHeight: 30
    readonly property string monoFamily: Qt.platform.os === "osx" ? "Menlo" : "Consolas"

    // Marker colours for collections, picked by id.
    readonly property var swatches: ["#f08a4b", "#4da6ff", "#3fc56b", "#b07cf0", "#e6c35c", "#3cc4c0"]
    function swatch(id) {
        return swatches[Math.abs(id) % swatches.length]
    }
}
