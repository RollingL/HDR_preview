pragma Singleton
import QtQuick

// Colours and sizes shared by the whole interface. The greys are neutral on
// purpose: tinted chrome would skew how the colours of an image are judged.
QtObject {
    readonly property color window: "#1b1b1b"
    readonly property color panel: "#232323"
    readonly property color field: "#2a2a2a"
    readonly property color raised: "#343434"
    readonly property color hover: "#2e2e2e"
    readonly property color pressed: "#3d3d3d"
    readonly property color line: "#333333"
    readonly property color fieldLine: "#383838"
    readonly property color textPrimary: "#ececec"
    readonly property color textBody: "#d6d6d6"
    readonly property color textSecondary: "#9c9c9c"
    // Amber, the single accent: selection, favourites, the main action.
    readonly property color accent: "#f2b84b"
    readonly property color accentInk: "#ffe1a3"   // text on accentSoft
    readonly property color accentSoft: "#3a3220"
    readonly property color accentLine: "#5a4a22"
    readonly property color inkOnAccent: "#1b1b1b"
    readonly property color good: "#6fbf73"
    readonly property color warning: "#e3b341"
    readonly property color danger: "#ff7b72"
    readonly property color imageWell: "#111111"
    readonly property color overlay: "#dc181818"   // panels floating over an image
    readonly property int radius: 7
    readonly property int controlHeight: 32
    // Marker colours for collections, picked by id.
    readonly property var swatches: ["#e58a5a", "#6aa7e8", "#9bc47a", "#c58ad8", "#e0c15a", "#5fc4c0"]
    function swatch(id) {
        return swatches[Math.abs(id) % swatches.length]
    }
}
