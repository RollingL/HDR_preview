#include "theme.h"
#include "ui_icons.h"
#include "ui_tokens.h"
#include <QApplication>
#include <QStyleHints>
#include <QPushButton>
#include <QComboBox>
#include <QAbstractItemView>
#include <QStyledItemDelegate>
#include <QStandardItemModel>
#include <QFont>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
using namespace hdr;
namespace {
void setScheme(Qt::ColorScheme scheme) {
    auto *hints=QGuiApplication::styleHints();
    hints->setColorScheme(scheme);
    if(hints->colorScheme()!=scheme&&(QGuiApplication::platformName()=="offscreen"||QGuiApplication::platformName()=="minimal")){
        // Headless platform plugins do not implement OS scheme overrides.
        // Exercise the production notification connection directly; native runs
        // below still use the real platform override and resulting notification.
        qInfo("Headless platform ignored the OS scheme override; simulating colorSchemeChanged to exercise the production handler.");
        QVERIFY(QMetaObject::invokeMethod(hints,"colorSchemeChanged",Qt::DirectConnection,Q_ARG(Qt::ColorScheme,scheme)));
    }
}
}
class ThemeTests final : public QObject {
    Q_OBJECT
private slots:
    void followsSchemeWithoutRecreatingIcons() {
        auto *app=qobject_cast<QApplication*>(QCoreApplication::instance());
        applyTheme(*app);
        setThemeMode(ThemeMode::System);
        setScheme(Qt::ColorScheme::Dark);
        QTRY_VERIFY(ui::isDarkTheme());
        const QIcon dynamic=ui::icon(u"plus");
        const QIcon explicitColor=ui::icon(u"plus",QColor("#ff0066"));
        const auto dark=dynamic.pixmap(QSize(32,32),1.,QIcon::Normal).toImage();
        const auto fixed=explicitColor.pixmap(QSize(32,32),1.,QIcon::Normal).toImage();
        const auto disabled=explicitColor.pixmap(QSize(32,32),1.,QIcon::Disabled).toImage();
        QVERIFY(!dark.isNull());
        setScheme(Qt::ColorScheme::Light);
        QTRY_VERIFY(!ui::isDarkTheme());
        QCOMPARE(app->palette().color(QPalette::Window),QColor(ui::Background));
        QVERIFY(app->palette().color(QPalette::Window).lightnessF()>.8);
        QVERIFY(app->palette().color(QPalette::Text).lightnessF()<.3);
        QVERIFY(dynamic.pixmap(QSize(32,32),1.,QIcon::Normal).toImage()!=dark);
        QCOMPARE(explicitColor.pixmap(QSize(32,32),1.,QIcon::Normal).toImage(),fixed);
        QVERIFY(explicitColor.pixmap(QSize(32,32),1.,QIcon::Disabled).toImage()!=disabled);
        setScheme(Qt::ColorScheme::Dark);
        QTRY_VERIFY(ui::isDarkTheme());
        QCOMPARE(dynamic.pixmap(QSize(32,32),1.,QIcon::Normal).toImage(),dark);
    }
    void hierarchyAndReadableTypography() {
        const auto luminance=[](const QColor &color){
            const auto linear=[](double x){return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);};
            return .2126*linear(color.redF())+.7152*linear(color.greenF())+.0722*linear(color.blueF());
        };
        const auto contrast=[&](const QColor &a,const QColor &b){const auto x=luminance(a),y=luminance(b);return (std::max(x,y)+.05)/(std::min(x,y)+.05);};
        QCOMPARE(QApplication::font().pixelSize(),14);
        QCOMPARE(QApplication::font().letterSpacingType(),QFont::AbsoluteSpacing);
        QVERIFY(std::abs(QApplication::font().letterSpacing()-.25)<.01);
        for(auto scheme:{Qt::ColorScheme::Light,Qt::ColorScheme::Dark}){
            setScheme(scheme);QTRY_COMPARE(ui::isDarkTheme(),scheme==Qt::ColorScheme::Dark);
            QVERIFY(QColor(ui::Background)!=QColor(ui::PanelBackground));
            QVERIFY(QColor(ui::Background)!=QColor(ui::InputBackground));
            QVERIFY(contrast(QColor(ui::TextPrimary),QColor(ui::Background))>=4.5);
            QVERIFY(contrast(QColor(ui::TextSecondary),QColor(ui::Background))>=4.5);
            QVERIFY(contrast(QColor(ui::TextMuted),QColor(ui::InputBackground))>=4.5);
            QVERIFY(contrast(Qt::white,QColor(ui::AccentColor))>=4.5);
            QVERIFY(contrast(Qt::white,QColor(ui::SelectionBackground))>=4.5);
            QVERIFY(contrast(Qt::white,QColor(ui::SelectionHoverBackground))>=4.5);
        }
    }
    void pauseStateIsVisibleInBothSchemes() {
        auto *app=qobject_cast<QApplication*>(QCoreApplication::instance());
        QPushButton pause(QStringLiteral("暂停读取"));pause.setObjectName("pauseReadingButton");
        pause.setCheckable(true);pause.resize(180,44);pause.show();
        for(auto scheme:{Qt::ColorScheme::Light,Qt::ColorScheme::Dark}){
            setScheme(scheme);
            QTRY_COMPARE(ui::isDarkTheme(),scheme==Qt::ColorScheme::Dark);
            pause.setEnabled(true);pause.setChecked(false);QCoreApplication::processEvents();
            const auto running=pause.grab().toImage();const auto size=pause.size();
            pause.setChecked(true);QCoreApplication::processEvents();const auto paused=pause.grab().toImage();
            // Interior surface, away from text, icon, border and rounded corners.
            const auto sample=[](const QImage &image){return image.pixelColor(qRound(8*image.devicePixelRatio()),qRound(8*image.devicePixelRatio()));};
            QVERIFY(sample(running)!=sample(paused));QCOMPARE(pause.size(),size);
            pause.setEnabled(false);QCoreApplication::processEvents();
            QVERIFY(sample(pause.grab().toImage())!=sample(paused));
        }
    }
    void comboArrowRemainsVisible() {
        QComboBox combo;combo.addItem(QStringLiteral(" "));combo.resize(180,42);combo.show();
        for(auto scheme:{Qt::ColorScheme::Light,Qt::ColorScheme::Dark}){
            setScheme(scheme);QTRY_COMPARE(ui::isDarkTheme(),scheme==Qt::ColorScheme::Dark);
            QCoreApplication::processEvents();const auto image=combo.grab().toImage();const auto ratio=image.devicePixelRatio();
            const QColor background=image.pixelColor(qRound((combo.width()-18)*ratio),qRound(8*ratio));
            int changed=0;
            for(int y=qRound((combo.height()/2-6)*ratio);y<=qRound((combo.height()/2+6)*ratio);++y)
                for(int x=qRound((combo.width()-21)*ratio);x<=qRound((combo.width()-5)*ratio);++x){
                    const auto pixel=image.pixelColor(x,y);
                    if(std::abs(pixel.red()-background.red())+std::abs(pixel.green()-background.green())+std::abs(pixel.blue()-background.blue())>45)++changed;
                }
            QVERIFY2(changed>5,"The combo arrow must have visible strokes in both themes");
        }
    }
    void comboPopupKeepsNativeSelectionAndTheme() {
        QComboBox combo;combo.addItems({QStringLiteral("名称"),QStringLiteral("不可用"),QStringLiteral("修改时间")});
        auto *model=qobject_cast<QStandardItemModel*>(combo.model());QVERIFY(model);model->item(1)->setEnabled(false);
        combo.resize(180,42);combo.show();combo.ensurePolished();
        QVERIFY(qobject_cast<QStyledItemDelegate*>(combo.itemDelegate()));
        for(auto scheme:{Qt::ColorScheme::Light,Qt::ColorScheme::Dark}){
            setScheme(scheme);QTRY_COMPARE(ui::isDarkTheme(),scheme==Qt::ColorScheme::Dark);
            combo.setEnabled(true);combo.setCurrentIndex(0);combo.setFocus();
            QTest::keyClick(&combo,Qt::Key_Down);QCOMPARE(combo.currentIndex(),2);
            combo.showPopup();QTRY_VERIFY(combo.view()->isVisible());
            const auto capture=qEnvironmentVariable("HDRSHELF_COMBO_SCREENSHOT_DIR");
            if(!capture.isEmpty()) {QDir().mkpath(capture);QTest::qWait(100);const auto name=scheme==Qt::ColorScheme::Dark?"dark":"light";QVERIFY(combo.view()->window()->grab().save(capture+"/popup-"+name+".png"));QVERIFY(combo.grab().save(capture+"/combo-"+name+".png"));}
            const auto row=combo.view()->visualRect(combo.model()->index(0,0));
            QVERIFY(row.height()>=32);QVERIFY(row.height()<=44);
            QCOMPARE(combo.view()->palette().color(QPalette::Highlight),QColor(ui::SelectionBackground));
            QTest::keyClick(combo.view(),Qt::Key_Escape);QTRY_VERIFY(!combo.view()->isVisible());QCOMPARE(combo.currentIndex(),2);
            combo.setEnabled(false);QCoreApplication::processEvents();
            QCOMPARE(combo.palette().color(QPalette::Disabled,QPalette::Text),QColor(ui::TextMuted));
        }
    }
    void preferencesDefaultPersistAndOverrideSystem() {
        auto *app=qobject_cast<QApplication*>(QCoreApplication::instance());
        QSettings().remove("appearance/theme");setScheme(Qt::ColorScheme::Light);applyTheme(*app);
        QCOMPARE(themeMode(),ThemeMode::Dark);QVERIFY(ui::isDarkTheme());
        const QColor background(ui::Background);QCOMPARE(background.red(),background.green());QCOMPARE(background.green(),background.blue());
        setThemeMode(ThemeMode::Light);setScheme(Qt::ColorScheme::Dark);QVERIFY(!ui::isDarkTheme());
        applyTheme(*app);QVERIFY(!ui::isDarkTheme());QCOMPARE(QSettings().value("appearance/theme").toString(),QString("light"));
        setThemeMode(ThemeMode::Dark);setScheme(Qt::ColorScheme::Light);QVERIFY(ui::isDarkTheme());
        setThemeMode(ThemeMode::System);setScheme(Qt::ColorScheme::Light);QVERIFY(!ui::isDarkTheme());
        setScheme(Qt::ColorScheme::Dark);QVERIFY(ui::isDarkTheme());
    }
    void cleanupTestCase() { QGuiApplication::styleHints()->unsetColorScheme(); }
};
int main(int argc,char **argv){QApplication app(argc,argv);app.setOrganizationName("HDRShelfTests");app.setApplicationName("ThemeTests");QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());ThemeTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_theme.moc"
