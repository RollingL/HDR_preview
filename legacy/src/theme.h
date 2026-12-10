#pragma once
class QApplication;
namespace hdr {
enum class ThemeMode { Dark, Light, System };
ThemeMode themeMode();
void setThemeMode(ThemeMode mode);
void applyTheme(QApplication &app);
void configureGraphics();
}
