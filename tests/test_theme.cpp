#include "theme.h"
#include "ui_icons.h"
#include "ui_tokens.h"
#include <QApplication>
#include <QStyleHints>
#include <QPushButton>
#include <QComboBox>
#include <QtTest>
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
    void cleanupTestCase() { QGuiApplication::styleHints()->unsetColorScheme(); }
};
int main(int argc,char **argv){QApplication app(argc,argv);ThemeTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_theme.moc"
