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

    // --- Data folder ---
    const QString message = app.chooseDataFolder(QUrl::fromLocalFile(elsewhere.path()));
    const QString moved = normalizedPath(elsewhere.path()) + "/HDRShelfData";
    check(AppController::configuredDataFolder() == moved && app.pendingDataFolder() == moved, "a chosen data folder is remembered for the next start");
    {
        Library copy;
        check(copy.open(moved) && copy.assets().size() == 4 && copy.folders().size() == 1, "the catalogue was copied there completely");
    }
    check(QFile::exists(data.filePath("library.sqlite")) && app.totalCount() == 4, "the current data stays where it is");
    app.useDefaultDataFolder();
    check(AppController::configuredDataFolder().isEmpty(), "the default location can be restored");

    // --- Clearing everything ---
    writeFile(data.filePath("thumbnails-v1/old.png"), "picture");
    check(app.clearLibrary(), "the library can be cleared");
    check(app.totalCount() == 0 && app.folders().isEmpty() && app.favoriteCount() == 0 && app.excludedFolders().isEmpty(),
          "nothing is left in it");
    check(!QFile::exists(data.filePath("thumbnails-v1/old.png")), "the thumbnail cache is emptied");
    check(app.library()->setting("legacy.state") == "done", "old 0.5.x data will not be imported again");
    check(QFile::exists(root + "/a/x.hdr") && QFile::exists(root + "/c/z.hdr"), "the image files are untouched");

    out << (failures == 0 ? "controller test passed\n" : "controller test FAILED\n");
    return failures == 0 ? 0 : 1;
}

} // namespace hdr
