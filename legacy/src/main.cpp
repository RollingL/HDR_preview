#include "cache_store.h"
#include "reset_store.h"
#include <QSettings>
#include <QProgressDialog>
#include <QCloseEvent>
#include <QDir>
#ifdef HDRSHELF_VISUAL_CAPTURE
#include "visual_capture.h"
#include <QSettings>
#endif
#include "worker.h"
#include "scan.h"
#include "decode.h"
#include "catalog.h"
#include "gallery.h"
#include "duplicate_dialog.h"
#include "theme.h"
#include "single_instance.h"
#include "diagnostics.h"
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QApplication>
#include <QCoreApplication>
#include <QMainWindow>
#include <QPointer>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QSlider>
#include <QFileDialog>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QDateTime>
#include <QFileInfo>
#include <QMessageBox>
#include <QScrollArea>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>
#include <QHBoxLayout>
#include <QFile>
#include <QUrl>
class ResetProgressDialog final : public QProgressDialog {
public:
    using QProgressDialog::QProgressDialog;
    void reject() override {} // Cleanup is already committed; wait for its result.
protected:
    void closeEvent(QCloseEvent *event) override { event->ignore(); }
};
// A deliberately separate Phase 1 probe: it never operates on user artwork.
class ProbeDragButton : public QPushButton {
public:
    QString path;
    explicit ProbeDragButton(QWidget *parent=nullptr):QPushButton("拖动测试文件到资源管理器（复制）",parent) {}
protected:
    void mousePressEvent(QMouseEvent *e) override { start_=e->position().toPoint();QPushButton::mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if((e->buttons()&Qt::LeftButton) && (e->position().toPoint()-start_).manhattanLength()>=QApplication::startDragDistance() && QFile::exists(path)) {
            QDrag drag(this);auto mime=new QMimeData;mime->setUrls({QUrl::fromLocalFile(path)});drag.setMimeData(mime);drag.exec(Qt::CopyAction,Qt::CopyAction);setDown(false);return;
        }
        QPushButton::mouseMoveEvent(e);
    }
private:
    QPoint start_;
};
int main(int argc,char **argv) {
    if(argc==2 && QString::fromLocal8Bit(argv[1])=="--self-test") { QCoreApplication app(argc,argv);return hdr::runPackagedSelfTest(); }
    if(argc==2 && QString::fromLocal8Bit(argv[1])=="--scan") { QCoreApplication app(argc,argv);return hdr::runScanWorker(); }
    if(argc==4 && QString::fromLocal8Bit(argv[1])=="--decode") {
        QCoreApplication app(argc,argv);
        return hdr::runWorker(app.arguments()[2],app.arguments()[3]);
    }
    hdr::configureGraphics();
    QApplication app(argc,argv);
    app.setOrganizationName("HDRShelf"); app.setApplicationName("HDRShelf"); app.setApplicationVersion(QStringLiteral(HDRSHELF_VERSION));
    hdr::ScanService::setWorkerExecutable(QCoreApplication::applicationFilePath());
    qRegisterMetaType<hdr::Entries>(); qRegisterMetaType<hdr::DecodeResult>();
    QTemporaryDir smokeDir;
    const bool smoke=app.arguments().contains("--smoke-test");
    bool resetSmoke=false;
    if(smoke){QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,smokeDir.filePath("settings"));}
#ifdef HDRSHELF_VISUAL_CAPTURE
    const bool visualCapture=smoke&&!qEnvironmentVariableIsEmpty("HDRSHELF_VISUAL_CAPTURE_DIR");
    resetSmoke=smoke&&app.arguments().contains("--reset-smoke-test");
#endif
    hdr::applyTheme(app);
    auto data=smoke?smokeDir.path():QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    hdr::SingleInstance instance;
    QPointer<QWidget> primaryWindow;
    bool activationPending = false;
    auto activateExisting = [&] {
        if (primaryWindow && primaryWindow->isMinimized()) primaryWindow->showNormal();
        auto *target = QApplication::activeModalWidget();
        if (!target) target = primaryWindow.data();
        if (!target) { activationPending = true; return; }
        activationPending = false;
        if (target->isMinimized()) target->showNormal();
        target->show(); target->raise(); target->activateWindow();
    };
    QObject::connect(&instance, &hdr::SingleInstance::activationRequested, &app, activateExisting);
    const auto instanceResult = instance.start(data);
    if (instanceResult == hdr::SingleInstance::Result::AlreadyRunning) return 0;
    if (instanceResult == hdr::SingleInstance::Result::Error) {
        if (smoke) qCritical().noquote() << instance.error();
        else QMessageBox::critical(nullptr, "无法启动 HDR Shelf", instance.error());
        return 1;
    }
    bool resetRequested=false;QStringList resetRoots;
    const int applicationResult=[&]() -> int {
    hdr::Diagnostics diagnostics(data);
    hdr::Catalog catalog(data);
    QObject::connect(&catalog,&hdr::Catalog::failure,&app,[](const QString &error){hdr::Diagnostics::record("索引异常："+error);}); if(!catalog.open()) { if(smoke) qCritical().noquote()<<catalog.error(); else QMessageBox::critical(nullptr,"索引无法打开",catalog.error()); return 1; }
    auto cacheRoot=smoke?data+"/HDRShelf-cache-v1":hdr::CacheStore::rootFor(data);
    QString cacheError;
    if(!hdr::CacheStore::prepare(cacheRoot,&cacheError)) {
        const auto fallback=data+"/HDRShelf-cache-v1";
        if(cacheRoot==fallback || !hdr::CacheStore::prepare(fallback)) {
            if(smoke)qCritical().noquote()<<cacheError;else QMessageBox::critical(nullptr,"缓存无法打开",cacheError);
            return 1;
        }
        QMessageBox::warning(nullptr,"缓存位置不可用",cacheError+"\n本次使用默认缓存位置，可在“缓存设置”中重新选择。");cacheRoot=fallback;
    }
    QString migrationError;
    if(!hdr::CacheStore::migrateLegacy(data,cacheRoot,&migrationError))qWarning().noquote()<<migrationError;
    if(!smoke){QSettings settings;auto roots=settings.value("cache/knownRoots").toStringList();roots<<cacheRoot;roots.removeDuplicates();settings.setValue("cache/knownRoots",roots);}
    hdr::DecodeService decoder(hdr::CacheStore::thumbnails(cacheRoot));
    decoder.trimCache();
    if(resetSmoke){
        const auto source=data+"/library/source.hdr";QDir().mkpath(QFileInfo(source).absolutePath());QFile file(source);if(!file.open(QIODevice::WriteOnly))return 1;file.write("reset fixture source stays");file.close();
        hdr::Entry entry;entry.path=hdr::normalizedPath(source);entry.version=hdr::fileVersion(source);entry.format="hdr";
        catalog.addRoot(QFileInfo(source).absolutePath());catalog.upsert({entry});catalog.setFavorites({entry},true);catalog.recordPreview(entry.path);
        QSettings().setValue("reset-test",true);
    }
    if (!app.arguments().contains("--risk-probe")) {
        hdr::GalleryWindow gallery(catalog,decoder);
        if(resetSmoke)gallery.setReadingPaused(true);
        primaryWindow = &gallery;
        QObject::connect(&gallery,&hdr::GalleryWindow::resetRequested,&app,[&]{
            resetRoots=QSettings().value("cache/knownRoots").toStringList();
            resetRoots<<QFileInfo(gallery.cacheDirectory()).absolutePath();resetRoots.removeDuplicates();
            resetRequested=true;QTimer::singleShot(0,&app,[&app]{app.exit(0);});
        });
        QObject::connect(&gallery,&hdr::GalleryWindow::diagnosticsRequested,&gallery,[&]{
            const auto destination=QFileDialog::getSaveFileName(&gallery,"导出诊断（包含本地路径，分享前请检查）","HDRShelf-diagnostics.txt","文本文件 (*.txt)");
            if(destination.isEmpty())return;
            auto *job=new QFutureWatcher<QString>(&gallery);
            QObject::connect(job,&QFutureWatcher<QString>::finished,&gallery,[job,&gallery]{const auto error=job->result();job->deleteLater();if(error.isEmpty())QMessageBox::information(&gallery,"诊断已导出","已导出版本与错误日志。日志可能包含本地路径，请在分享前检查。");else QMessageBox::warning(&gallery,"导出失败",error);});
            job->setFuture(QtConcurrent::run([destination]{QString error;hdr::Diagnostics::exportReport(destination,&error);return error;}));
        });
        QPointer<hdr::DuplicateDialog> duplicatePage;
        bool closeAfterDuplicates = false;
        QObject::connect(&gallery, &hdr::GalleryWindow::fileOperationsCloseRequested, &gallery, [&] {
            if (duplicatePage) { closeAfterDuplicates = true; duplicatePage->reject(); }
        });
        QObject::connect(&gallery, &hdr::GalleryWindow::duplicatesRequested, &gallery, [&] {
            if (gallery.fileOperationsBusy()) return;
            gallery.setFileOperationsBusy(true);
            auto *page = new hdr::DuplicateDialog(catalog, gallery.cacheDirectory(), &gallery);
            page->setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint);
            page->setWindowModality(Qt::WindowModal);
            duplicatePage = page;
            QObject::connect(page, &QDialog::finished, &gallery, [&, page] {
                duplicatePage.clear();
                page->deleteLater();
                gallery.resetThumbnailScheduling();
                gallery.setFileOperationsBusy(false);
                if (closeAfterDuplicates) QTimer::singleShot(0, &gallery, &QWidget::close);
            });
            page->show();
        });
        gallery.show();
        if (activationPending) activateExisting();
        bool smokeEntered = false, smokeReturning = false;
        if(resetSmoke){
            gallery.setFileOperationsBusy(true);auto *wait=new QTimer(&gallery);wait->setInterval(25);
            QObject::connect(wait,&QTimer::timeout,&gallery,[&gallery,wait]{if(gallery.resetReady()){wait->stop();emit gallery.resetRequested();}});wait->start();
            QTimer::singleShot(10000,&gallery,[&app]{app.exit(1);});
        }
        else if(smoke && app.arguments().contains("--duplicates-smoke-test")) {
            QTimer::singleShot(0, &gallery, &hdr::GalleryWindow::duplicatesRequested);
            auto *check = new QTimer(&gallery);
            check->setInterval(25);
            QObject::connect(check, &QTimer::timeout, &gallery, [&] {
                if (smokeReturning) {
                    if (duplicatePage) return;
                    // Closing the main window is expected to hide the gallery.
                    // Let lastWindowClosed quit normally and verify after exec;
                    // a timer racing that event must not demand a visible window.
                    if (app.arguments().contains("--close-mainwindow")) return;
                    const bool returned = gallery.centralWidget()->isVisible() && !gallery.fileOperationsBusy();
                    app.exit(smokeEntered && returned ? 0 : 1);
                } else if (duplicatePage && !duplicatePage->busy()) {
                    smokeEntered = duplicatePage->isWindow() && duplicatePage->isVisible() && gallery.centralWidget()->isVisible() && gallery.fileOperationsBusy();
                    smokeReturning = true;
                    if (app.arguments().contains("--close-mainwindow")) {
                        if (!smokeEntered) { app.exit(1); return; }
                        gallery.close();
                    } else duplicatePage->reject();
                }
            });
            check->start();
            QTimer::singleShot(10000, &app, [&app] { app.exit(1); });
        }
#ifdef HDRSHELF_VISUAL_CAPTURE
        else if(visualCapture) hdr::installVisualCapture(app,gallery,catalog,decoder,smokeDir.path());
#endif
        else if(smoke) QTimer::singleShot(250,&app,&QCoreApplication::quit);
        const int result=app.exec();
        if(smoke&&app.arguments().contains("--duplicates-smoke-test")&&app.arguments().contains("--close-mainwindow"))
            return result==0&&smokeEntered&&smokeReturning&&!duplicatePage&&!gallery.isVisible()&&!gallery.fileOperationsBusy()?0:1;
        return result;
    }
    QMainWindow window; window.setWindowTitle("HDR Shelf · Phase 1 风险原型"); window.resize(1100,760);
    auto central=new QWidget; auto layout=new QVBoxLayout(central);
    auto title=new QLabel("HDR Shelf   /   HDR 素材预览"); title->setStyleSheet("font-size:24px;font-weight:600;padding:16px"); layout->addWidget(title);
    auto open=new QPushButton("打开 HDR / EXR 样本"); layout->addWidget(open);
    auto info=new QLabel("Phase 1：验证本机图像解码、普通屏幕显示和独立进程恢复。"); info->setWordWrap(true); layout->addWidget(info);
    auto scroll=new QScrollArea; auto image=new QLabel; image->setAlignment(Qt::AlignCenter); scroll->setWidget(image); scroll->setWidgetResizable(true); layout->addWidget(scroll,1);
    auto exposure=new QSlider(Qt::Horizontal); exposure->setRange(-100,100); layout->addWidget(new QLabel("曝光 −10 EV 至 +10 EV")); layout->addWidget(exposure);
    QTemporaryDir fileProbe;
    auto probeInfo=new QLabel("Phase 1 文件操作验证：只操作本程序生成的临时文本文件。");probeInfo->setWordWrap(true);layout->addWidget(probeInfo);
    auto probes=new QHBoxLayout;auto createProbe=new QPushButton("生成测试文件");auto dragProbe=new ProbeDragButton;auto trashProbe=new QPushButton("测试移入回收站");
    dragProbe->path=fileProbe.filePath("hdrshelf-file-operation-probe.txt");probes->addWidget(createProbe);probes->addWidget(dragProbe);probes->addWidget(trashProbe);layout->addLayout(probes);
    QObject::connect(createProbe,&QPushButton::clicked,&window,[&]{
        QFile f(dragProbe->path);if(!f.open(QIODevice::WriteOnly)){probeInfo->setText(f.errorString());return;}
        f.write("HDR Shelf native file-operation probe. Safe to remove.\n");f.close();probeInfo->setText("测试文件："+dragProbe->path+"\n拖出时仅允许复制，随后可验证移入回收站。");
    });
    QObject::connect(trashProbe,&QPushButton::clicked,&window,[&]{
        if(!QFile::exists(dragProbe->path)){probeInfo->setText("请先生成测试文件。");return;}
        QFile f(dragProbe->path);
        if(f.moveToTrash()) probeInfo->setText("测试文件已移入回收站。可在回收站检查；图像原文件未参与此测试。");
        else probeInfo->setText("无法移入回收站，文件保留在原处："+f.errorString());
    });
    window.setCentralWidget(central);
    std::shared_ptr<hdr::FloatImage> current;
    auto update=[&]{if(current) image->setPixmap(QPixmap::fromImage(hdr::toneMap(*current,exposure->value()/10.,true)));};
    QObject::connect(exposure,&QSlider::valueChanged,&window,update);
    QObject::connect(open,&QPushButton::clicked,&window,[&]{
        auto path=QFileDialog::getOpenFileName(&window,"打开样本",{},"HDR / EXR (*.hdr *.HDR *.exr *.EXR)"); if(path.isEmpty()) return;
        current.reset(); image->clear();
        hdr::Entry e; e.path=hdr::normalizedPath(path); e.version=hdr::fileVersion(e.path); info->setText("正在独立进程解码…"); decoder.request(e,true);
    });
    QObject::connect(&decoder,&hdr::DecodeService::ready,&window,[&](const hdr::DecodeResult &r){
        if(!r.error.isEmpty()) {info->setText(r.code+"："+r.error);return;}
        current=r.image; exposure->setValue(0);update();
        info->setText(QString("%1 × %2 · %3\n%4").arg(r.metadata["width"].toInt()).arg(r.metadata["height"].toInt()).arg(r.metadata["color"].toString(),r.path));
    });
    primaryWindow = &window;
    window.show();
    if (activationPending) activateExisting();
    if(smoke) QTimer::singleShot(250,&app,&QCoreApplication::quit);
    return app.exec();
    }(); // Destroy gallery, readers, catalog and diagnostics before removing data.
    if(!resetRequested)return applicationResult;
    app.setQuitOnLastWindowClosed(false);
    ResetProgressDialog progress("正在清理应用数据和缓存…",QString(),0,0);
    progress.setWindowTitle("完全重置软件");progress.setCancelButton(nullptr);progress.setMinimumDuration(0);progress.setAutoClose(false);
    QFutureWatcher<QString> cleanup;
    QObject::connect(&cleanup,&QFutureWatcher<QString>::finished,&app,[&app]{app.exit(0);});
    QTimer::singleShot(0,&app,[&]{cleanup.setFuture(QtConcurrent::run([data,resetRoots]{QString error;hdr::ResetStore::clear(data,resetRoots,&error);return error;}));});
    progress.show();app.exec();progress.hide();
    QString error=cleanup.result();
    if(error.isEmpty()){QSettings settings;settings.clear();settings.sync();if(settings.status()!=QSettings::NoError)error="设置未能清除，请检查应用设置的写入权限。";}
    if(resetSmoke){
        if(!error.isEmpty()){qCritical().noquote()<<error;return 1;}
        QFile source(data+"/library/source.hdr");if(!source.open(QIODevice::ReadOnly)||source.readAll()!="reset fixture source stays")return 1;
        for(const auto *name:{"catalog.sqlite","favorites.json","recent-previews.json","logs/session.log"})if(QFile::exists(data+"/"+name))return 1;
        if(!QSettings().allKeys().isEmpty())return 1;
        hdr::Catalog fresh(data);return fresh.open()&&fresh.roots().isEmpty()&&fresh.entries().isEmpty()&&fresh.recentPaths().isEmpty()?0:1;
    }
    if(error.isEmpty())QMessageBox::information(nullptr,"重置完成","应用数据和已记录位置的缓存已清除，源素材保留。软件即将退出，下次启动为初始状态。");
    else QMessageBox::warning(nullptr,"重置未完成","部分内容可能已清理，尚未恢复初始状态。软件即将退出，请排除问题后重新打开重试。\n\n"+error);
    return error.isEmpty()?0:1;
}
