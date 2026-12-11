#include "app_controller.h"
#include "file_controller.h"
#include "self_test.h"
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <functional>

namespace hdr {

namespace {

bool waitUntil(const std::function<bool()> &condition, int timeoutMs = 20000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QEventLoop loop;
        QTimer::singleShot(20, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return true;
}

void writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(contents);
}

QStringList names(const QVariantList &rows)
{
    QStringList list;
    for (const QVariant &row : rows)
        list.append(QString(row.toMap().value("depth").toInt(), ' ') + row.toMap().value("name").toString());
    return list;
}

} // namespace

// The library actions behind the sidebar and the settings, on scratch data:
// the folder tree, excluded sub-folders, the shared folder, duplicates,
// "favourites only", moving the data folder and clearing everything.
int runControllerSelfTest(QGuiApplication &)
{
    QTextStream out(stdout);
    int failures = 0;
    const auto check = [&](bool ok, const char *what) {
        out << (ok ? "ok    " : "FAIL  ") << what << '\n';
        out.flush();
        failures += !ok;
    };

    QTemporaryDir data, material, sharedDir, elsewhere;
    qputenv("HDRSHELF_SETTINGS_FILE", QDir(elsewhere.path()).filePath("location.ini").toUtf8());
    const QString root = normalizedPath(material.path());
    // Not real images: only names, folders and contents matter here.
    writeFile(root + "/a/x.hdr", "same contents");
    writeFile(root + "/a/b/y.hdr", "y");
    writeFile(root + "/c/z.hdr", "z");
    writeFile(sharedDir.filePath("x_copy.hdr"), "same contents");

    AppController app(data.path());
    FileController files(&app);
    check(app.addFolder(QUrl::fromLocalFile(root)), "a folder can be added");
    check(waitUntil([&] { return app.totalCount() == 3; }), "its three files are found");

    // --- Folder tree ---
    check(app.folders().size() == 1 && app.folders().first().toMap().value("expandable").toBool(),
          "a closed folder shows as one row that can be opened");
    app.toggleFolder(root);
    check(names(app.folders()) == QStringList({QDir::toNativeSeparators(root), " a", " c"}), "opened, it lists its sub-folders");
    app.toggleFolder(root + "/a");
    check(names(app.folders()).contains("  b"), "sub-folders open in turn");
    check(app.folders().at(1).toMap().value("count").toInt() == 2, "a sub-folder counts what lies below it");

    // --- Excluding a sub-folder ---
    app.excludeFolder(root + "/a/b");
    check(app.totalCount() == 2 && app.assetIdForPath(root + "/a/b/y.hdr") == 0, "excluding a sub-folder drops its assets");
    app.rescanAll();
    waitUntil([&] { return !app.busy(); });
    check(app.totalCount() == 2, "a rescan does not bring them back");
    check(QFile::exists(root + "/a/b/y.hdr"), "the excluded file itself is untouched");
    app.excludeFolder(root);
    check(app.excludedFolders().size() == 1, "a whole library folder cannot be excluded");
    app.includeFolder(root + "/a/b");
    check(waitUntil([&] { return app.totalCount() == 3; }), "including it again brings them back");

    // --- Shared folder ---
    files.setSharedFolder(QUrl::fromLocalFile(sharedDir.path()));
    check(waitUntil([&] { return app.totalCount() == 4; }), "the shared folder's files are in the library");
    const QVariantList listed = app.folders();
    check(listed.first().toMap().value("path").toString() == root
              && std::none_of(listed.begin(), listed.end(), [&](const QVariant &row) {
                     return row.toMap().value("path").toString() == files.sharedFolder();
                 }),
          "but it is not listed among the folders");

    // --- Duplicates ---
    files.findDuplicates();
    check(waitUntil([&] { return !files.busy(); }) && files.duplicateGroups().isEmpty(),
          "a copy in the shared folder is not a duplicate");
    writeFile(root + "/c/x_again.hdr", "same contents");
    app.rescanAll();
    check(waitUntil([&] { return app.totalCount() == 5; }), "a new file is picked up");
    files.findDuplicates();
    waitUntil([&] { return !files.busy(); });
    const QVariantList groups = files.duplicateGroups();
    check(groups.size() == 1 && groups.first().toMap().value("files").toList().size() == 2,
          "two copies inside the library are a duplicate");
    check(groups.size() == 1
              && groups.first().toMap().value("files").toList().first().toMap().value("id").toLongLong() != 0,
          "duplicate entries carry the asset to preview");
    files.clearDuplicates();

    files.clearSharedFolder();
    check(files.sharedFolder().isEmpty() && app.totalCount() == 4, "giving up the shared folder removes it from the library");

    // --- Favourites only ---
    app.setFavorite(app.assetIdForPath(root + "/c/z.hdr"), true);
    app.setFavoritesOnly(true);
    check(app.assets()->count() == 1, "'favourites only' narrows the list");
    app.showScope("folder", root + "/a");
    check(app.assets()->count() == 0, "and applies inside the folder that is shown");
    app.setFavoritesOnly(false);
    app.showScope("all");

    // --- A shared folder around a folder the user already had ---
    {
        QTemporaryDir parent, otherData;
        const QString top = normalizedPath(parent.path());
        writeFile(top + "/mine/kept.hdr", "kept");
        writeFile(top + "/other.hdr", "other");
        AppController second(otherData.path());
        FileController secondFiles(&second);
        second.addFolder(QUrl::fromLocalFile(top + "/mine"));
        waitUntil([&] { return second.totalCount() == 1; });
        second.setFavorite(second.assetIdForPath(top + "/mine/kept.hdr"), true);
        secondFiles.setSharedFolder(QUrl::fromLocalFile(top));
        waitUntil([&] { return second.totalCount() == 2; });
        secondFiles.clearSharedFolder();
        const Asset *kept = second.library()->asset(second.assetIdForPath(top + "/mine/kept.hdr"));
        check(kept && kept->favorite, "giving up a shared folder keeps what the user had inside it before");

        // --- A whole drive as a folder (paths like "D:/" end with a slash) ---
        // Cannot be scanned here, so the assets are put in by hand.
        second.clearLibrary();
        const qint64 drive = second.library()->addFolder("Q:/");
        second.library()->applyScan(drive, {{"Q:/HDR/a.hdr", 1, 1}, {"Q:/EXR/deep/b.exr", 1, 1}, {"Q:/top.hdr", 1, 1}}, true);
        // Windows keeps the path as "Q:/"; elsewhere the slash is dropped.
        second.toggleFolder(second.library()->folders().first().path);
        const QVariantList rows = second.folders();
        check(rows.size() == 3 && rows.at(0).toMap().value("root").toBool() && rows.at(0).toMap().value("count").toInt() == 3,
              "a drive is one root that counts all of its assets");
        check(rows.size() == 3 && !rows.at(1).toMap().value("root").toBool() && !rows.at(2).toMap().value("root").toBool()
                  && rows.at(1).toMap().value("depth").toInt() == 1 && rows.at(2).toMap().value("path").toString() == "Q:/HDR",
              "folders on a drive are sub-folders, not roots");
        second.excludeFolder("Q:/HDR");
        check(second.excludedFolders() == QStringList{"Q:/HDR"} && second.totalCount() == 2, "and can be excluded on their own");
    }

    // --- A shared folder inside a library folder ---
    files.setSharedFolder(QUrl::fromLocalFile(root + "/c"));
    if (!app.folders().first().toMap().value("expanded").toBool())
        app.toggleFolder(root);
    check(!names(app.folders()).contains(" c") && app.folders().first().toMap().value("count").toInt() == 2,
          "a shared folder inside a library folder is hidden from the tree");
    app.excludeFolder(root + "/c");
    check(app.excludedFolders().isEmpty(), "and cannot be excluded");
    files.clearSharedFolder();
    check(names(app.folders()).contains(" c") && app.totalCount() == 4, "afterwards it is an ordinary sub-folder again");

    // --- Excluding and including while a scan runs ---
    app.excludeFolder(root + "/a/b");
    app.includeFolder(root + "/a/b"); // the scan started by the line above still runs
    check(waitUntil([&] { return !app.busy() && app.totalCount() == 4; }, 10000), "a sub-folder included during a scan comes back by itself");

    // --- Dragging ---
    check(!files.dragging(), "no drag is under way");

    // --- Clearing everything (on a library of its own) ---
    {
        QTemporaryDir clearData, target;
        writeFile(clearData.filePath("thumbnails-v1/0123456789abcdef0123456789abcdef01234567.png"), "picture");
        writeFile(clearData.filePath("thumbnails-v1/notes.txt"), "not ours");
        AppController third(clearData.path());
        third.addFolder(QUrl::fromLocalFile(root));
        waitUntil([&] { return third.totalCount() == 4; });
        check(third.clearLibrary().isEmpty(), "the library can be cleared");
        check(third.totalCount() == 0 && third.folders().isEmpty() && third.favoriteCount() == 0, "nothing is left in it");
        check(!QFile::exists(clearData.filePath("thumbnails-v1/0123456789abcdef0123456789abcdef01234567.png")),
              "the thumbnail cache is emptied");
        check(QFile::exists(clearData.filePath("thumbnails-v1/notes.txt")), "files in the cache folder that are not thumbnails stay");
        check(third.library()->setting("legacy.state") == "done", "old 0.5.x data will not be imported again");
        check(QFile::exists(root + "/a/x.hdr") && QFile::exists(root + "/c/z.hdr"), "the image files are untouched");
    }
#ifndef Q_OS_WIN
    {
        // A cache folder that is really a link to the user's images.
        QTemporaryDir linkData;
        QFile::link(root + "/a", linkData.filePath("thumbnails-v1"));
        writeFile(root + "/a/0123456789abcdef0123456789abcdef01234567.png", "looks like a thumbnail");
        AppController fourth(linkData.path());
        check(!fourth.clearLibrary().isEmpty(), "a cache folder that is a link is reported");
        check(QFile::exists(root + "/a/x.hdr") && QFile::exists(root + "/a/0123456789abcdef0123456789abcdef01234567.png"),
              "and nothing behind the link is deleted");
        QFile::remove(root + "/a/0123456789abcdef0123456789abcdef01234567.png");
    }
#endif

    // --- Data folder (last: the library is closed by it) ---
    const qint64 noted = app.assetIdForPath(root + "/c/z.hdr");
    QObject::connect(&app, &AppController::aboutToSwitchDataFolder, &app, [&] { app.setNote(noted, "typed just before moving"); });
    const QString problem = app.switchDataFolder(QUrl::fromLocalFile(elsewhere.path()));
    const QString moved = normalizedPath(elsewhere.path()) + "/HDRShelfData";
    check(problem.isEmpty() && AppController::configuredDataFolder() == moved, "a chosen data folder is remembered for the next start");
    {
        Library copy;
        check(copy.open(moved) && copy.assets().size() == 4 && copy.folders().size() == 1, "the catalogue was copied there completely");
        const Asset *asset = copy.asset(noted);
        check(asset && asset->note == "typed just before moving", "including what was typed last");
    }
    check(QFile::exists(data.filePath("library.sqlite")), "the old data stays where it is");
    check(!app.setNote(noted, "too late") && !app.library()->isOpen(), "after the switch nothing more is written to the old place");

    out << (failures == 0 ? "controller test passed\n" : "controller test FAILED\n");
    return failures == 0 ? 0 : 1;
}

} // namespace hdr
