#include "duplicates.h"
#include <filesystem>
#include "file_operations.h"
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>

using namespace hdr;

namespace {

void write(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Large enough that the first and last sampled parts do not cover it all.
QByteArray bigContent(char fill, char middle = 0)
{
    QByteArray content(900 * 1024, fill);
    if (middle)
        content[450 * 1024] = middle;
    return content;
}

} // namespace

class FilesTest : public QObject {
    Q_OBJECT
private slots:
    void identicalComparesEveryByte()
    {
        QTemporaryDir dir;
        const std::atomic_bool cancelled{false};
        write(dir.filePath("a"), bigContent('x'));
        write(dir.filePath("b"), bigContent('x'));
        write(dir.filePath("c"), bigContent('x', 'y'));
        write(dir.filePath("d"), "short");
        QVERIFY(filesIdentical(dir.filePath("a"), dir.filePath("b"), cancelled));
        QVERIFY(!filesIdentical(dir.filePath("a"), dir.filePath("c"), cancelled));
        QVERIFY(!filesIdentical(dir.filePath("a"), dir.filePath("d"), cancelled));
        QVERIFY(!filesIdentical(dir.filePath("a"), dir.filePath("missing"), cancelled));
    }

    void copyNeverOverwrites()
    {
        QTemporaryDir dir;
        const std::atomic_bool cancelled{false};
        const QString source = dir.filePath("from/sky.hdr");
        const QString target = dir.filePath("to");
        write(source, "original");

        CopyResult result = copyInto(source, target, cancelled);
        QCOMPARE(result.outcome, CopyOutcome::Copied);
        QCOMPARE(read(dir.filePath("to/sky.hdr")), QByteArray("original"));

        // The same file again: nothing new is written.
        result = copyInto(source, target, cancelled);
        QCOMPARE(result.outcome, CopyOutcome::AlreadyThere);
        QCOMPARE(QDir(target).entryList(QDir::Files).size(), 1);

        // A different file under the same name: both are kept.
        write(source, "changed!");
        result = copyInto(source, target, cancelled);
        QCOMPARE(result.outcome, CopyOutcome::Copied);
        QCOMPARE(QFileInfo(result.target).fileName(), QString("sky (2).hdr"));
        QCOMPARE(read(dir.filePath("to/sky.hdr")), QByteArray("original"));
        QCOMPARE(read(result.target), QByteArray("changed!"));
        QVERIFY(QFile::exists(source));
        QVERIFY(QDir(target).entryList({"*.part"}).isEmpty());
    }

    void copyKeepsTheTimeAndReportsProgress()
    {
        QTemporaryDir dir;
        const std::atomic_bool cancelled{false};
        const QString source = dir.filePath("from/sky.hdr");
        write(source, QByteArray(20'000'000, 'x'));
        const QDateTime changed(QDate(2021, 5, 6), QTime(7, 8, 9), QTimeZone::UTC);
        {
            QFile file(source);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(changed, QFileDevice::FileModificationTime));
        }
        // What an interrupted copy has left behind is not in the way.
        write(dir.filePath("to/sky.hdr.part"), "half");
        QVector<qint64> steps;
        const CopyResult result = copyInto(source, dir.filePath("to"), cancelled, [&](qint64 bytes) { steps.append(bytes); });
        QCOMPARE(result.outcome, CopyOutcome::Copied);
        QCOMPARE(QFileInfo(result.target).lastModified(QTimeZone::UTC), changed);
        QVERIFY(steps.size() > 1);
        QVERIFY(std::is_sorted(steps.begin(), steps.end()));
        QCOMPARE(steps.last(), 20'000'000);
    }

    void copyReportsFailuresAndCancelling()
    {
        QTemporaryDir dir;
        const std::atomic_bool cancelled{false};
        QCOMPARE(copyInto(dir.filePath("missing.hdr"), dir.filePath("to"), cancelled).outcome, CopyOutcome::Failed);

        write(dir.filePath("a.hdr"), "data");
        const std::atomic_bool stop{true};
        QCOMPARE(copyInto(dir.filePath("a.hdr"), dir.filePath("to"), stop).outcome, CopyOutcome::Cancelled);
        QVERIFY(QDir(dir.filePath("to")).entryList(QDir::Files).isEmpty());
    }

    void sameFileUnderTwoPathsIsNotADuplicate()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("real");
        write(dir.filePath("real/a.hdr"), QByteArray(5000, 'x'));
        write(dir.filePath("real/copy.hdr"), QByteArray(5000, 'x'));
        std::error_code error;
        std::filesystem::create_directory_symlink(dir.filePath("real").toStdU16String(),
                                                  dir.filePath("alias").toStdU16String(), error);
        if (error)
            QSKIP("Cannot create a folder link here");

        QCOMPARE(sameFile(dir.filePath("real/a.hdr"), dir.filePath("alias/a.hdr")), SameFile::Yes);
        QCOMPARE(sameFile(dir.filePath("real/a.hdr"), dir.filePath("real/copy.hdr")), SameFile::No);
        QCOMPARE(sameFile(dir.filePath("real/a.hdr"), dir.filePath("real/gone.hdr")), SameFile::Unknown);

        // Only one file, seen through two paths: nothing to clean up.
        std::atomic_bool cancelled{false};
        DuplicateReport report = findDuplicates({{1, dir.filePath("real/a.hdr"), 0}, {2, dir.filePath("alias/a.hdr"), 0}},
                                                cancelled);
        QVERIFY(report.groups.isEmpty());
        QCOMPARE(report.aliases.size(), 1);

        // A real copy next to it is still found, and the alias stays out of the group.
        report = findDuplicates({{1, dir.filePath("real/a.hdr"), 0},
                                 {2, dir.filePath("alias/a.hdr"), 0},
                                 {3, dir.filePath("real/copy.hdr"), 0},
                                 {4, dir.filePath("alias/copy.hdr"), 0}},
                                cancelled);
        QCOMPARE(report.groups.size(), 1);
        QCOMPARE(report.groups.first().files.size(), 2);
        QCOMPARE(report.aliases.size(), 2);
        QCOMPARE(sameFile(report.groups.first().files[0].path, report.groups.first().files[1].path), SameFile::No);
    }

    void duplicatesNeedIdenticalBytes()
    {
        QTemporaryDir dir;
        const std::atomic_bool cancelled{false};
        write(dir.filePath("a.exr"), bigContent('x'));
        write(dir.filePath("sub/b.exr"), bigContent('x'));
        write(dir.filePath("c.exr"), bigContent('x', 'y')); // same size, same start and end
        write(dir.filePath("d.exr"), bigContent('z'));      // same size only
        write(dir.filePath("e.hdr"), "small");
        write(dir.filePath("f.hdr"), "small");
        write(dir.filePath("g.hdr"), "other");
        QVector<FileEntry> files;
        qint64 id = 1;
        for (const char *name : {"a.exr", "sub/b.exr", "c.exr", "d.exr", "e.hdr", "f.hdr", "g.hdr", "gone.hdr"})
            files.append({id++, dir.filePath(name), 0});

        double lastProgress = 0;
        const DuplicateReport report = findDuplicates(files, cancelled, [&](double done) { lastProgress = done; });
        QVERIFY(!report.cancelled);
        QCOMPARE(report.groups.size(), 2);
        QCOMPARE(report.groups[0].files.size(), 2); // the big pair comes first
        QCOMPARE(report.groups[0].files[0].id, 1);
        QCOMPARE(report.groups[0].files[1].id, 2);
        QCOMPARE(report.groups[1].files.size(), 2);
        QCOMPARE(report.groups[1].files[0].id, 5);
        QVERIFY(lastProgress > 0);

        const std::atomic_bool stop{true};
        QVERIFY(findDuplicates(files, stop).cancelled);
    }

    void goneIsNotTheSameAsOutOfReach()
    {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).absoluteFilePath("drive");
        write(root + "/skies/a.hdr", "a");
        QCOMPARE(presenceOf(root + "/skies/a.hdr", root), Presence::There);
        QCOMPARE(presenceOf(root + "/skies/b.hdr", root), Presence::Gone);
        QCOMPARE(presenceOf(root + "/no folder/deep/b.hdr", root), Presence::Gone);
        // The whole library folder is missing: a drive that is not connected.
        QVERIFY(QDir().rename(root, root + " elsewhere"));
        QCOMPARE(presenceOf(root + "/skies/a.hdr", root), Presence::OutOfReach);
        QCOMPARE(presenceOf("Q:/skies/a.hdr", "Q:/"), Presence::OutOfReach);
        QCOMPARE(presenceOf(root + " elsewhere/skies/b.hdr", {}), Presence::OutOfReach);
    }

    void trashTakesOnlyPlainFiles()
    {
        // A catalogue entry can outlive its image; a folder or a link of the
        // same name may sit there now. Nothing here reaches the recycle bin.
        QTemporaryDir dir;
        const QString folder = dir.filePath("x.hdr");
        write(folder + "/unrelated.txt", "keep me");
        QString error;
        QVERIFY(!isPlainFile(folder));
        QVERIFY(!moveToTrash(folder, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(read(folder + "/unrelated.txt"), QByteArray("keep me"));

        write(dir.filePath("real.hdr"), "image");
        QVERIFY(isPlainFile(dir.filePath("real.hdr")));
        QVERIFY(!isPlainFile(dir.filePath("nothing.hdr")));
        std::error_code failed;
        std::filesystem::create_symlink(dir.filePath("real.hdr").toStdU16String(),
                                        dir.filePath("link.hdr").toStdU16String(), failed);
        if (!failed) {
            QVERIFY(!isPlainFile(dir.filePath("link.hdr")));
            QVERIFY(!moveToTrash(dir.filePath("link.hdr"), &error));
            QVERIFY(QFileInfo(dir.filePath("link.hdr")).isSymLink());
        }
        QCOMPARE(read(dir.filePath("real.hdr")), QByteArray("image"));
    }

    void trashKeepsTheFileRecoverable()
    {
        // Only on build servers: a developer's own recycle bin is left alone.
        if (!qEnvironmentVariableIsSet("CI"))
            QSKIP("runs on CI only");
        QTemporaryDir dir;
        const QString path = dir.filePath("hdrshelf-test-delete-me.hdr");
        write(path, "x");
        QString error;
        QVERIFY2(moveToTrash(path, &error), qPrintable(error));
        QVERIFY(!QFile::exists(path));
        QVERIFY(!moveToTrash(path, &error)); // already gone
    }
};

QTEST_GUILESS_MAIN(FilesTest)
#include "test_files.moc"
