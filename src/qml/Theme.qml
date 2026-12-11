pragma Singleton
import QtQuick

// Colours, radii and typography shared across HDR Shelf.
// "Obsidian Amber" darkroom palette: four neutral near-black luminance tiers
// keep colour perception neutral for HDRI review, paired with luminous
// translucent amber accents and fine hairlines.
QtObject {
    // --- Four-tier darkroom surfaces ---
    readonly property color imageWell: "#090a0c"      // deepest well behind imagery
    readonly property color canvas: "#0c0d0f"         // L0: gallery grid & list backdrop
    readonly property color window: "#0c0d0f"
    readonly property color panel: "#131417"          // L1: sidebar, toolbar, detail, status bar
    readonly property color panelAlt: "#17191d"       // L1.5: dialog content surface
    readonly property color field: "#1b1d22"          // L2: buttons, combos, stat cards
    readonly property color fieldDeep: "#0e0f12"      // recessed text fields & wells
    readonly property color raised: "#22252c"         // L2.5: hovered buttons, menus, popups
    readonly property color hover: "#1a1c22"
    readonly property color pressed: "#2a2d35"

    // Exact opaque blends over `canvas` for list rows so thumbnail corner masks
    // match row backgrounds without alpha seams.
    readonly property color listHover: "#15171c"
    readonly property color listSelected: "#272017"

    // --- Hairlines & borders ---
    readonly property color line: "#14ffffff"         // subtle 8% divider between regions
    readonly property color fieldLine: "#1affffff"    // crisp 10% control border
    readonly property color borderStrong: "#2bffffff" // 17% border on floating menus & dialogs

    // --- Text ---
    readonly property color textPrimary: "#f2f3f5"
    readonly property color textBody: "#c9ccd4"
    readonly property color textSecondary: "#7e828f"

    // --- Accent (Luminous Precision Amber) ---
    readonly property color accent: "#f0b354"
    readonly property color accentInk: "#f6c878"      // legible amber text on accentSoft
    readonly property color accentSoft: "#22f0b354"   // 13% translucent amber wash
    readonly property color accentLine: "#5cf0b354"   // 36% amber hairline
    readonly property color accentGlow: "#38f0b354"   // soft focus / selection aura
    readonly property color inkOnAccent: "#131417"
    readonly property color sun: "#f0b354"

    // --- Semantic status ---
    readonly property color good: "#3fc56b"
    readonly property color goodSoft: "#243fc56b"
    readonly property color warning: "#e5b54b"
    readonly property color danger: "#f0625b"
    readonly property color dangerSoft: "#24f0625b"
    readonly property color dangerLine: "#59f0625b"
    readonly property color exrBadge: "#78b7ff"
    readonly property color hdrBadge: "#f6c878"

    // --- Preview floating glass HUD ---
    readonly property color overlay: "#cc0e1014"
    readonly property color overlayHover: "#e61a1d24"
    readonly property color overlayBorder: "#1effffff"
    readonly property color overlayControl: "#14ffffff"
    readonly property color overlayControlHover: "#24ffffff"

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
