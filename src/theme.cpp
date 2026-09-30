#include "theme.h"
#include "ui_tokens.h"
#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>
#include <QSurfaceFormat>
namespace hdr {
void configureGraphics() {
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);format.setVersion(3,3);
    format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(0);format.setStencilBufferSize(0);
    QSurfaceFormat::setDefaultFormat(format);
}
void applyTheme(QApplication &app) {
    app.setStyle(QStyleFactory::create("Fusion"));
    QFont font=app.font();
#ifdef Q_OS_WIN
    font.setFamilies({QStringLiteral("Segoe UI"),QStringLiteral("Microsoft YaHei UI")});
#endif
    font.setPointSizeF(10.5);app.setFont(font);
    QPalette palette;
    palette.setColor(QPalette::Window,QColor(ui::Background));palette.setColor(QPalette::WindowText,QColor(ui::TextPrimary));
    palette.setColor(QPalette::Base,QColor(ui::Background));palette.setColor(QPalette::AlternateBase,QColor(ui::PanelBackground));
    palette.setColor(QPalette::PlaceholderText,QColor(ui::TextMuted));
    palette.setColor(QPalette::Text,QColor(ui::TextPrimary));palette.setColor(QPalette::Button,QColor(ui::RaisedBackground));
    palette.setColor(QPalette::ButtonText,QColor(ui::TextPrimary));palette.setColor(QPalette::Highlight,QColor(ui::SelectionBackground));
    palette.setColor(QPalette::HighlightedText,Qt::white);palette.setColor(QPalette::ToolTipBase,QColor(ui::RaisedBackground));
    palette.setColor(QPalette::ToolTipText,Qt::white);palette.setColor(QPalette::Link,QColor("#8bbcff"));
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
QLabel#formatChip { background:#2056a7; border-radius:5px; }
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
QPushButton[nav="true"]:checked, QPushButton#navigationButton:checked, QPushButton#allMaterialsButton:checked { background:@selected; border-color:#3269ba; font-weight:600; }
QPushButton[nav="true"]:focus, QPushButton#navigationButton:focus, QPushButton#allMaterialsButton:focus { border-color:@accent; }
QToolButton[role="quiet"], QPushButton[role="quiet"] { background:transparent; border-color:transparent; padding:5px; }
QToolButton[role="quiet"]:hover, QPushButton[role="quiet"]:hover { background:@raised; border-color:@border; }
QLineEdit, QComboBox, QDoubleSpinBox, QSpinBox { background:@raised; color:@text; border:1px solid @border; border-radius:6px; padding:5px 9px; min-height:22px; selection-background-color:@selected; }
QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QSpinBox:focus, QTextEdit:focus, QPlainTextEdit:focus { border-color:@accent; }
QLineEdit#searchEdit { padding-left:12px; min-height:26px; font-size:16px; border-radius:13px; }
QComboBox { padding-right:24px; }
QComboBox::drop-down { width:24px; border:0; }
QComboBox::down-arrow { image:url(:/icons/chevron-down-light.svg); width:14px; height:14px; }
QComboBox QAbstractItemView { background:@raised; color:@text; selection-background-color:@selected; padding:4px; border:1px solid @border; }
QComboBox QAbstractItemView::item { min-height:28px; }
QListView, QTreeWidget, QTextEdit, QPlainTextEdit { background:@background; border:1px solid @border; border-radius:6px; padding:4px; }
QListView#galleryView, QTreeView#directoryTree { background:transparent; border:0; padding:0; outline:none; }
QTreeView::item { min-height:28px; padding:2px; }
QTreeView::item:selected { background:#223f63; color:@text; }
QTreeView::item:hover { background:#243246; }
QHeaderView::section { background:@panel; color:@secondary; padding:8px; border:0; border-bottom:1px solid @border; }
QTextEdit, QPlainTextEdit { background:@raised; padding:9px; selection-background-color:@selected; }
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
QMenu::item:selected { background:@selected; }
QMenu::item:disabled { color:#8190a3; }
QMenu::separator { height:1px; background:@border; margin:4px 8px; }
QToolTip { background:@raised; color:@text; border:1px solid #536880; padding:6px; }
QWidget#primaryToolbar QPushButton { min-height:24px; padding:9px 14px; font-size:16px; border-radius:8px; }
QPushButton#pauseReadingButton:checked { background:@raised; border-color:@border; color:@text; }
QPushButton#pauseReadingButton:checked:hover { background:#293749; border-color:#50657e; }
QPushButton#pauseReadingButton:focus { border-color:@accent; }
QWidget#filterToolbar QComboBox { min-height:24px; padding:8px 28px 8px 12px; font-size:15px; border-radius:8px; }
QWidget#filterToolbar QToolButton { min-height:24px; min-width:24px; padding:8px; border-radius:8px; }
QWidget#filterToolbar QCheckBox { min-height:42px; font-size:15px; }
QWidget#batchToolbar QPushButton { min-height:18px; padding:5px 10px; font-size:14px; color:@secondary; border-radius:6px; }
QWidget#batchToolbar QPushButton:disabled { color:#8190a3; }
QLabel#selectionSummary { min-height:32px; font-size:14px; }
QWidget#topBar QToolButton { min-height:24px; min-width:24px; padding:6px; }
QWidget#viewSegments { background:@raised; border:1px solid @border; border-radius:8px; }
QWidget#viewSegments QToolButton { border:0; background:transparent; }
QWidget#viewSegments QToolButton:checked { background:#303c4d; }
QWidget#viewSegments QToolButton:focus { border:1px solid @accent; }
QWidget#viewSegments QToolButton:hover { background:#293749; }
QWidget#sidebar QLabel#appSubtitle { font-size:15px; }
QWidget#sidebar QLabel#sectionLabel { font-size:15px; }
QTreeView#directoryTree { font-size:15px; }
QProgressBar { border:0; border-radius:2px; background:#263345; min-height:4px; max-height:6px; }
QProgressBar::chunk { background:@accent; border-radius:2px; }
)");
    sheet.replace("@background",ui::Background).replace("@panel",ui::PanelBackground)
         .replace("@raised",ui::RaisedBackground).replace("@border",ui::BorderColor)
         .replace("@text",ui::TextPrimary).replace("@secondary",ui::TextSecondary)
         .replace("@muted",ui::TextMuted).replace("@accent",ui::AccentColor)
         .replace("@selected",ui::SelectionBackground);
    app.setStyleSheet(sheet);
}
}
