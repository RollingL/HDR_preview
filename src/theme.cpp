#include "theme.h"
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
    QFont font=app.font();font.setPointSizeF(11);app.setFont(font);
    QPalette palette;
    palette.setColor(QPalette::Window,QColor("#171b22"));palette.setColor(QPalette::WindowText,QColor("#e8edf5"));
    palette.setColor(QPalette::Base,QColor("#10141b"));palette.setColor(QPalette::AlternateBase,QColor("#1e2530"));
    palette.setColor(QPalette::PlaceholderText,QColor("#92a1b6"));
    palette.setColor(QPalette::Text,QColor("#e8edf5"));palette.setColor(QPalette::Button,QColor("#262e3b"));
    palette.setColor(QPalette::ButtonText,QColor("#e8edf5"));palette.setColor(QPalette::Highlight,QColor("#395f89"));
    palette.setColor(QPalette::HighlightedText,Qt::white);palette.setColor(QPalette::ToolTipBase,QColor("#293447"));
    palette.setColor(QPalette::ToolTipText,Qt::white);palette.setColor(QPalette::Link,QColor("#93bdff"));
    palette.setColor(QPalette::Disabled,QPalette::Text,QColor("#778191"));palette.setColor(QPalette::Disabled,QPalette::ButtonText,QColor("#778191"));app.setPalette(palette);
    // All sizes are device-independent pixels; Qt scales them at 150%/200% DPI.
    app.setStyleSheet(QStringLiteral(R"(
QMainWindow, QDialog { background:#171b22; }
QLabel#appTitle { font-size:24px; font-weight:600; color:#f3f6fb; }
QLabel#appSubtitle, QLabel#sectionLabel { color:#92a1b6; }
QLabel#missingBanner, QPushButton#missingBanner { background:#402729; color:#ffcece; border:1px solid #975354; border-radius:7px; padding:10px; }
QPushButton, QToolButton { background:#26303e; border:1px solid #3c495c; border-radius:6px; padding:7px 12px; min-height:22px; }
QPushButton:hover, QToolButton:hover { background:#34445a; border-color:#7193bd; }
QPushButton:pressed, QPushButton:checked, QToolButton:pressed, QToolButton:checked { background:#355e8a; }
QPushButton:disabled { background:#202631; color:#707d8f; border-color:#2b3542; }
QPushButton#allMaterialsButton { font-weight:600; min-height:32px; border-color:#638bb5; }
QPushButton#allMaterialsButton:checked { background:#355e8a; border-color:#91bde8; color:white; }
QPushButton#addFolderButton { background:#477cab; border-color:#609bd0; color:white; }
QLineEdit, QComboBox, QDoubleSpinBox { background:#10161f; border:1px solid #3c495c; border-radius:5px; padding:6px 9px; min-height:22px; selection-background-color:#416891; }
QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus { border-color:#84b7ec; }
QComboBox::drop-down { width:25px; border:0; }
QComboBox QAbstractItemView { background:#202a38; selection-background-color:#395f89; min-height:28px; }
QListView, QTreeWidget, QTextEdit { background:#121821; border:1px solid #2b3543; border-radius:6px; padding:5px; }
QTreeView::item { min-height:32px; padding:3px; }
QTreeView::item:selected { background:#304d6f; color:#f2f6fc; }
QTreeView::item:hover { background:#253347; }
QCheckBox { spacing:8px; min-height:26px; }
QCheckBox::indicator { width:18px; height:18px; }
QSlider { min-height:30px; }
QSlider::groove:horizontal { height:7px; background:#38455a; border-radius:3px; }
QSlider::sub-page:horizontal { background:#70a5d7; border-radius:3px; }
QSlider::handle:horizontal { width:22px; margin:-8px 0; border-radius:5px; background:#d3e6fc; border:1px solid #91bde8; }
QScrollBar:vertical { width:22px; background:#17202b; margin:0; border-radius:7px; }
QScrollBar::handle:vertical { min-height:54px; background:#697d96; border:4px solid #17202b; border-radius:8px; }
QScrollBar::handle:vertical:hover { background:#9ab8db; }
QScrollBar:horizontal { height:22px; background:#17202b; margin:0; border-radius:7px; }
QScrollBar::handle:horizontal { min-width:54px; background:#697d96; border:4px solid #17202b; border-radius:8px; }
QScrollBar::handle:horizontal:hover { background:#9ab8db; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
QScrollBar::add-page, QScrollBar::sub-page { background:none; }
QSplitter::handle { background:#263244; width:7px; height:7px; }
QStatusBar { background:#121720; padding:6px; color:#abb9cc; }
QToolTip { background:#293447; color:#f3f6fc; border:1px solid #536880; padding:6px; }
)"));
}
}
