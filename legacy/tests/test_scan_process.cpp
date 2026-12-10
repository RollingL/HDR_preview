#include "scan.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <cstdio>

using namespace hdr;

namespace {
int blockScanner() {
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly)) return 1;
    const auto request = QJsonDocument::fromJson(input.readAll()).object();
    const auto paths = request["roots"].toArray();
    if (paths.size() != 1) return 1;
    QFile started(paths.at(0).toString() + "/worker-entered");
    if (!started.open(QIODevice::WriteOnly) || started.write("started") != 7 || !started.flush()) return 1;
    started.close();
    QThread::sleep(30);
    return 1;
}
}

class ScanProcessTests : public QObject {
    Q_OBJECT
private slots:
    void cancellationDiscardsBlockedScanAndAllowsRestart() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        qRegisterMetaType<Entries>();
        ScanService::setWorkerExecutable(QCoreApplication::applicationFilePath());
        const auto resetProgram = qScopeGuard([] { ScanService::setWorkerExecutable({}); });

        ScanService scan;
        QSignalSpy done(&scan, &ScanService::finished), failed(&scan, &ScanService::failed);
        QSignalSpy batches(&scan, &ScanService::batch), unavailable(&scan, &ScanService::unavailableDirectories);
        scan.start({temporary.path()}, {}, {});
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(temporary.filePath("worker-entered")), 4000);
        QVERIFY(scan.busy());
        scan.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 2000);
        QVERIFY(done.front().front().toBool());
        QVERIFY(!scan.busy());
        QVERIFY(failed.isEmpty());
        QVERIFY(batches.isEmpty());
        QVERIFY(unavailable.isEmpty());

        // Retry through the packaged scanner entry point after terminating the blocked child.
        ScanService::setWorkerExecutable({});
        QFile file(temporary.filePath("有效.hdr"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("fixture"), qint64(7));
        file.close();
        scan.start({temporary.path()}, {}, {});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 4000);
        QVERIFY(!done.back().front().toBool());
        QVERIFY(failed.isEmpty());
        QCOMPARE(batches.size(), 1);
        const auto entries = qvariant_cast<Entries>(batches.front().front());
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.front().path, normalizedPath(file.fileName()));
        QCOMPARE(entries.front().version, fileVersion(file.fileName()));
    }

    void stalledScanTimesOutWithoutPublishingUnavailableDirectories() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        ScanService::setWorkerExecutable(QCoreApplication::applicationFilePath());
        const auto resetProgram = qScopeGuard([] { ScanService::setWorkerExecutable({}); });

        ScanService scan;
        scan.setWorkerTimeout(1000);
        QSignalSpy done(&scan, &ScanService::finished), failed(&scan, &ScanService::failed);
        QSignalSpy unavailable(&scan, &ScanService::unavailableDirectories);
        scan.start({temporary.path()}, {}, {});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 3500);
        QVERIFY(done.front().front().toBool());
        QCOMPARE(failed.size(), 1);
        QVERIFY(failed.front().front().toString().contains("无进展"));
        QVERIFY(unavailable.isEmpty());
        QVERIFY(!scan.busy());
    }

    void scanTransfersRequestsAndResultsLargerThanAPipeBuffer() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const auto root = normalizedPath(temporary.path());
        Entries known;
        QStringList paths;
        for (int i = 0; i < 4096; ++i) {
            Entry entry;
            entry.path = root + "/missing-" + QString::number(i) + ".hdr";
            paths.append(entry.path);
            known.append(std::move(entry));
        }
        ScanService scan;
        QSignalSpy done(&scan, &ScanService::finished), failed(&scan, &ScanService::failed);
        QSignalSpy unavailable(&scan, &ScanService::unavailableBatch);
        scan.start({root}, {}, known);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QVERIFY(!done.front().front().toBool());
        QVERIFY(failed.isEmpty());
        QCOMPARE(unavailable.size(), 1);
        QCOMPARE(unavailable.front().front().toStringList(), paths);
        QCOMPARE(unavailable.front().at(1).toString(), QString("missing"));
    }

    void destroyingScannerDoesNotWaitForStalledFilesystem() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        ScanService::setWorkerExecutable(QCoreApplication::applicationFilePath());
        const auto resetProgram = qScopeGuard([] { ScanService::setWorkerExecutable({}); });

        auto scan = std::make_unique<ScanService>();
        scan->start({temporary.path()}, {}, {});
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(temporary.filePath("worker-entered")), 4000);
        QElapsedTimer elapsed;
        elapsed.start();
        scan.reset();
        QVERIFY2(elapsed.elapsed() < 1000, "Scanner destruction waited for its blocked child");
        QCoreApplication::processEvents();
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (app.arguments().size() == 2 && app.arguments().at(1) == "--scan") return blockScanner();
    ScanProcessTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_scan_process.moc"
