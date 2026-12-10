#include "decode.h"
#include "gpu_view.h"
#include "preview.h"
#include "theme.h"
#include "worker.h"
#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <algorithm>

using namespace hdr;

int main(int argc,char **argv) {
    if(argc==4&&QString::fromLocal8Bit(argv[1])=="--decode") {
        QCoreApplication app(argc,argv);
        return runWorker(app.arguments()[2],app.arguments()[3]);
    }
    configureGraphics();QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    const auto fail=[](const QString &message){qCritical().noquote()<<message;return 1;};
    if(app.arguments().size()!=2)return fail("Usage: hdr_preview_benchmark <existing HDR/EXR fixture>");
    if(QApplication::platformName()!="cocoa")return fail("Preview benchmark requires native Cocoa; CPU/offscreen results are not accepted.");
    QTemporaryDir temp;if(!temp.isValid())return fail("Cannot create temporary benchmark storage.");
    app.setOrganizationName("HDRShelfBenchmark");app.setApplicationName("PreviewBenchmark");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
    applyTheme(app);
    Entry entry;entry.path=normalizedPath(app.arguments()[1]);entry.version=fileVersion(entry.path);
    if(entry.version.isEmpty()||!QFileInfo(entry.path).isFile())return fail("Fixture is not an accessible regular file.");
    QTextStream output(stdout);
    for(int round=0;round<6;++round) {
        QEventLoop loop;QTimer heartbeat,watchdog;QElapsedTimer elapsed;
        QString error;QSize expected;bool displayed=false;double completedMs=0,decodedMs=0,maxGapMs=0,lastBeatMs=0;
        const auto beat=[&]{const double now=elapsed.nsecsElapsed()/1000000.;maxGapMs=std::max(maxGapMs,now-lastBeatMs);lastBeatMs=now;};
        heartbeat.setInterval(10);heartbeat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&heartbeat,&QTimer::timeout,&loop,beat);
        watchdog.setSingleShot(true);watchdog.setInterval(120000);
        QObject::connect(&watchdog,&QTimer::timeout,&loop,[&]{error="Preview did not complete within 120 seconds.";loop.quit();});
        elapsed.start();heartbeat.start();watchdog.start();
        PreviewDialog dialog({entry},0,temp.filePath("cache"));dialog.setFixedSize(1280,800);
        auto *decoder=dialog.findChild<DecodeService*>();auto *gpu=dialog.findChild<GpuImageView*>();
        if(!decoder||!gpu)return fail("Native GPU preview was not created; refusing a CPU fallback measurement.");
        QObject::connect(decoder,&DecodeService::ready,&loop,[&](const DecodeResult &result){decodedMs=elapsed.nsecsElapsed()/1000000.;expected=QSize(result.metadata["width"].toInt(),result.metadata["height"].toInt());});
        QObject::connect(gpu,&GpuImageView::failed,&loop,[&](const QString &reason){error="GPU fallback: "+reason;loop.quit();});
        QObject::connect(&dialog,&PreviewDialog::previewError,&loop,[&](const QString &reason){error=reason;loop.quit();});
        QObject::connect(&dialog,&PreviewDialog::imageDisplayed,&loop,[&](int index){
            if(index!=0||dialog.renderBusy())return;
            completedMs=elapsed.nsecsElapsed()/1000000.;beat();displayed=true;loop.quit();
        });
        dialog.show();if(error.isEmpty()&&!displayed)loop.exec();heartbeat.stop();watchdog.stop();
        if(!error.isEmpty())return fail(error);
        if(!displayed||!gpu->isValid()||!gpu->isVisible()||gpu->textureUploads()!=1)
            return fail("Preview did not finish through a valid GPU with one original-image upload.");
        if(expected.isEmpty()||dialog.displayedRegion()!=QRect(QPoint(),expected))return fail("Displayed dimensions do not match decoded source metadata.");
        if(fileVersion(entry.path)!=entry.version)return fail("Fixture changed during the benchmark.");
        const QJsonObject result{{"round",round},{"warmup",round==0},{"previewMs",completedMs},{"decodedMs",decodedMs},{"displayAfterDecodeMs",completedMs-decodedMs},{"heartbeatMaxGapMs",maxGapMs},
            {"width",expected.width()},{"height",expected.height()},{"windowWidth",dialog.width()},{"windowHeight",dialog.height()},
            {"devicePixelRatio",dialog.devicePixelRatioF()},{"platform",QApplication::platformName()},{"renderer","GPU"}};
        output<<QJsonDocument(result).toJson(QJsonDocument::Compact)<<'\n';output.flush();
    }
    return 0;
}
