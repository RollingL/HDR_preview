pragma Singleton
import QtQuick

// Colours and sizes shared by the whole interface.
//
// The chrome has no colour at all, like a photographer's grey card: any tint
// around an image skews how its colours are judged. Selection and the main
// action are white, the way a lit frame stands out on a light table. The one
// hue, `sun`, marks favourites and the exposure reading and nothing else.
QtObject {
    readonly property color imageWell: "#141414"
    readonly property color window: "#1e1e1e"
    readonly property color panel: "#272727"
    readonly property color field: "#2f2f2f"
    readonly property color raised: "#3a3a3a"
    readonly property color hover: "#333333"
    readonly property color pressed: "#464646"
    readonly property color line: "#383838"
    readonly property color fieldLine: "#444444"
    readonly property color textPrimary: "#f2f2f2"
    readonly property color textBody: "#d2d2d2"
    readonly property color textSecondary: "#9c9c9c"
    readonly property color accent: "#ffffff"       // selection, focus, the main action
    readonly property color accentInk: "#ffffff"    // text on accentSoft
    readonly property color accentSoft: "#414141"
    readonly property color accentLine: "#7a7a7a"
    readonly property color inkOnAccent: "#161616"
    readonly property color sun: "#ffb84d"
    readonly property color warning: "#e3b341"
    readonly property color danger: "#ff7b72"
    readonly property color overlay: "#e01c1c1c"    // panels floating over an image
    readonly property int radius: 3
    readonly property int controlHeight: 30
    // Marker colours for collections, picked by id.
    readonly property var swatches: ["#e58a5a", "#6aa7e8", "#9bc47a", "#c58ad8", "#e0c15a", "#5fc4c0"]
    function swatch(id) {
        return swatches[Math.abs(id) % swatches.length]
    }
}
