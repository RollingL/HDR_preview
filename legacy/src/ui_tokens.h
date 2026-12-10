#pragma once

// Shared visual measurements are logical pixels; Qt applies the display scale.
namespace hdr::ui {
// Updated by applyTheme on the GUI thread. Read colors when painting.
inline bool DarkTheme = true;
inline bool isDarkTheme() { return DarkTheme; }
inline const char *Background = "#252525";
inline const char *PanelBackground = "#1e1e1e";
inline const char *RaisedBackground = "#303030";
inline const char *InputBackground = "#191919";
inline const char *HoverBackground = "#383838";
inline const char *SelectionHoverBackground = "#575757";
inline const char *BorderColor = "#404040";
inline const char *TextPrimary = "#e8e8e8";
inline const char *TextSecondary = "#c0c0c0";
inline const char *TextMuted = "#aaaaaa";
inline const char *AccentColor = "#2276d7";
inline const char *SelectionBackground = "#4b4b4b";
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
inline const char *CardBackground = "#2d2d2d";
inline const char *CardBorderColor = "#404040";
inline const char *CardHoverBackground = "#373737";
inline const char *SelectedBorder = "#70b4ff";
}
