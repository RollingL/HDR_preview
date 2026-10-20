#include <QtTest>
#include <QApplication>
#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QListView>
#include <QMutex>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <ShlObj.h>

namespace {
QMutex captureMutex;
struct Capture {QString path;Qt::HANDLE thread=nullptr;int calls=0;bool validArguments=false,comInitialized=false;HRESULT result=S_OK;};
Capture captured;
Capture snapshot(){QMutexLocker lock(&captureMutex);return captured;}
HRESULT WINAPI captureOpen(PCIDLIST_ABSOLUTE item,UINT count,PCUITEMID_CHILD_ARRAY children,DWORD flags) {
    PWSTR path=nullptr;const HRESULT parsed=SHGetNameFromIDList(item,SIGDN_FILESYSPATH,&path);
    ULONG_PTR context=0;const bool initialized=SUCCEEDED(CoGetContextToken(&context));
    QMutexLocker lock(&captureMutex);
    ++captured.calls;captured.thread=QThread::currentThreadId();captured.validArguments=item&&count==0&&children==nullptr&&flags==0;captured.comInitialized=initialized;
    if(SUCCEEDED(parsed))captured.path=QDir::fromNativeSeparators(QString::fromWCharArray(path));
    CoTaskMemFree(path);return FAILED(parsed)?parsed:captured.result;
}
}

// Keep real COM and Shell parsing; replace only the final Explorer window request.
#define SHOpenFolderAndSelectItems captureOpen
#include "../src/file_operations.cpp"
#undef SHOpenFolderAndSelectItems
#include "gallery.h"

using namespace hdr;
class RevealFileTests:public QObject {
    Q_OBJECT
    static QString fixture(const QTemporaryDir &temp,const QString &relative) {
        const auto path=temp.filePath(relative);if(!QDir().mkpath(QFileInfo(path).absolutePath()))return {};
        QFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write("source fixture")!=14)return {};
        file.close();return QFileInfo(path).canonicalFilePath();
    }
private slots:
    void init(){QMutexLocker lock(&captureMutex);captured={};}
    void selectsExactFile_data(){
        QTest::addColumn<QString>("relative");
        QTest::newRow("reported-layout")<<QStringLiteral("Assets/HDR/Dutch Skies 360/DS360_3DWorld_06/DL360_3DWorld_06_Ref.hdr");
        QTest::newRow("unicode-spaces-punctuation")<<QStringLiteral("素材 库/天空, & 夜景/测试 文件, & 01.hdr");
        QTest::newRow("plain")<<QStringLiteral("Assets/HDR/simple.exr");
    }
    void selectsExactFile(){
        QFETCH(QString,relative);QTemporaryDir temp;QVERIFY(temp.isValid());const auto path=fixture(temp,relative);QVERIFY(!path.isEmpty());const auto version=fileVersion(path);
        QVERIFY(revealFile(path));const auto result=snapshot();QCOMPARE(result.calls,1);QVERIFY(result.validArguments);QVERIFY(result.comInitialized);QCOMPARE(result.path,path);QCOMPARE(fileVersion(path),version);
    }
    void missingAndEmptyDoNotOpenExplorer(){
        QTemporaryDir temp;QVERIFY(temp.isValid());QVERIFY(!revealFile({}));QVERIFY(!revealFile(temp.filePath("missing file.hdr")));QCOMPARE(snapshot().calls,0);
    }
    void shellFailureIsReported(){
        QTemporaryDir temp;const auto path=fixture(temp,QStringLiteral("素材/test file.hdr"));QVERIFY(!path.isEmpty());const auto version=fileVersion(path);
        {QMutexLocker lock(&captureMutex);captured.result=E_FAIL;}
        QVERIFY(!revealFile(path));QCOMPARE(snapshot().calls,1);QCOMPARE(fileVersion(path),version);
    }
    void galleryActionUsesWorkerThread(){
        QTemporaryDir temp;const auto path=fixture(temp,QStringLiteral("Assets/HDR/Dutch Skies 360/DS360_3DWorld_06/DL360_3DWorld_06_Ref.hdr"));QVERIFY(!path.isEmpty());
        Catalog catalog(temp.filePath("data"));QVERIFY(catalog.open());Entry entry;entry.path=normalizedPath(path);entry.displayPath=path;entry.version=fileVersion(path);entry.format="hdr";catalog.upsert({entry});
        DecodeService decoder(temp.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *view=window.findChild<QListView*>("galleryView");auto *action=window.findChild<QAction*>("revealFileAction");QVERIFY(view&&action);QTRY_COMPARE(view->model()->rowCount(),1);
        view->selectionModel()->select(view->model()->index(0,0),QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);QVERIFY(action->isEnabled());action->trigger();
        auto *watcher=window.findChild<QFutureWatcher<bool>*>();QVERIFY(watcher);QSignalSpy finished(watcher,&QFutureWatcher<bool>::finished);QTRY_COMPARE_WITH_TIMEOUT(finished.count(),1,10000);
        const auto result=snapshot();QCOMPARE(result.calls,1);QVERIFY(result.thread!=QThread::currentThreadId());QVERIFY(result.validArguments);QVERIFY(result.comInitialized);QCOMPARE(result.path,path);QCOMPARE(fileVersion(path),entry.version);
    }
};
int main(int argc,char **argv){
    QApplication app(argc,argv);QTemporaryDir settings;if(!settings.isValid())return 1;
    app.setOrganizationName("HDRShelfTests");app.setApplicationName("RevealFileTests");QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    RevealFileTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_reveal_file.moc"
