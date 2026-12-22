#include "color_signature.h"
#include "image_reader.h"
#include "thumbnail_service.h"
#include "thumbnail_worker.h"
#include <OpenImageIO/imageio.h>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>
#include <cstdio>

using namespace hdr;

namespace {

// Environment variable that makes the worker process of this test misbehave.
constexpr const char *PretendTo = "HDRSHELF_TEST_WORKER";

// Left half bright red, right half dim blue.
void writeImage(const QString &path, int width, int height)
{
    std::vector<float> pixels(size_t(width) * size_t(height) * 3, 0.f);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float *p = pixels.data() + (size_t(y) * size_t(width) + size_t(x)) * 3;
            if (x < width / 2)
                p[0] = 4.f;
            else
                p[2] = 0.5f;
        }
    }
    auto output = OIIO::ImageOutput::create(path.toStdString());
    QVERIFY(output);
    QVERIFY(output->open(path.toStdString(), OIIO::ImageSpec(width, height, 3, OIIO::TypeHalf)));
    QVERIFY(output->write_image(OIIO::TypeFloat, pixels.data()));
    QVERIFY(output->close());
}

Asset assetFor(qint64 id, const QString &path)
{
    Asset asset;
    asset.id = id;
    asset.path = path;
    asset.size = QFileInfo(path).size();
    asset.modified = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    return asset;
}

} // namespace

class ThumbnailTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        ThumbnailService::setWorkerProgram(QCoreApplication::applicationFilePath());
        writeImage(files.filePath("wide.exr"), 3000, 1500);
        writeImage(files.filePath("small.hdr"), 100, 50);
        QFile broken(files.filePath("broken.exr"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("this is not an image");
    }

    void reducedReadAveragesBlocks()
    {
        ImageReader reader;
        ReadError error;
        QVERIFY(reader.open(files.filePath("wide.exr"), 2, &error));
        std::vector<float> pixels;
        int width = 0, height = 0;
        QVERIFY(reader.readReduced(512, &pixels, &width, &height, &error));
        QCOMPARE(width, 500); // 3000 / 6
        QCOMPARE(height, 250);
        const float *left = pixels.data() + (size_t(100) * 500 + 10) * 4;
        const float *right = pixels.data() + (size_t(100) * 500 + 490) * 4;
        QCOMPARE(left[0], 4.f);
        QCOMPARE(left[2], 0.f);
        QCOMPARE(right[2], 0.5f);
        QCOMPARE(right[3], 1.f);
    }

    void smallImagesKeepTheirSize()
    {
        QImage thumbnail;
        SourceInfo info;
        ReadError error;
        QVERIFY(makeThumbnail(files.filePath("small.hdr"), ThumbnailWidth, 2, &thumbnail, &info, &error));
        QCOMPARE(thumbnail.size(), QSize(100, 50));
        QCOMPARE(info.width, 100);
        const QColor left = thumbnail.pixelColor(10, 25);
        QVERIFY(left.red() > 100 && left.blue() < 20);
    }

    void serviceProducesCachesAndReportsFailures()
    {
        QTemporaryDir cache;
        ThumbnailService service(cache.path());
        service.setWorkerCount(2);
        const Asset wide = assetFor(1, files.filePath("wide.exr"));
        const Asset small = assetFor(2, files.filePath("small.hdr"));
        const Asset broken = assetFor(3, files.filePath("broken.exr"));
        QVERIFY(!service.isCached(wide));

        QSignalSpy ready(&service, &ThumbnailService::ready);
        QSignalSpy failed(&service, &ThumbnailService::failed);
        service.request(wide);
        service.request(wide); // duplicate requests collapse
        service.request(broken);
        service.request(small, true);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size() + failed.size(), 3, 30000);
        QCOMPARE(ready.size(), 2);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toLongLong(), 3);
        QCOMPARE(service.pending(), 0);

        QVERIFY(service.isCached(wide));
        const QImage picture(service.cachePath(wide));
        QCOMPARE(picture.size(), QSize(500, 250));
        for (const auto &arguments : ready) {
            if (arguments.at(0).toLongLong() == 1) {
                QCOMPARE(arguments.at(2).toInt(), 3000);
                QCOMPARE(arguments.at(3).toInt(), 1500);
            }
            // Every finished thumbnail brings the picture's colours along.
            QVERIFY(!decodeSignature(arguments.at(5).toString()).isEmpty());
        }

        // A changed file gets a different cache entry.
        Asset changed = wide;
        changed.modified += 1000;
        QVERIFY(service.cachePath(changed) != service.cachePath(wide));
        QVERIFY(!service.isCached(changed));
    }

    void aReplacedFileIsReadAgain()
    {
        QTemporaryDir cache;
        ThumbnailService service(cache.path());
        service.setWorkerCount(1);
        const Asset wide = assetFor(1, files.filePath("wide.exr"));
        const Asset small = assetFor(2, files.filePath("small.hdr"));
        // The same files after they were saved again: other versions, other cache entries.
        Asset wideAgain = wide;
        wideAgain.modified += 1000;
        Asset smallAgain = small;
        smallAgain.modified += 1000;

        QSignalSpy ready(&service, &ThumbnailService::ready);
        QSignalSpy failed(&service, &ThumbnailService::failed);
        service.request(wide);       // handed to the only worker at once
        service.request(small);      // waits
        service.request(wideAgain);  // replaced while being read: read once more afterwards
        service.request(smallAgain); // replaced while waiting: only the new version is read
        service.request(wideAgain);  // asking twice changes nothing
        QTRY_COMPARE_WITH_TIMEOUT(service.pending(), 0, 30000);
        QCOMPARE(failed.size(), 0);
        QCOMPARE(ready.size(), 3);
        QStringList made;
        for (const auto &arguments : ready)
            made.append(arguments.at(1).toString());
        // Every result names the version it is about, so the old one can be told apart.
        QVERIFY(made.contains(service.cachePath(wide)));
        QVERIFY(made.contains(service.cachePath(wideAgain)));
        QVERIFY(made.contains(service.cachePath(smallAgain)));
        QVERIFY(service.isCached(wideAgain));
        QVERIFY(service.isCached(smallAgain));
        QVERIFY(!service.isCached(small));
    }

    void idleWorkersLeaveAndComeBack()
    {
        QTemporaryDir cache;
        ThumbnailService service(cache.path());
        service.setWorkerCount(2);
        service.setIdleTimeout(100);
        QSignalSpy ready(&service, &ThumbnailService::ready);
        QSignalSpy failed(&service, &ThumbnailService::failed);
        service.request(assetFor(1, files.filePath("small.hdr")));
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 30000);
        QTRY_COMPARE_WITH_TIMEOUT(service.runningWorkers(), 0, 10000);
        service.request(assetFor(2, files.filePath("small.hdr")));
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 2, 30000);
        QCOMPARE(failed.size(), 0);
    }

    void failuresTellWhetherTryingAgainMakesSense()
    {
        QTemporaryDir cache;
        ThumbnailService service(cache.path());
        QSignalSpy failed(&service, &ThumbnailService::failed);
        service.request(assetFor(3, files.filePath("broken.exr")));
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 30000);
        QVERIFY(!failed.first().at(3).toBool());
        service.request(assetFor(4, files.filePath("on a drive that is away.exr")));
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 2, 30000);
        QVERIFY(failed.last().at(3).toBool());
    }

    void aFailureNamesTheVersionItIsAbout()
    {
        QTemporaryDir cache;
        ThumbnailService service(cache.path());
        const Asset broken = assetFor(3, files.filePath("broken.exr"));
        QSignalSpy failed(&service, &ThumbnailService::failed);
        service.request(broken);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 30000);
        QCOMPARE(failed.first().at(0).toLongLong(), 3);
        QCOMPARE(failed.first().at(1).toString(), service.cachePath(broken));
    }

    void aWorkerThatCannotStartFailsItsJobs()
    {
        QTemporaryDir cache;
        ThumbnailService::setWorkerProgram(files.filePath("no-such-program"));
        {
            ThumbnailService service(cache.path());
            service.setWorkerCount(1);
            service.setJobTimeout(60);
            QSignalSpy failed(&service, &ThumbnailService::failed);
            service.request(assetFor(1, files.filePath("wide.exr")));
            service.request(assetFor(2, files.filePath("small.hdr")));
            // Nothing stays "being made" for ever, and every job is reported once.
            QTRY_COMPARE_WITH_TIMEOUT(service.pending(), 0, 10000);
            QTest::qWait(300);
            QCOMPARE(failed.size(), 2);
            QCOMPARE(service.pending(), 0);
        }
        ThumbnailService::setWorkerProgram(QCoreApplication::applicationFilePath());
        // With a working program the same requests succeed again.
        ThumbnailService service(cache.path());
        QSignalSpy ready(&service, &ThumbnailService::ready);
        service.request(assetFor(2, files.filePath("small.hdr")));
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 30000);
    }

    void aDriveThatGoesAwayIsNotADamagedFile()
    {
        QTemporaryDir cache;
        qputenv(PretendTo, "break off");
        {
            ThumbnailService service(cache.path());
            QSignalSpy failed(&service, &ThumbnailService::failed);
            service.request(assetFor(1, files.filePath("small.hdr")));
            QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 30000);
            QVERIFY(failed.first().at(3).toBool());
        }
        qputenv(PretendTo, "hang");
        {
            // Worth another try, but not for ever.
            ThumbnailService service(cache.path());
            service.setJobTimeout(300);
            QSignalSpy failed(&service, &ThumbnailService::failed);
            for (int round = 1; round <= 3; ++round) {
                service.request(assetFor(1, files.filePath("small.hdr")));
                QTRY_COMPARE_WITH_TIMEOUT(failed.size(), round, 30000);
                QCOMPARE(failed.last().at(3).toBool(), round < 3);
            }
        }
        qunsetenv(PretendTo);
    }

private:
    QTemporaryDir files;
};

// Stands in for the real worker, for what cannot be brought about at will.
int pretendToWork(const QByteArray &what)
{
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    while (true) {
        const QByteArray line = input.readLine();
        if (line.isEmpty())
            return 0;
        if (what == "hang")
            QThread::sleep(60); // until it is stopped
        const QJsonObject job = QJsonDocument::fromJson(line).object();
        const ReadError error = interruptedError();
        const QJsonObject reply{{"id", job["id"]}, {"ok", false}, {"code", error.code}, {"message", error.message}};
        std::fputs((QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n').constData(), stdout);
        std::fflush(stdout);
    }
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], ThumbnailWorkerSwitch) == 0) {
            QCoreApplication app(argc, argv);
            if (qEnvironmentVariableIsSet(PretendTo))
                return pretendToWork(qgetenv(PretendTo));
            return runThumbnailWorker();
        }
    }
    QCoreApplication app(argc, argv);
    ThumbnailTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_thumbnails.moc"
