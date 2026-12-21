pragma Singleton
import QtQuick

// Colours, radii and typography shared across HDR Shelf.
// Every colour has a dark value ("Obsidian Amber": neutral near-black tiers
// that keep colour perception neutral for HDRI review) and a light one (white
// content area, pale grey panels, a deeper amber that stays legible on white).
QtObject {
    // "dark", "light" or "system" (follow the operating system). Main.qml
    // loads the remembered choice before the first frame and saves changes.
    property string mode: "dark"
    readonly property bool dark: mode === "dark"
        || (mode !== "light" && Qt.styleHints.colorScheme !== Qt.ColorScheme.Light)
    // Native parts (file dialogs, the title bar) take their look from Qt's own
    // colour scheme; "Unknown" hands that back to the operating system, which
    // is also what makes Qt report the system's choice above.
    onModeChanged: Qt.styleHints.colorScheme = mode === "light" ? Qt.ColorScheme.Light
        : mode === "system" ? Qt.ColorScheme.Unknown : Qt.ColorScheme.Dark

    // A neutral veil for hairlines and hover washes drawn straight onto a
    // themed surface: white over dark surfaces, black over light ones.
    function veil(alpha) {
        return dark ? Qt.rgba(1, 1, 1, alpha) : Qt.rgba(0, 0, 0, alpha)
    }

    // --- Surfaces ---
    // Behind a previewed image: stays near black in both themes so that the
    // surround never competes with the picture being judged.
    readonly property color imageWell: "#090a0c"
    readonly property color thumbWell: dark ? "#090a0c" : "#e3e5ea" // thumbnail not loaded yet
    readonly property color canvas: dark ? "#0c0d0f" : "#ffffff" // L0: gallery grid & list backdrop
    readonly property color window: dark ? "#0c0d0f" : "#ffffff"
    readonly property color panel: dark ? "#131417" : "#f3f4f6" // L1: sidebar, toolbar, detail, status bar
    readonly property color panelAlt: dark ? "#17191d" : "#fafafb" // L1.5: dialog content surface
    readonly property color field: dark ? "#1b1d22" : "#e8eaee" // L2: buttons, combos, stat cards
    readonly property color fieldDeep: dark ? "#0e0f12" : "#ffffff" // recessed text fields & wells
    readonly property color raised: dark ? "#22252c" : "#ffffff" // L2.5: hovered buttons, menus, popups
    readonly property color hover: dark ? "#1a1c22" : "#e4e6eb"
    readonly property color pressed: dark ? "#2a2d35" : "#d5d8df"

    // Exact opaque blends over `canvas` for list rows so thumbnail corner masks
    // match row backgrounds without alpha seams.
    readonly property color listHover: dark ? "#15171c" : "#f1f2f5"
    readonly property color listSelected: dark ? "#272017" : "#fbf0dc"

    // --- Hairlines & borders ---
    readonly property color line: dark ? "#14ffffff" : "#17000000" // subtle divider between regions
    readonly property color fieldLine: dark ? "#1affffff" : "#24000000" // crisp control border
    readonly property color borderStrong: dark ? "#2bffffff" : "#3d000000" // border on floating menus & dialogs

    // --- Text ---
    readonly property color textPrimary: dark ? "#f2f3f5" : "#1b1d22"
    readonly property color textBody: dark ? "#c9ccd4" : "#3d414a"
    readonly property color textSecondary: dark ? "#7e828f" : "#717684"

    // --- Accent (Luminous Precision Amber) ---
    readonly property color accent: dark ? "#f0b354" : "#d98f17"
    readonly property color accentInk: dark ? "#f6c878" : "#8a5700" // legible amber text on accentSoft
    readonly property color accentSoft: dark ? "#22f0b354" : "#2bd98f17" // 13% translucent amber wash
    readonly property color accentLine: dark ? "#5cf0b354" : "#85d98f17" // 36% amber hairline
    readonly property color accentGlow: dark ? "#38f0b354" : "#40d98f17" // soft focus / selection aura
    readonly property color inkOnAccent: "#131417"
    readonly property color sun: dark ? "#f0b354" : "#d98f17"

    // --- Semantic status ---
    readonly property color good: dark ? "#3fc56b" : "#1f9d4c"
    readonly property color goodSoft: dark ? "#243fc56b" : "#241f9d4c"
    readonly property color warning: dark ? "#e5b54b" : "#b07600"
    readonly property color danger: dark ? "#f0625b" : "#d63a32"
    readonly property color dangerSoft: dark ? "#24f0625b" : "#1fd63a32"
    readonly property color dangerLine: dark ? "#59f0625b" : "#59d63a32"
    readonly property color exrBadge: dark ? "#78b7ff" : "#2f7fd6"
    readonly property color hdrBadge: dark ? "#f6c878" : "#a86a00"

    // --- Labels drawn on top of pictures: the same in both themes ---
    readonly property color scrim: "#c40c0d10"
    readonly property color scrimLine: "#22ffffff"
    readonly property color onImage: "#f2f3f5"
    readonly property color onImageBody: "#c9ccd4"

    // --- Preview floating glass HUD ---
    readonly property color overlay: dark ? "#cc0e1014" : "#ebf5f6f8"
    readonly property color overlayHover: dark ? "#e61a1d24" : "#f5ffffff"
    readonly property color overlayBorder: dark ? "#1effffff" : "#29000000"
    readonly property color overlayControl: dark ? "#14ffffff" : "#12000000"
    readonly property color overlayControlHover: dark ? "#24ffffff" : "#21000000"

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
