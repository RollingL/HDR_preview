pragma Singleton
import QtQuick

// Colours and sizes shared by the whole interface.
QtObject {
    readonly property color window: "#131314"
    readonly property color surface: "#1b1b1d"
    readonly property color raised: "#26262a"
    readonly property color hover: "#2e2e33"
    readonly property color line: "#2c2c30"
    readonly property color textPrimary: "#e8e8ea"
    readonly property color textSecondary: "#9a9aa2"
    readonly property color accent: "#4c9bff"
    readonly property color accentSoft: "#234a7d"
    readonly property color warning: "#e3b341"
    readonly property color danger: "#ff7b72"
    readonly property color favorite: "#f2c14e"
    readonly property int radius: 6
}
