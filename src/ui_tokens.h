#pragma once

// Shared visual measurements are logical pixels; Qt applies the display scale.
namespace hdr::ui {
// Updated by applyTheme on the GUI thread. Read colors when painting.
inline bool DarkTheme = true;
inline bool isDarkTheme() { return DarkTheme; }
inline const char *Background = "#10161d";
inline const char *PanelBackground = "#181f29";
inline const char *RaisedBackground = "#1b2430";
inline const char *BorderColor = "#2e3b4c";
inline const char *TextPrimary = "#edf2f8";
inline const char *TextSecondary = "#b9c9dc";
inline const char *TextMuted = "#96a8be";
inline const char *AccentColor = "#2f80ed";
inline const char *SelectionBackground = "#2056a7";
inline const char *FavoriteColor = "#f9c74f";
inline constexpr int BorderRadius = 6;
inline constexpr int ControlHeight = 34;
inline constexpr int SidebarWidth = 292;
inline constexpr int InspectorWidth = 468;
inline constexpr int Spacing = 8;
inline constexpr int PanelPadding = 20;
inline constexpr int IconSize = 20;
inline constexpr int SearchWidth = 726;
inline constexpr int SearchHeight = 46;
inline constexpr int PrimaryHeight = 44;
inline constexpr int FilterHeight = 42;
inline constexpr int NavigationHeight = 48;
inline constexpr int DefaultThumbnailSize = 288;
inline const char *CardBackground = "#202730";
inline const char *CardHoverBackground = "#252d37";
inline const char *SelectedBorder = "#4196ff";
}
