#include "combo_popup.h"
#include "theme.h"
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QFrame>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStyleHints>
#include <QVBoxLayout>
#include <QtTest>
#include <QSettings>
#include <QTemporaryDir>
using namespace hdr;
class ComboPopupTests final:public QObject {
    Q_OBJECT
private slots:
    void frameMaskAndSelection(){
        QWidget host;QVBoxLayout layout(&host);QComboBox combo;layout.addWidget(&combo);
        combo.addItems({"First","Disabled","Third"});
        auto *model=qobject_cast<QStandardItemModel*>(combo.model());QVERIFY(model);model->item(1)->setEnabled(false);
        setupComboPopup(&combo);setupComboPopup(&combo);host.resize(280,100);host.show();
        for(auto value:{Qt::ColorScheme::Dark,Qt::ColorScheme::Light}){
            setThemeMode(value==Qt::ColorScheme::Dark?ThemeMode::Dark:ThemeMode::Light);combo.setCurrentIndex(0);combo.showPopup();
            auto *popup=combo.view()->window();QTRY_VERIFY(popup->isVisible());
            auto *frame=qobject_cast<QFrame*>(popup);QVERIFY(frame);QCOMPARE(frame->frameShape(),QFrame::NoFrame);
            QVERIFY(popup->windowFlags().testFlag(Qt::Popup));
            QVERIFY(popup->windowFlags().testFlag(Qt::FramelessWindowHint));
            QVERIFY(popup->windowFlags().testFlag(Qt::NoDropShadowWindowHint));
            QVERIFY(popup->testAttribute(Qt::WA_TranslucentBackground));
            QTRY_VERIFY(!popup->mask().isEmpty());
            QVERIFY(!popup->mask().contains(QPoint(0,0)));QVERIFY(popup->mask().contains(popup->rect().center()));
            QTest::keyClick(combo.view(),Qt::Key_Down);QTest::keyClick(combo.view(),Qt::Key_Return);
            QTRY_VERIFY(!popup->isVisible());QCOMPARE(combo.currentIndex(),2);
            combo.showPopup();QTRY_VERIFY(popup->isVisible());QTest::keyClick(combo.view(),Qt::Key_Escape);
            QTRY_VERIFY(!popup->isVisible());QCOMPARE(combo.currentIndex(),2);
        }
    }
    void scrollAndResizePreserveRoundedWindow(){
        QWidget host;QVBoxLayout layout(&host);QComboBox combo;layout.addWidget(&combo);
        for(int i=0;i<80;++i)combo.addItem(QStringLiteral("Material %1").arg(i));
        combo.setMaxVisibleItems(7);setupComboPopup(&combo);host.resize(280,100);host.show();combo.showPopup();
        auto *view=combo.view();auto *popup=view->window();QTRY_VERIFY(popup->isVisible());
        QVERIFY(view->verticalScrollBar()->maximum()>0);
        view->setCurrentIndex(combo.model()->index(79,0));view->scrollTo(view->currentIndex());
        QVERIFY(view->verticalScrollBar()->value()>0);
        popup->resize(popup->width()+70,popup->height()+10);
        QTRY_VERIFY(popup->mask().contains(popup->rect().center()));
        QTRY_VERIFY(!popup->mask().contains(QPoint(popup->width()-1,0)));
        QTest::keyClick(view,Qt::Key_Return);QTRY_VERIFY(!popup->isVisible());QCOMPARE(combo.currentIndex(),79);
    }
    void cleanupTestCase(){QGuiApplication::styleHints()->unsetColorScheme();}
};
int main(int argc,char **argv){QApplication app(argc,argv);app.setOrganizationName("HDRShelfTests");app.setApplicationName("ComboPopupTests");QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());applyTheme(app);ComboPopupTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_combo_popup.moc"
