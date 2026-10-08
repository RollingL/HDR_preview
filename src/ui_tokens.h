#pragma once

// Shared visual measurements are logical pixels; Qt applies the display scale.
namespace hdr::ui {
// Updated by applyTheme on the GUI thread. Read colors when painting.
inline bool DarkTheme = true;
inline bool isDarkTheme() { return DarkTheme; }
inline const char *Background = "#222e3f";
inline const char *PanelBackground = "#1b222d";
inline const char *RaisedBackground = "#2a3647";
inline const char *InputBackground = "#101c24";
inline const char *HoverBackground = "#344358";
inline const char *SelectionHoverBackground = "#53647b";
inline const char *BorderColor = "#344256";
inline const char *TextPrimary = "#e3e8ee";
inline const char *TextSecondary = "#b7c1cf";
inline const char *TextMuted = "#a0adbf";
inline const char *AccentColor = "#2276d7";
inline const char *SelectionBackground = "#47566a";
inline const char *FavoriteColor = "#f2c66b";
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
inline const char *CardBackground = "#293547";
inline const char *CardBorderColor = "#354357";
inline const char *CardHoverBackground = "#334257";
inline const char *SelectedBorder = "#70b4ff";
}
