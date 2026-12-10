pragma Singleton
import QtQuick

// Colours and sizes shared by the whole interface. The look follows the
// reference the user supplied on 2026-12-10: a cool near-black, soft rounded
// shapes, and amber for selection, favourites and the current place.
QtObject {
    readonly property color imageWell: "#0f1012"
    readonly property color window: "#17181b"
    readonly property color panel: "#17181b"
    readonly property color field: "#222328"
    readonly property color raised: "#292a30"
    readonly property color hover: "#1e1f23"
    readonly property color pressed: "#2e3036"
    readonly property color line: "#27282d"
    readonly property color fieldLine: "#303238"
    readonly property color textPrimary: "#f0f0f2"
    readonly property color textBody: "#d0d1d6"
    readonly property color textSecondary: "#8e9098"
    readonly property color accent: "#f0b449"
    readonly property color accentInk: "#f5c366"    // text on accentSoft
    readonly property color accentSoft: "#332b1c"
    readonly property color accentLine: "#4d4026"
    readonly property color inkOnAccent: "#17181b"
    readonly property color sun: "#f0b449"
    readonly property color good: "#3fc56b"
    readonly property color warning: "#e3b341"
    readonly property color danger: "#f0625b"
    readonly property color dangerSoft: "#33201f"
    readonly property color overlay: "#e617181b"    // panels floating over an image
    readonly property int radius: 8
    readonly property int controlHeight: 32
    // Marker colours for collections, picked by id.
    readonly property var swatches: ["#f08a4b", "#3d9df5", "#3fc56b", "#b07cf0", "#e0c15a", "#3cc4c0"]
    function swatch(id) {
        return swatches[Math.abs(id) % swatches.length]
    }
}
