#include "theme.h"
#include "ui_tokens.h"
#include "ui_icons.h"
#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>
#include <QSurfaceFormat>
#include <QStyleHints>
#include <QWidget>
#include <QVariant>
#include <utility>
namespace hdr {
void configureGraphics() {
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);format.setVersion(3,3);
    format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(0);format.setStencilBufferSize(0);
    QSurfaceFormat::setDefaultFormat(format);
}
namespace {
void refreshTheme(QApplication &app, Qt::ColorScheme scheme) {
    // Unknown follows the established dark default until the OS reports a scheme.
    const bool dark=scheme!=Qt::ColorScheme::Light;
    ui::DarkTheme=dark;
    ui::Background=dark?"#10161d":"#f5f7fa";
    ui::PanelBackground=dark?"#181f29":"#edf1f6";
    ui::RaisedBackground=dark?"#1b2430":"#ffffff";
    ui::BorderColor=dark?"#2e3b4c":"#b9c5d3";
    ui::TextPrimary=dark?"#edf2f8":"#182333";
    ui::TextSecondary=dark?"#b9c9dc":"#41536b";
    ui::TextMuted=dark?"#96a8be":"#5c6e83";
    ui::AccentColor=dark?"#2f80ed":"#1768cc";
    ui::SelectionBackground=dark?"#2056a7":"#1d61b8";
    ui::FavoriteColor=dark?"#f9c74f":"#946000";
    ui::CardBackground=dark?"#202730":"#ffffff";
    ui::CardHoverBackground=dark?"#252d37":"#edf3fb";
    ui::SelectedBorder=dark?"#4196ff":"#1768cc";
    QPalette palette;
    palette.setColor(QPalette::Window,QColor(ui::Background));palette.setColor(QPalette::WindowText,QColor(ui::TextPrimary));
    palette.setColor(QPalette::Base,QColor(ui::Background));palette.setColor(QPalette::AlternateBase,QColor(ui::PanelBackground));
    palette.setColor(QPalette::PlaceholderText,QColor(ui::TextMuted));
    palette.setColor(QPalette::Text,QColor(ui::TextPrimary));palette.setColor(QPalette::Button,QColor(ui::RaisedBackground));
    palette.setColor(QPalette::ButtonText,QColor(ui::TextPrimary));palette.setColor(QPalette::Highlight,QColor(ui::SelectionBackground));
    palette.setColor(QPalette::HighlightedText,Qt::white);palette.setColor(QPalette::ToolTipBase,QColor(ui::RaisedBackground));
    palette.setColor(QPalette::ToolTipText,QColor(ui::TextPrimary));palette.setColor(QPalette::Link,QColor(dark?"#8bbcff":"#1768cc"));
    palette.setColor(QPalette::Disabled,QPalette::Text,QColor(ui::TextMuted));palette.setColor(QPalette::Disabled,QPalette::ButtonText,QColor(ui::TextMuted));app.setPalette(palette);
    // All sizes are device-independent pixels; Qt scales them at 150%/200% DPI.
    // Tokens are substituted here so custom delegates and QSS share the palette.
    QString sheet=QStringLiteral(R"(
QMainWindow, QDialog, QWidget#workspace, QWidget#inspector, QWidget#topBar { background:@background; }
QWidget#sidebar { background:@panel; border-right:1px solid @border; }
QWidget#topBar { border-bottom:1px solid @border; }
QWidget#inspector { border-left:1px solid @border; }
QLabel { color:@text; }
QFrame[role="panel"], QWidget[role="panel"] { background:@panel; border:1px solid @border; border-radius:6px; }
QLabel#appTitle { font-size:20px; font-weight:600; }
QLabel#appSubtitle, QLabel#sectionLabel, QLabel[role="secondary"] { color:@muted; }
QLabel[role="heading"] { font-weight:600; font-size:16px; }
QLabel[role="badge"] { background:@raised; border-radius:5px; padding:4px 8px; color:@secondary; }
QLabel#missingBanner, QPushButton#missingBanner { background:#402729; color:#ffcece; border:1px solid #975354; border-radius:6px; padding:6px 10px; }
QPushButton, QToolButton { background:@raised; color:@text; border:1px solid @border; border-radius:6px; padding:5px 10px; min-height:22px; }
QToolButton { padding:5px; }
QLabel#inspectorName { font-size:21px; font-weight:600; }
QLabel#formatChip { background:@selected; color:white; border-radius:5px; }
QLabel#metadataChip { background:@raised; border-radius:5px; color:@secondary; }
QLabel#secondaryLabel { color:@muted; }
QFrame[frameShape="4"] { color:@border; }
QPushButton:hover, QToolButton:hover { background:#293749; border-color:#50657e; }
QPushButton:focus, QToolButton:focus { border-color:@accent; }
QPushButton:pressed, QToolButton:pressed { background:#263f60; }
QPushButton:checked, QToolButton:checked { background:@selected; border-color:#3978c9; color:white; }
QPushButton:disabled, QToolButton:disabled { background:#19212b; color:#8190a3; border-color:#273241; }
QPushButton#addFolderButton, QPushButton[role="primary"] { background:@accent; border-color:#4b96ff; color:white; }
QPushButton#addFolderButton:hover, QPushButton[role="primary"]:hover { background:#4592ff; }
QPushButton#addFolderButton:disabled, QPushButton[role="primary"]:disabled { background:#254a7d; border-color:#365574; color:#94abc6; }
QPushButton[role="danger"] { color:#ffb9b9; border-color:#75454e; }
QPushButton[nav="true"], QPushButton#navigationButton, QPushButton#allMaterialsButton { text-align:left; background:transparent; border:1px solid transparent; padding:8px 12px; min-height:30px; font-size:16px; }
QPushButton[nav="true"]:hover, QPushButton#navigationButton:hover, QPushButton#allMaterialsButton:hover { background:#243246; }
QPushButton[nav="true"]:checked, QPushButton#navigationButton:checked, QPushButton#allMaterialsButton:checked { background:@selected; border-color:#3269ba; color:white; font-weight:600; }
QPushButton[nav="true"]:focus, QPushButton#navigationButton:focus, QPushButton#allMaterialsButton:focus { border-color:@accent; }
QToolButton[role="quiet"], QPushButton[role="quiet"] { background:transparent; border-color:transparent; padding:5px; }
QToolButton[role="quiet"]:hover, QPushButton[role="quiet"]:hover { background:@raised; border-color:@border; }
QLineEdit, QComboBox, QDoubleSpinBox, QSpinBox { background:@raised; color:@text; border:1px solid @border; border-radius:6px; padding:5px 9px; min-height:22px; selection-background-color:@selected; selection-color:white; }
QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QSpinBox:focus, QTextEdit:focus, QPlainTextEdit:focus { border-color:@accent; }
QLineEdit#searchEdit { padding-left:12px; min-height:26px; font-size:16px; border-radius:13px; }
QComboBox { padding-right:24px; }
QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:top right; width:24px; border:0; }
QComboBox::down-arrow { image:url(:/icons/chevron-down-light.svg); width:14px; height:14px; }
QComboBox QAbstractItemView { background:@raised; color:@text; selection-background-color:@selected; selection-color:white; padding:4px; border:1px solid @border; }
QComboBox QAbstractItemView::item { min-height:28px; }
QListView, QTreeWidget, QTextEdit, QPlainTextEdit { background:@background; border:1px solid @border; border-radius:6px; padding:4px; }
QListView#galleryView, QTreeView#directoryTree { background:transparent; border:0; padding:0; outline:none; }
QTreeView::item { min-height:28px; padding:2px; }
QTreeView::item:selected { background:@selected; color:white; }
QTreeView::item:hover { background:#243246; }
QHeaderView::section { background:@panel; color:@secondary; padding:8px; border:0; border-bottom:1px solid @border; }
QTextEdit, QPlainTextEdit { background:@raised; padding:9px; selection-background-color:@selected; selection-color:white; }
QCheckBox { spacing:8px; min-height:26px; }
QCheckBox::indicator { width:16px; height:16px; border:1px solid #a9bed8; border-radius:3px; background:@background; }
QCheckBox::indicator:checked { background:@accent; border-color:#68a8ff; image:url(:/icons/check-light.svg); }
QCheckBox::indicator:disabled { border-color:#566477; background:#222b37; }
QSlider { min-height:26px; }
QSlider::groove:horizontal { height:3px; background:#38475b; border-radius:1px; }
QSlider::sub-page:horizontal { background:#579eff; border-radius:1px; }
QSlider::handle:horizontal { width:14px; height:14px; margin:-6px 0; border-radius:7px; background:#9ac8ff; border:1px solid #c5e0ff; }
QSlider::handle:horizontal:hover { background:#c5e0ff; }
QScrollBar:vertical { width:12px; background:transparent; margin:0; }
QScrollBar::handle:vertical { min-height:36px; background:#52647b; border:3px solid @background; border-radius:6px; }
QScrollBar::handle:vertical:hover { background:#829bb9; }
QScrollBar:horizontal { height:12px; background:transparent; margin:0; }
QScrollBar::handle:horizontal { min-width:36px; background:#52647b; border:3px solid @background; border-radius:6px; }
QScrollBar::handle:horizontal:hover { background:#829bb9; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
QScrollBar::add-page, QScrollBar::sub-page { background:none; }
QSplitter::handle { background:#253142; width:1px; height:1px; }
QSplitter::handle:hover { background:#4d8bd4; }
QStatusBar { background:@background; border-top:1px solid @border; padding:0 8px; color:@muted; font-size:12px; }
QStatusBar QLabel { color:@muted; font-size:12px; }
QStatusBar QPushButton { min-height:18px; padding:4px 8px; font-size:12px; }
QStatusBar::item { border:0; }
QMenu { background:@panel; color:@text; border:1px solid #43556c; padding:5px; }
QMenu::item { padding:7px 24px 7px 12px; border-radius:4px; }
QMenu::item:selected { background:@selected; color:white; }
QMenu::item:disabled { color:#8190a3; }
QMenu::separator { height:1px; background:@border; margin:4px 8px; }
QToolTip { background:@raised; color:@text; border:1px solid #536880; padding:6px; }
QWidget#primaryToolbar QPushButton { min-height:24px; padding:9px 14px; font-size:16px; border-radius:8px; }
QPushButton#pauseReadingButton:checked { background:@pausedBackground; border-color:@pausedBorder; color:@pausedText; }
QPushButton#pauseReadingButton:checked:hover { background:@pausedHover; border-color:@pausedBorder; }
QPushButton#pauseReadingButton:focus, QPushButton#pauseReadingButton:checked:focus { border-color:@accent; }
QPushButton#pauseReadingButton:disabled, QPushButton#pauseReadingButton:checked:disabled { background:@pausedDisabled; color:@muted; border-color:@border; }
QWidget#filterToolbar QComboBox { min-height:24px; padding:8px 28px 8px 12px; font-size:15px; border-radius:8px; }
QWidget#filterToolbar QToolButton { min-height:24px; min-width:24px; padding:8px; border-radius:8px; }
QWidget#filterToolbar QCheckBox { min-height:42px; font-size:15px; }
QWidget#batchToolbar QPushButton { min-height:18px; padding:5px 10px; font-size:14px; color:@secondary; border-radius:6px; }
QWidget#batchToolbar QPushButton:disabled { color:#8190a3; }
QLabel#selectionSummary { min-height:32px; font-size:14px; }
QWidget#topBar QToolButton { min-height:24px; min-width:24px; padding:6px; }
QWidget#viewSegments { background:@raised; border:1px solid @border; border-radius:8px; }
QWidget#viewSegments QToolButton { border:0; background:transparent; }
QWidget#viewSegments QToolButton:checked { background:@selected; }
QWidget#viewSegments QToolButton:focus { border:1px solid @accent; }
QWidget#viewSegments QToolButton:hover { background:#293749; }
QWidget#viewSegments QToolButton:checked:hover { background:@selected; }
QWidget#sidebar QLabel#appSubtitle { font-size:15px; }
QWidget#sidebar QLabel#sectionLabel { font-size:15px; }
QTreeView#directoryTree { font-size:15px; }
QPushButton[role="quiet"]:focus, QToolButton[role="quiet"]:focus { border-color:@accent; }
QPushButton[nav="true"]:disabled, QPushButton#navigationButton:disabled, QPushButton#allMaterialsButton:disabled { background:transparent; color:@muted; border-color:transparent; }
QLineEdit:disabled, QComboBox:disabled, QDoubleSpinBox:disabled, QSpinBox:disabled { color:@muted; background:@panel; border-color:@border; }
QWidget#viewSegments QToolButton:checked:disabled { background:@panel; border-color:@border; }
QProgressBar { border:0; border-radius:2px; background:#263345; min-height:4px; max-height:6px; }
QProgressBar::chunk { background:@accent; border-radius:2px; }
)");
    sheet.replace("@background",ui::Background).replace("@panel",ui::PanelBackground)
         .replace("@raised",ui::RaisedBackground).replace("@border",ui::BorderColor)
         .replace("@text",ui::TextPrimary).replace("@secondary",ui::TextSecondary)
         .replace("@muted",ui::TextMuted).replace("@accent",ui::AccentColor)
         .replace("@selected",ui::SelectionBackground);
    sheet.replace("@pausedBackground",dark?"#493b22":"#fff0cb")
         .replace("@pausedBorder",dark?"#b48c42":"#b88420")
         .replace("@pausedText",dark?"#ffe0a1":"#654500")
         .replace("@pausedHover",dark?"#5b4929":"#ffe4a3")
         .replace("@pausedDisabled",dark?"#252a30":"#e5eaf0");
    if(!dark){
        sheet.replace("chevron-down-light.svg","chevron-down-dark.svg");
        // Secondary states use restrained neutral surfaces in the light scheme.
        const std::pair<const char*,const char*> colors[]={
            {"#402729","#fff0f0"},{"#ffcece","#822c32"},{"#975354","#c18086"},
            {"#293749","#e3eaf3"},{"#50657e","#8095af"},{"#263f60","#d4e3f6"},
            {"#3978c9","#1d61b8"},{"#19212b","#e8edf3"},{"#8190a3","#788697"},{"#273241","#cbd4df"},
            {"#4b96ff","#1768cc"},{"#4592ff","#2575d8"},{"#254a7d","#d3dfed"},{"#365574","#b5c4d6"},{"#94abc6","#607a96"},
            {"#ffb9b9","#922f38"},{"#75454e","#c3848b"},{"#243246","#e0e8f2"},{"#3269ba","#1d61b8"},
            {"#223f63","#d6e6fb"},{"#a9bed8","#71859e"},{"#68a8ff","#1768cc"},{"#566477","#a0adbd"},{"#222b37","#e8edf3"},
            {"#38475b","#bdc9d8"},{"#579eff","#327edb"},{"#9ac8ff","#347ed4"},{"#c5e0ff","#1768cc"},
            {"#52647b","#899cb3"},{"#829bb9","#5e7999"},{"#253142","#cbd4df"},{"#4d8bd4","#327edb"},
            {"#43556c","#a6b5c8"},{"#536880","#a6b5c8"},{"#303c4d","#d2e2f5"},{"#263345","#d6e0ed"}
        };
        for(const auto &[from,to]:colors)sheet.replace(QLatin1String(from),QLatin1String(to));
    }
    app.setStyleSheet(sheet);
    for(auto *widget:app.allWidgets())widget->update();
}
}
void applyTheme(QApplication &app) {
    // Register the static-library qrc before QSS first resolves arrow assets.
    (void)ui::icon(u"chevron-down");
    if(!app.property("hdrThemeConnected").toBool()){
        app.setProperty("hdrThemeConnected",true);
        app.setStyle(QStyleFactory::create("Fusion"));
        QFont font=app.font();
#ifdef Q_OS_WIN
        font.setFamilies({QStringLiteral("Segoe UI"),QStringLiteral("Microsoft YaHei UI")});
#endif
        font.setPointSizeF(10.5);app.setFont(font);
        QObject::connect(app.styleHints(),&QStyleHints::colorSchemeChanged,&app,[&app](Qt::ColorScheme scheme){refreshTheme(app,scheme);});
    }
    refreshTheme(app,app.styleHints()->colorScheme());
}
}
