#include "theme.h"
#include "combo_popup.h"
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
#include <QComboBox>
#include <QStyledItemDelegate>
#include <QAbstractItemView>
#include <QEvent>
#include <QSettings>
namespace hdr {
void configureGraphics() {
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);format.setVersion(3,3);
    format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(0);format.setStencilBufferSize(0);
    QSurfaceFormat::setDefaultFormat(format);
}
namespace {
class ComboItemDelegate final : public QStyledItemDelegate {
public:
    explicit ComboItemDelegate(QObject *parent):QStyledItemDelegate(parent){}
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &index)const override {
        auto result=QStyledItemDelegate::sizeHint(option,index);
        result.setHeight(qMax(32,result.height()));return result;
    }
};
void styleCombo(QComboBox *combo){
    if(combo->property("hdrPopupStyled").toBool())return;
    combo->setProperty("hdrPopupStyled",true);
    // A standard item delegate follows item-view QSS consistently, instead of
    // the platform's menu delegate/checkmark rendering. Selection stays Qt's.
    combo->setItemDelegate(new ComboItemDelegate(combo));
    combo->view()->setMouseTracking(true);
    setupComboPopup(combo);
}
class ComboStyleFilter final : public QObject {
public:
    explicit ComboStyleFilter(QObject *parent):QObject(parent){}
    bool eventFilter(QObject *object,QEvent *event)override {
        if(event->type()==QEvent::Polish)if(auto *combo=qobject_cast<QComboBox*>(object))styleCombo(combo);
        return false;
    }
};
void refreshTheme(QApplication &app, Qt::ColorScheme scheme) {
    // Unknown follows the established dark default until the OS reports a scheme.
    const bool dark=scheme!=Qt::ColorScheme::Light;
    ui::DarkTheme=dark;
    ui::Background=dark?"#252525":"#f1f4f8";
    ui::PanelBackground=dark?"#1e1e1e":"#e7ecf2";
    ui::RaisedBackground=dark?"#303030":"#ffffff";
    ui::InputBackground=dark?"#191919":"#ffffff";
    ui::BorderColor=dark?"#404040":"#cbd3df";
    ui::TextPrimary=dark?"#e8e8e8":"#263344";
    ui::TextSecondary=dark?"#c0c0c0":"#45566c";
    ui::TextMuted=dark?"#aaaaaa":"#5c6d83";
    ui::AccentColor=dark?"#2276d7":"#176dcc";
    ui::SelectionBackground=dark?"#4b4b4b":"#53647b";
    ui::SelectionHoverBackground=dark?"#575757":"#465870";
    ui::HoverBackground=dark?"#383838":"#e0e7f0";
    ui::FavoriteColor=dark?"#f2c66b":"#946000";
    ui::CardBackground=dark?"#2d2d2d":"#ffffff";
    ui::CardBorderColor=dark?"#404040":"#d2dae5";
    ui::CardHoverBackground=dark?"#373737":"#e9f0f9";
    ui::SelectedBorder=dark?"#70b4ff":"#176dcc";
    QPalette palette;
    palette.setColor(QPalette::Window,QColor(ui::Background));palette.setColor(QPalette::WindowText,QColor(ui::TextPrimary));
    palette.setColor(QPalette::Base,QColor(ui::InputBackground));palette.setColor(QPalette::AlternateBase,QColor(ui::PanelBackground));
    palette.setColor(QPalette::PlaceholderText,QColor(ui::TextMuted));
    palette.setColor(QPalette::Text,QColor(ui::TextPrimary));palette.setColor(QPalette::Button,QColor(ui::RaisedBackground));
    palette.setColor(QPalette::ButtonText,QColor(ui::TextPrimary));palette.setColor(QPalette::Highlight,QColor(ui::SelectionBackground));
    palette.setColor(QPalette::HighlightedText,Qt::white);palette.setColor(QPalette::ToolTipBase,QColor(ui::RaisedBackground));
    palette.setColor(QPalette::ToolTipText,QColor(ui::TextPrimary));palette.setColor(QPalette::Link,QColor(dark?"#8bbcff":"#1768cc"));
    palette.setColor(QPalette::Disabled,QPalette::Text,QColor(ui::TextMuted));palette.setColor(QPalette::Disabled,QPalette::ButtonText,QColor(ui::TextMuted));app.setPalette(palette);
    // All sizes are device-independent pixels; Qt scales them at 150%/200% DPI.
    // Tokens are substituted here so custom delegates and QSS share the palette.
    QString sheet=QStringLiteral(R"(
QMainWindow, QDialog, QWidget#workspace { background:@background; }
QWidget#inspector, QWidget#inspectorBody, QWidget#topBar { background:@panel; }
QWidget#sidebar { background:@panel; border-right:1px solid @border; }
QWidget#topBar { border-bottom:1px solid @border; }
QWidget#inspector { border-left:1px solid @border; }
QLabel { color:@text; }
QFrame[role="panel"], QWidget[role="panel"] { background:@panel; border:1px solid @border; border-radius:6px; }
QLabel#appTitle { font-size:20px; font-weight:600; }
QLabel#appSubtitle, QLabel#sectionLabel, QLabel[role="secondary"] { color:@muted; }
QLabel[role="heading"] { font-weight:600; font-size:16px; }
QLabel[role="badge"] { background:@raised; border-radius:5px; padding:4px 8px; color:@secondary; }
QLabel#missingBanner, QPushButton#missingBanner { background:@errorBackground; color:@errorText; border:1px solid @errorBorder; border-radius:6px; padding:6px 10px; }
QPushButton, QToolButton { background:@raised; color:@text; border:1px solid @border; border-radius:6px; padding:5px 10px; min-height:22px; }
QToolButton { padding:5px; }
QLabel#inspectorName { font-size:21px; font-weight:600; }
QLabel#formatChip { background:@selected; color:white; border-radius:5px; }
QLabel#metadataChip { background:@raised; border-radius:5px; color:@secondary; }
QLabel#secondaryLabel { color:@muted; }
QFrame[frameShape="4"] { color:@border; }
QPushButton:hover, QToolButton:hover { background:@hover; border-color:@hoverBorder; }
QPushButton:focus, QToolButton:focus { border-color:@accent; }
QPushButton:pressed, QToolButton:pressed { background:@pressed; }
QPushButton:checked, QToolButton:checked { background:@selected; border-color:@selectedBorder; color:white; }
QPushButton:checked:hover, QToolButton:checked:hover { background:@selectedHover; color:white; }
QPushButton:checked:focus, QToolButton:checked:focus { border-color:@accent; }
QPushButton:disabled, QToolButton:disabled, QPushButton:checked:disabled, QToolButton:checked:disabled { background:@disabledBackground; color:@disabledText; border-color:@disabledBorder; }
QPushButton#addFolderButton, QPushButton[role="primary"] { background:@accent; border-color:@accentBorder; color:white; }
QPushButton#addFolderButton:hover, QPushButton[role="primary"]:hover { background:@accentHover; }
QPushButton#addFolderButton:disabled, QPushButton[role="primary"]:disabled { background:@accentDisabled; border-color:@accentDisabledBorder; color:@accentDisabledText; }
QPushButton[role="danger"] { color:@dangerText; border-color:@dangerBorder; }
QPushButton[nav="true"], QPushButton#navigationButton, QPushButton#allMaterialsButton { text-align:left; background:transparent; border:1px solid transparent; padding:8px 12px; min-height:30px; font-size:16px; }
QPushButton[nav="true"]:hover, QPushButton#navigationButton:hover, QPushButton#allMaterialsButton:hover { background:@hover; }
QPushButton[nav="true"]:checked, QPushButton#navigationButton:checked, QPushButton#allMaterialsButton:checked { background:@selected; border-color:@selectedBorder; color:white; font-weight:600; }
QPushButton[nav="true"]:checked:hover, QPushButton#navigationButton:checked:hover, QPushButton#allMaterialsButton:checked:hover { background:@selectedHover; color:white; }
QPushButton[nav="true"]:focus, QPushButton#navigationButton:focus, QPushButton#allMaterialsButton:focus { border-color:@accent; }
QToolButton[role="quiet"], QPushButton[role="quiet"] { background:transparent; border-color:transparent; padding:5px; }
QToolButton[role="quiet"]:hover, QPushButton[role="quiet"]:hover { background:@raised; border-color:@border; }
QLineEdit, QComboBox, QDoubleSpinBox, QSpinBox { background:@input; color:@text; border:1px solid @border; border-radius:6px; padding:5px 9px; min-height:22px; selection-background-color:@selected; selection-color:white; }
QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QSpinBox:focus, QTextEdit:focus, QPlainTextEdit:focus { border-color:@accent; }
QLineEdit#searchEdit { padding-left:12px; min-height:26px; font-size:16px; border-radius:8px; }
QComboBox { padding-right:30px; }
QComboBox:hover { border-color:@hoverBorder; }
QComboBox:on { border-color:@accent; }
QComboBox:focus, QComboBox:focus:hover { border-color:@accent; }
QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:top right; width:28px; border:0; background:transparent; }
QComboBox::down-arrow { image:url(:/icons/chevron-down-light.svg); width:14px; height:14px; }
QComboBox QAbstractItemView { background:@raised; color:@text; selection-background-color:@selected; selection-color:white; padding:4px; border:1px solid @hoverBorder; border-radius:6px; outline:0; }
QComboBox QAbstractItemView::item { min-height:20px; padding:6px 10px; margin:1px 2px; border:0; border-radius:4px; }
QComboBox QAbstractItemView::item:hover { background:@hover; color:@text; }
QComboBox QAbstractItemView::item:selected { background:@selected; color:white; }
QComboBox QAbstractItemView::item:selected:hover { background:@selectedHover; color:white; }
QComboBox QAbstractItemView::item:disabled { background:transparent; color:@disabledText; }
QListView, QTreeWidget, QTextEdit, QPlainTextEdit { background:@background; border:1px solid @border; border-radius:6px; padding:4px; }
QListView#galleryView, QTreeView#directoryTree { background:transparent; border:0; padding:0; outline:none; }
QTreeView::item { min-height:28px; padding:2px; }
QTreeView::item:selected { background:@selected; color:white; }
QTreeView::item:hover { background:@hover; }
QTreeView::item:selected:hover { background:@selectedHover; color:white; }
QHeaderView::section { background:@panel; color:@secondary; padding:8px; border:0; border-bottom:1px solid @border; }
QTextEdit, QPlainTextEdit { background:@input; padding:9px; selection-background-color:@selected; selection-color:white; }
QCheckBox { spacing:8px; min-height:26px; }
QCheckBox::indicator { width:16px; height:16px; border:1px solid @indicatorBorder; border-radius:3px; background:@background; }
QCheckBox::indicator:checked { background:@accent; border-color:@accentBorder; image:url(:/icons/check-light.svg); }
QCheckBox::indicator:disabled { border-color:@disabledBorder; background:@disabledBackground; }
QSlider { min-height:26px; }
QSlider::groove:horizontal { height:3px; background:@track; border-radius:1px; }
QSlider::sub-page:horizontal { background:@sliderFill; border-radius:1px; }
QSlider::handle:horizontal { width:14px; height:14px; margin:-6px 0; border-radius:7px; background:@sliderHandle; border:1px solid @sliderHandleHover; }
QSlider::handle:horizontal:hover { background:@sliderHandleHover; }
QScrollBar:vertical { width:12px; background:transparent; margin:0; }
QScrollBar::handle:vertical { min-height:36px; background:@scrollHandle; border:3px solid @background; border-radius:6px; }
QScrollBar::handle:vertical:hover { background:@scrollHover; }
QScrollBar:horizontal { height:12px; background:transparent; margin:0; }
QScrollBar::handle:horizontal { min-width:36px; background:@scrollHandle; border:3px solid @background; border-radius:6px; }
QScrollBar::handle:horizontal:hover { background:@scrollHover; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
QScrollBar::add-page, QScrollBar::sub-page { background:none; }
QSplitter::handle { background:@border; width:1px; height:1px; }
QSplitter::handle:hover { background:@accent; }
QStatusBar { background:@background; border-top:1px solid @border; padding:0 8px; color:@muted; font-size:12px; }
QStatusBar QLabel { color:@muted; font-size:12px; }
QStatusBar QPushButton { min-height:18px; padding:4px 8px; font-size:12px; }
QStatusBar::item { border:0; }
QMenu { background:@panel; color:@text; border:1px solid @hoverBorder; padding:5px; }
QMenu::item { padding:7px 24px 7px 12px; border-radius:4px; }
QMenu::item:selected { background:@selected; color:white; }
QMenu::item:disabled { color:@disabledText; }
QMenu::separator { height:1px; background:@border; margin:4px 8px; }
QToolTip { background:@raised; color:@text; border:1px solid @hoverBorder; padding:6px; }
QWidget#primaryToolbar QPushButton { min-height:24px; padding:9px 14px; font-size:16px; border-radius:8px; }
QPushButton#pauseReadingButton:checked { background:@pausedBackground; border-color:@pausedBorder; color:@pausedText; }
QPushButton#pauseReadingButton:checked:hover { background:@pausedHover; border-color:@pausedBorder; }
QPushButton#pauseReadingButton:focus, QPushButton#pauseReadingButton:checked:focus { border-color:@accent; }
QPushButton#pauseReadingButton:disabled, QPushButton#pauseReadingButton:checked:disabled, QPushButton#pauseReadingButton:checked:disabled:hover { background:@pausedDisabled; color:@muted; border-color:@border; }
QWidget#filterToolbar QComboBox { min-height:24px; padding:8px 28px 8px 12px; font-size:15px; border-radius:8px; }
QWidget#filterToolbar QToolButton { min-height:24px; min-width:24px; padding:8px; border-radius:8px; }
QWidget#filterToolbar QCheckBox { min-height:42px; font-size:15px; }
QWidget#batchToolbar QPushButton { min-height:18px; padding:5px 10px; font-size:14px; color:@secondary; border-radius:6px; }
QWidget#batchToolbar QPushButton:disabled { color:@disabledText; }
QLabel#selectionSummary { min-height:32px; font-size:14px; }
QWidget#topBar QToolButton { min-height:24px; min-width:24px; padding:6px; }
QWidget#viewSegments { background:@raised; border:1px solid @border; border-radius:8px; }
QWidget#viewSegments QToolButton { border:0; background:transparent; }
QWidget#viewSegments QToolButton:checked { background:@selected; }
QWidget#viewSegments QToolButton:focus { border:1px solid @accent; }
QWidget#viewSegments QToolButton:hover { background:@hover; }
QWidget#viewSegments QToolButton:checked:hover { background:@selectedHover; }
QWidget#previewMode { background:@panel; border:1px solid @border; border-radius:6px; }
QPushButton#previewMode2DButton, QPushButton#previewModePanoramaButton { background:transparent; border:1px solid transparent; }
QPushButton#previewMode2DButton:hover, QPushButton#previewModePanoramaButton:hover { background:@hover; }
QPushButton#previewMode2DButton:checked, QPushButton#previewModePanoramaButton:checked { background:@selected; color:white; }
QPushButton#previewMode2DButton:checked:hover, QPushButton#previewModePanoramaButton:checked:hover { background:@selectedHover; color:white; }
QPushButton#previewMode2DButton:focus, QPushButton#previewMode2DButton:checked:focus, QPushButton#previewModePanoramaButton:focus, QPushButton#previewModePanoramaButton:checked:focus { border-color:@accent; }
QPushButton#previewMode2DButton:disabled, QPushButton#previewMode2DButton:checked:disabled, QPushButton#previewMode2DButton:checked:disabled:hover, QPushButton#previewModePanoramaButton:disabled, QPushButton#previewModePanoramaButton:checked:disabled, QPushButton#previewModePanoramaButton:checked:disabled:hover { background:@panel; color:@disabledText; border-color:transparent; }
QWidget#sidebar QLabel#appSubtitle { font-size:14px; }
QWidget#sidebar QLabel#sectionLabel { font-size:15px; }
QTreeView#directoryTree { font-size:15px; }
QPushButton[role="quiet"]:focus, QToolButton[role="quiet"]:focus { border-color:@accent; }
QPushButton[nav="true"]:disabled, QPushButton[nav="true"]:checked:disabled:hover, QPushButton#navigationButton:disabled, QPushButton#navigationButton:checked:disabled:hover, QPushButton#allMaterialsButton:disabled, QPushButton#allMaterialsButton:checked:disabled:hover { background:transparent; color:@muted; border-color:transparent; }
QLineEdit:disabled, QComboBox:disabled, QDoubleSpinBox:disabled, QSpinBox:disabled { color:@muted; background:@panel; border-color:@border; }
QWidget#viewSegments QToolButton:disabled, QWidget#viewSegments QToolButton:checked:disabled, QWidget#viewSegments QToolButton:checked:disabled:hover { background:@panel; border-color:@border; }
QProgressBar { border:0; border-radius:2px; background:@track; min-height:4px; max-height:6px; }
QProgressBar::chunk { background:@accent; border-radius:2px; }
)");
    // Resolve longer state names before their shared prefixes.
    sheet.replace("@accentDisabledBorder",dark?"#3c526d":"#b5c4d6");
    sheet.replace("@disabledBackground",dark?"#292929":"#e5eaf1");
    sheet.replace("@accentDisabledText",dark?"#95aac4":"#607a96");
    sheet.replace("@sliderHandleHover",dark?"#d3e6fc":"#176dcc");
    sheet.replace("@pausedBackground",dark?"#493f2d":"#fff0cb");
    sheet.replace("@errorBackground",dark?"#49333b":"#fff0f0");
    sheet.replace("@indicatorBorder",dark?"#aaaaaa":"#71859e");
    sheet.replace("@selectedBorder",dark?"#717171":"#53647b");
    sheet.replace("@disabledBorder",dark?"#3c3c3c":"#cbd3df");
    sheet.replace("@accentDisabled",dark?"#2b4668":"#d3dfed");
    sheet.replace("@pausedDisabled",dark?"#292929":"#e5eaf1");
    sheet.replace("@selectedHover",ui::SelectionHoverBackground);
    sheet.replace("@disabledText",dark?"#929292":"#748195");
    sheet.replace("@accentBorder",dark?"#509cff":"#176dcc");
    sheet.replace("@dangerBorder",dark?"#85606a":"#c3848b");
    sheet.replace("@sliderHandle",dark?"#a1c9f4":"#347ed4");
    sheet.replace("@scrollHandle",dark?"#666666":"#8799b0");
    sheet.replace("@pausedBorder",dark?"#a38a54":"#b88420");
    sheet.replace("@errorBorder",dark?"#94636c":"#c18086");
    sheet.replace("@hoverBorder",dark?"#707070":"#8699b1");
    sheet.replace("@accentHover",dark?"#176dcc":"#2276d7");
    sheet.replace("@scrollHover",dark?"#969696":"#5e7999");
    sheet.replace("@pausedHover",dark?"#5a4a30":"#ffe4a3");
    sheet.replace("@background",ui::Background);
    sheet.replace("@dangerText",dark?"#ffc0c5":"#922f38");
    sheet.replace("@sliderFill",dark?"#65a8f5":"#327edb");
    sheet.replace("@pausedText",dark?"#ffe1aa":"#654500");
    sheet.replace("@secondary",ui::TextSecondary);
    sheet.replace("@errorText",dark?"#ffd2d5":"#822c32");
    sheet.replace("@selected",ui::SelectionBackground);
    sheet.replace("@pressed",dark?"#454545":"#ccd9e9");
    sheet.replace("@raised",ui::RaisedBackground);
    sheet.replace("@border",ui::BorderColor);
    sheet.replace("@accent",ui::AccentColor);
    sheet.replace("@panel",ui::PanelBackground);
    sheet.replace("@input",ui::InputBackground);
    sheet.replace("@muted",ui::TextMuted);
    sheet.replace("@hover",ui::HoverBackground);
    sheet.replace("@track",dark?"#494949":"#bbc8d9");
    sheet.replace("@text",ui::TextPrimary);
    if(!dark)sheet.replace("chevron-down-light.svg","chevron-down-dark.svg");
    app.setStyleSheet(sheet);
    for(auto *widget:app.allWidgets()){if(auto *combo=qobject_cast<QComboBox*>(widget))styleCombo(combo);widget->update();}
}
}
ThemeMode themeMode() {
    const auto value=QSettings().value("appearance/theme", "dark").toString();
    if(value=="light")return ThemeMode::Light;
    if(value=="system")return ThemeMode::System;
    return ThemeMode::Dark;
}
void setThemeMode(ThemeMode mode) {
    QSettings settings;settings.setValue("appearance/theme",mode==ThemeMode::Light?"light":mode==ThemeMode::System?"system":"dark");settings.sync();
    if(auto *app=qobject_cast<QApplication*>(QCoreApplication::instance()))
        refreshTheme(*app,mode==ThemeMode::System?app->styleHints()->colorScheme():mode==ThemeMode::Light?Qt::ColorScheme::Light:Qt::ColorScheme::Dark);
}
void applyTheme(QApplication &app) {
    // Register the static-library qrc before QSS first resolves arrow assets.
    (void)ui::icon(u"chevron-down");
    if(!app.property("hdrThemeConnected").toBool()){
        app.setProperty("hdrThemeConnected",true);
        app.setStyle(QStyleFactory::create("Fusion"));
        app.installEventFilter(new ComboStyleFilter(&app));
        QFont font=app.font();
#ifdef Q_OS_WIN
        font.setFamilies({QStringLiteral("Microsoft YaHei UI"),QStringLiteral("Microsoft YaHei"),QStringLiteral("Segoe UI")});
#elif defined(Q_OS_MACOS)
        font.setFamilies({QStringLiteral("PingFang SC"),QStringLiteral("Helvetica Neue")});
#endif
        font.setPixelSize(14);font.setLetterSpacing(QFont::AbsoluteSpacing,.25);app.setFont(font);
        QObject::connect(app.styleHints(),&QStyleHints::colorSchemeChanged,&app,[&app](Qt::ColorScheme scheme){if(themeMode()==ThemeMode::System)refreshTheme(app,scheme);});
    }
    const auto mode=themeMode();
    refreshTheme(app,mode==ThemeMode::System?app.styleHints()->colorScheme():mode==ThemeMode::Light?Qt::ColorScheme::Light:Qt::ColorScheme::Dark);
}
}
