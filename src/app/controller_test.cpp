#include "app_controller.h"
#include "file_controller.h"
#include "self_test.h"
#include "single_instance.h"
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <atomic>
#include <functional>
#include <thread>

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

        // A marker left by an earlier build must not cost the user anything either.
        secondFiles.setSharedFolder(QUrl::fromLocalFile(top));
        second.library()->setSetting("shared_folder_owned", "1");
        second.library()->setSetting("shared_folder_added", "1");
        secondFiles.clearSharedFolder();
        kept = second.library()->asset(second.assetIdForPath(top + "/mine/kept.hdr"));
        check(kept && kept->favorite, "nor does a shared folder that holds favourites vanish, whatever the markers say");

#ifndef Q_OS_WIN
        // --- The shared folder reached by a second path (a link) ---
        QTemporaryDir linkHolder, realShared;
        writeFile(realShared.filePath("team.hdr"), "team picture");
        const QString alias = normalizedPath(linkHolder.path()) + "/alias";
        if (QFile::link(realShared.path(), alias)) {
            second.clearLibrary();
            writeFile(normalizedPath(linkHolder.path()) + "/own/team_copy.hdr", "team picture");
            second.addFolder(QUrl::fromLocalFile(alias));
            second.addFolder(QUrl::fromLocalFile(normalizedPath(linkHolder.path()) + "/own"));
            waitUntil([&] { return second.totalCount() == 2; });
            secondFiles.setSharedFolder(QUrl::fromLocalFile(realShared.path()));
            waitUntil([&] { return second.totalCount() == 3 && !second.busy(); });
            second.assets()->select(second.assets()->rowOf(second.assetIdForPath(alias + "/team.hdr")));
            check(secondFiles.selectionInShared(), "a shared asset reached by another path is still a shared asset");
            secondFiles.trashSelection();
            waitUntil([&] { return !secondFiles.busy(); });
            check(QFile::exists(realShared.filePath("team.hdr")), "and is not sent to the recycle bin");
            secondFiles.findDuplicates();
            waitUntil([&] { return !secondFiles.busy(); });
            check(secondFiles.duplicateGroups().isEmpty(), "nor compared when looking for duplicates");
            second.assets()->select(second.assets()->rowOf(second.assetIdForPath(normalizedPath(linkHolder.path()) + "/own/team_copy.hdr")));
            check(!secondFiles.selectionInShared(), "an ordinary asset is not taken for a shared one");
            secondFiles.clearSharedFolder();
        }
#endif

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

    // --- An excluded folder that becomes the shared folder ---
    app.excludeFolder(root + "/a/b");
    waitUntil([&] { return !app.busy(); });
    files.setSharedFolder(QUrl::fromLocalFile(root + "/a/b"));
    check(app.excludedFolders().isEmpty() && waitUntil([&] { return !app.busy() && app.totalCount() == 4; }, 10000),
          "a folder that was excluded is scanned again once it is the shared folder");
    files.clearSharedFolder();
    app.excludeFolder(root + "/a");
    waitUntil([&] { return !app.busy(); });
    files.setSharedFolder(QUrl::fromLocalFile(root + "/a/b"));
    check(files.sharedFolder().isEmpty() && app.excludedFolders().size() == 1,
          "a folder inside an excluded one is not taken as the shared folder");
    app.includeFolder(root + "/a");
    check(waitUntil([&] { return !app.busy() && app.totalCount() == 4; }, 10000), "including the outer folder brings everything back");

    // --- A missing image whose name a folder took over ---
    {
        const QString gone = root + "/c/z.hdr";
        const qint64 id = app.assetIdForPath(gone);
        app.setFavorite(id, true); // Keeps the record when the file disappears.
        QFile::remove(gone);
        writeFile(gone + "/unrelated.txt", "keep me");
        app.rescanAll();
        const auto missing = [&] {
            const Asset *asset = app.library()->asset(id);
            return asset && asset->missing;
        };
        check(waitUntil([&] { return !app.busy() && missing(); }, 10000), "an image replaced by a folder of its name counts as missing");
        app.showScope("all");
        app.assets()->select(app.assets()->rowOf(id));
        files.trashSelection();
        waitUntil([&] { return !files.busy(); });
        check(QFile::exists(gone + "/unrelated.txt"), "deleting that record leaves the folder and what is in it alone");
        check(app.library()->asset(id) == nullptr, "and the record is gone");
        QDir(gone).removeRecursively();
        writeFile(gone, "z");
        app.rescanAll();
        check(waitUntil([&] { return !app.busy() && app.totalCount() == 4; }, 10000), "the image is found again once it is back");
    }

    // --- Deleting while the drive is not connected ---
    {
        QTemporaryDir awayData, awayFiles;
        const QString drive = normalizedPath(awayFiles.path()) + "/drive";
        writeFile(drive + "/a.hdr", "a");
        writeFile(drive + "/b.hdr", "b");
        AppController away(awayData.path());
        FileController awayFileActions(&away);
        away.addFolder(QUrl::fromLocalFile(drive));
        waitUntil([&] { return !away.busy() && away.totalCount() == 2; });
        const qint64 star = away.assetIdForPath(drive + "/a.hdr");
        away.setFavorite(star, true);
        QString said;
        QObject::connect(&awayFileActions, &FileController::finished, [&](const QString &summary) { said = summary; });
        const auto deleteAll = [&] {
            away.assets()->selectAll();
            awayFileActions.trashSelection();
            waitUntil([&] { return !awayFileActions.busy(); });
        };
        QDir().rename(drive, drive + " unplugged");
        deleteAll();
        check(away.totalCount() == 2 && away.library()->asset(star) && away.library()->asset(star)->favorite,
              "deleting on a drive that is away leaves the stars alone");
        check(said.contains("连不上"), "and says that nothing was changed");
        // The drive is there and the files are not: only then they are forgotten.
        QDir().mkpath(drive);
        deleteAll();
        check(away.totalCount() == 0, "records of files that are really gone can be removed");
    }

    // --- The window is closed while files are being deleted ---
    // Uses a real recycle bin: the build server's, or on Linux a scratch one.
#ifdef Q_OS_LINUX
    QTemporaryDir scratchTrash;
    const QByteArray userData = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", scratchTrash.path().toUtf8());
    const bool mayTrash = true;
#else
    const bool mayTrash = qEnvironmentVariableIsSet("CI");
#endif
    if (mayTrash) {
        QTemporaryDir quitData, quitFiles;
        const QString folder = normalizedPath(quitFiles.path());
        constexpr int Count = 200;
        for (int i = 0; i < Count; ++i)
            writeFile(folder + QString("/%1.hdr").arg(i), "x");
        AppController quitting(quitData.path());
        quitting.addFolder(QUrl::fromLocalFile(folder));
        waitUntil([&] { return !quitting.busy() && quitting.totalCount() == Count; });
        const auto left = [&] { return int(QDir(folder).entryList({"*.hdr"}, QDir::Files).size()); };
        {
            FileController closing(&quitting);
            quitting.assets()->selectAll();
            closing.trashSelection();
            waitUntil([&] { return left() < Count - 3; });
        }
        check(left() < Count && quitting.totalCount() == left(),
              QString("no record stays behind for a file in the recycle bin (%1 files, %2 records)")
                  .arg(left()).arg(quitting.totalCount()).toUtf8().constData());
    }
#ifdef Q_OS_LINUX
    userData.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", userData);
#endif

    // --- A folder added in another spelling than the disk's ---
    {
        QTemporaryDir caseData, caseFiles;
        writeFile(caseFiles.filePath("MixedCase/Sky.HDR"), "sky");
        const QString real = normalizedPath(caseFiles.filePath("MixedCase"));
        if (QFileInfo::exists(real.toLower())) {
            AppController spelled(caseData.path());
            spelled.addFolder(QUrl::fromLocalFile(real.toLower()));
            // The spelling is put right while the first scan runs; its result must not be lost.
            check(waitUntil([&] {
                      return !spelled.busy() && spelled.totalCount() == 1 && !spelled.library()->folders().isEmpty()
                          && spelled.library()->folders().first().path.endsWith("/MixedCase");
                  }, 10000),
                  "a folder whose spelling is corrected still gets its files");
        }
    }

    // --- One window per data folder ---
    {
        QTemporaryDir place;
        SingleInstance first(place.path());
        check(first.acquire() == SingleInstance::Result::Acquired, "the first start owns the data folder");
        {
            SingleInstance second(place.path());
            check(second.acquire() == SingleInstance::Result::Taken, "a second start is turned away");
            QString asked = "<nothing>";
            QObject::connect(&first, &SingleInstance::activated, &first, [&](const QString &file) { asked = file; });
            std::atomic_bool answered{false};
            // Like the real second start, the caller blocks until it is answered.
            std::thread caller([&] { answered = second.notifyOwner("D:/HDRI/sky.hdr"); });
            const bool arrived = waitUntil([&] { return asked == "D:/HDRI/sky.hdr"; }, 5000);
            caller.join();
            check(arrived && answered, "and hands the file it was started with to the first");
        }
        SingleInstance elsewhereInstance(elsewhere.path());
        check(elsewhereInstance.acquire() == SingleInstance::Result::Acquired, "another data folder is free to use");
    }

    // --- Dragging ---
    check(!files.dragging(), "no drag is under way");

    // --- Clearing everything (on a library of its own) ---
    {
        QTemporaryDir clearData, target;
        writeFile(clearData.filePath("thumbnails-v1/0123456789abcdef0123456789abcdef01234567.png"), QByteArray("\x89PNG\r\n\x1a\n", 8) + "picture");
        writeFile(clearData.filePath("thumbnails-v1/notes.txt"), "not ours");
        // Named almost like thumbnails, but not thumbnails.
        writeFile(clearData.filePath("thumbnails-v1/0123456789abcdef0123456789abcdef01234567.png.hdr"), "an image");
        writeFile(clearData.filePath("thumbnails-v1/89abcdef0123456789abcdef0123456789abcdef.png"), "not a PNG inside");
        AppController third(clearData.path());
        third.addFolder(QUrl::fromLocalFile(root));
        waitUntil([&] { return third.totalCount() == 4; });
        check(third.clearLibrary().isEmpty(), "the library can be cleared");
        check(third.totalCount() == 0 && third.folders().isEmpty() && third.favoriteCount() == 0, "nothing is left in it");
        check(!QFile::exists(clearData.filePath("thumbnails-v1/0123456789abcdef0123456789abcdef01234567.png")),
              "the thumbnail cache is emptied");
        check(QFile::exists(clearData.filePath("thumbnails-v1/notes.txt"))
                  && QFile::exists(clearData.filePath("thumbnails-v1/0123456789abcdef0123456789abcdef01234567.png.hdr"))
                  && QFile::exists(clearData.filePath("thumbnails-v1/89abcdef0123456789abcdef0123456789abcdef.png")),
              "files in the cache folder that are not thumbnails stay");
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

    // --- Ordering by colour (real pictures, thumbnails made by the worker) ---
    {
        // A tiny Radiance picture of one colour; rows this narrow are stored unpacked.
        const auto writePicture = [](const QString &path, char red, char green, char blue) {
            QByteArray contents("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n");
            for (int pixel = 0; pixel < 8; ++pixel)
                contents.append(red).append(green).append(blue).append(char(128));
            writeFile(path, contents);
        };
        QTemporaryDir colourData, colourFiles;
        const QString folder = normalizedPath(colourFiles.path());
        writePicture(folder + "/a_orange.hdr", char(255), char(128), char(26));
        writePicture(folder + "/b_green.hdr", char(40), char(200), char(40));
        writePicture(folder + "/c_blue.hdr", char(26), char(77), char(255));
        qint64 blue = 0, orange = 0;
        const auto allKnown = [](AppController &controller) {
            for (const Asset &asset : controller.library()->assets()) {
                if (asset.colors.isEmpty())
                    return false;
            }
            return controller.totalCount() == 3;
        };
        {
            AppController colours(colourData.path());
            colours.addFolder(QUrl::fromLocalFile(folder));
            check(waitUntil([&] { return allKnown(colours); }, 60000), "each new thumbnail brings the picture's colours");
            blue = colours.assetIdForPath(folder + "/c_blue.hdr");
            orange = colours.assetIdForPath(folder + "/a_orange.hdr");
            check(colours.assets()->idAt(0) == orange && !colours.matchingColor(), "the usual order is by name");
            colours.setMatchColor(QColor("#5b9bea"));
            check(colours.matchingColor() && colours.assets()->idAt(0) == blue && colours.assets()->count() == 3,
                  "a picked colour brings the closest picture first and hides nothing");
            colours.setMatchColor(QColor("#ee8a3a"));
            check(colours.assets()->idAt(0) == orange, "another colour, another order");
            colours.assets()->select(0);
            check(!colours.current().value("colors").toList().isEmpty(), "the detail panel gets the colours to show");
            colours.clearMatchColor();
            check(!colours.matchingColor() && colours.assets()->idAt(0) == orange && colours.assets()->idAt(2) == blue,
                  "without a colour the usual order is back");
        }
        {
            // A library from before colours were recorded: thumbnails exist, colours do not.
            Library old;
            old.open(colourData.path());
            old.forgetColorsForTest();
        }
        AppController reopened(colourData.path());
        check(waitUntil([&] { return allKnown(reopened); }, 60000),
              "older libraries get their colours from the thumbnails already made");
        reopened.setMatchColor(QColor("#5b9bea"));
        check(reopened.assets()->idAt(0) == blue, "and can be ordered by colour too");

        // The blue file is replaced by an orange one of the same name. Colours
        // read from the thumbnail of what it used to be must not come back.
        const QString oldThumbnail = reopened.thumbnailFile(blue);
        const QString oldColours = encodeSignature(reopened.library()->asset(blue)->colors);
        writePicture(folder + "/c_blue.hdr", char(255), char(128), char(26));
        {
            QFile replaced(folder + "/c_blue.hdr");
            if (replaced.open(QIODevice::ReadWrite))
                replaced.setFileTime(QDateTime::currentDateTime().addSecs(90), QFileDevice::FileModificationTime);
        }
        reopened.rescanAll();
        check(waitUntil([&] {
                  const Asset *asset = reopened.library()->asset(blue);
                  return asset && !asset->colors.isEmpty() && encodeSignature(asset->colors) != oldColours;
              }, 60000), "a replaced file gets new colours");
        const QString newColours = encodeSignature(reopened.library()->asset(blue)->colors);
        reopened.applyColorResults({{blue, oldThumbnail, oldColours}});
        check(encodeSignature(reopened.library()->asset(blue)->colors) == newColours,
              "colours of the file's earlier version, arriving late, are dropped");
        reopened.applyColorResults({{blue, reopened.thumbnailFile(blue), oldColours}});
        check(encodeSignature(reopened.library()->asset(blue)->colors) == oldColours,
              "colours read from the current thumbnail are taken");
    }

    // --- Data folder (last: the library is closed by it) ---
    const qint64 noted = app.assetIdForPath(root + "/c/z.hdr");
    QObject::connect(&app, &AppController::aboutToSwitchDataFolder, &app, [&] { app.setNote(noted, "typed just before moving"); });
    // A listener that could not save what is being typed stops the move.
    {
        const QMetaObject::Connection refusing = QObject::connect(&app, &AppController::aboutToSwitchDataFolder, &app,
                                                                  [&] { app.reportUnsaved("备注"); });
        check(!app.switchDataFolder(QUrl::fromLocalFile(elsewhere.path())).isEmpty()
                  && AppController::configuredDataFolder().isEmpty() && app.library()->isOpen()
                  && !QFile::exists(elsewhere.filePath("HDRShelfData/library.sqlite")),
              "unsaved input stops the move and changes nothing");
        QObject::disconnect(refusing);
    }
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
