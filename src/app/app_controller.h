#pragma once
#include "asset_list_model.h"
#include "folder_scanner.h"
#include "folder_watcher.h"
#include "library.h"
#include "thumbnail_service.h"
#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <atomic>
#include <memory>

namespace hdr {

// The colours read from one cached thumbnail; `file` says which version of
// the asset's file that thumbnail shows.
struct ColorResult {
    qint64 id = 0;
    QString file;
    QString colors;
};

// Everything the QML interface talks to: the asset list, the sidebar
// contents, and the actions a user can take on the library.

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(hdr::AssetListModel *assets READ assets CONSTANT)
    // One signal for each list, sent only when that list is different now: the
    // sidebar builds all of a list's entries anew every time.
    Q_PROPERTY(QVariantList folders READ folders NOTIFY folderTreeChanged)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY collectionsChanged)
    Q_PROPERTY(QVariantList tags READ tags NOTIFY tagsChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY countsChanged)
    Q_PROPERTY(QString scopeKind READ scopeKind NOTIFY viewChanged)
    Q_PROPERTY(QVariant scopeValue READ scopeValue NOTIFY viewChanged)
    Q_PROPERTY(QString scopeTitle READ scopeTitle NOTIFY viewChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY viewChanged)
    Q_PROPERTY(QString formatFilter READ formatFilter WRITE setFormatFilter NOTIFY viewChanged)
    Q_PROPERTY(int minimumWidth READ minimumWidth WRITE setMinimumWidth NOTIFY viewChanged)
    Q_PROPERTY(QString tagFilter READ tagFilter WRITE setTagFilter NOTIFY viewChanged)
    Q_PROPERTY(int sortKey READ sortKey WRITE setSortKey NOTIFY viewChanged)
    Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending NOTIFY viewChanged)
    Q_PROPERTY(bool favoritesOnly READ favoritesOnly WRITE setFavoritesOnly NOTIFY viewChanged)
    // While `matchingColor`, the list is ordered by closeness to `matchColor`
    // and the chosen sort rests.
    Q_PROPERTY(QColor matchColor READ matchColor WRITE setMatchColor NOTIFY viewChanged)
    Q_PROPERTY(bool matchingColor READ matchingColor NOTIFY viewChanged)
    Q_PROPERTY(QStringList excludedFolders READ excludedFolders NOTIFY excludedFoldersChanged)
    // How many folders the library scans, including one hidden as the shared folder.
    Q_PROPERTY(int folderCount READ folderCount NOTIFY countsChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    // A change that could not be saved just now. Clears itself after a while.
    Q_PROPERTY(QString problemText READ problemText NOTIFY problemChanged)

public:
    // `dataDirectory` holds the catalogue and the thumbnail cache.
    explicit AppController(const QString &dataDirectory, QObject *parent = nullptr);
    ~AppController() override;

    AssetListModel *assets() { return model_; }
    Library *library() { return &library_; }
    QVariantList folders() const { return folderTree_; }
    QVariantList collections() const { return collectionList_; }
    QVariantList tags() const { return tagList_; }
    int totalCount() const { return int(library_.assets().size()); }
    int favoriteCount() const { return favoriteCount_; }
    // Works out the folder tree anew, after something it depends on changed.
    void updateFolders();
    QString scopeKind() const;
    QVariant scopeValue() const { return model_->scopeValue(); }
    QString scopeTitle() const;
    QString search() const { return model_->search(); }
    void setSearch(const QString &text);
    QString formatFilter() const { return model_->formatFilter(); }
    void setFormatFilter(const QString &format);
    int minimumWidth() const { return model_->minimumWidth(); }
    void setMinimumWidth(int pixels);
    QString tagFilter() const { return model_->tagFilter(); }
    void setTagFilter(const QString &tag);
    int sortKey() const { return int(model_->sort()); }
    void setSortKey(int key);
    bool sortDescending() const { return model_->descending(); }
    void setSortDescending(bool descending);
    bool favoritesOnly() const { return model_->favoritesOnly(); }
    QColor matchColor() const { return model_->matchColor(); }
    bool matchingColor() const { return model_->matchColor().isValid(); }
    void setMatchColor(const QColor &color);
    Q_INVOKABLE void clearMatchColor();
    // Takes colours read in the background. Results for a file that has
    // changed since are dropped. Public for the self-test.
    void applyColorResults(const QVector<ColorResult> &results);
    void setFavoritesOnly(bool only);
    QStringList excludedFolders() const;
    int folderCount() const { return int(library_.folders().size()); }
    QVariantMap current() const;
    QString statusText() const;
    QString errorText() const { return error_; }
    QString problemText() const { return problem_; }
    // True while folders are being scanned or thumbnails are being made.
    bool busy() const { return scanner_.busy() || thumbnailChecks_ > 0 || thumbnails_.pending() > 0 || !imageInfos_.isEmpty(); }

    // kind: "all", "favorites", "recent", "collection" (value = id),
    // "folder" (value = path) or "tag" (value = name).
    Q_INVOKABLE void showScope(const QString &kind, const QVariant &value = {});

    // False when the library already covers the folder (or it is not usable).
    Q_INVOKABLE bool addFolder(const QUrl &folder);
    // Opens or closes a folder's list of sub-folders in the sidebar.
    Q_INVOKABLE void toggleFolder(const QString &path);
    // A sub-folder the library should ignore: its assets leave the library
    // (with their tags and notes) and scans no longer enter it.
    Q_INVOKABLE void excludeFolder(const QString &path);
    Q_INVOKABLE void includeFolder(const QString &path);
    // The asset with this file path, or 0.
    Q_INVOKABLE qint64 assetIdForPath(const QString &path) const;
    Q_INVOKABLE void removeFolder(qint64 folderId);
    // Asked for by the user: also tries again the pictures that failed
    // earlier (cache not writable, a time-out, a drive that was away).
    Q_INVOKABLE void rescanAll();
    // Looks again at the library folder that holds `path`, if there is one.
    void rescanAround(const QString &path);

    // Actions on the selected assets.
    Q_INVOKABLE void setSelectionFavorite(bool favorite);
    // True when every selected asset is a favourite.
    Q_INVOKABLE bool selectionAllFavorite() const;
    Q_INVOKABLE void addTagToSelection(const QString &tag);
    Q_INVOKABLE void removeTagFromSelection(const QString &tag);
    Q_INVOKABLE void addSelectionToCollection(qint64 collectionId);
    Q_INVOKABLE void removeSelectionFromCollection(qint64 collectionId);

    Q_INVOKABLE bool setFavorite(qint64 assetId, bool favorite);
    // False when the note could not be saved; the caller keeps the text.
    Q_INVOKABLE bool setNote(qint64 assetId, const QString &note);
    Q_INVOKABLE qint64 createCollection(const QString &name);
    Q_INVOKABLE void renameCollection(qint64 collectionId, const QString &name);
    Q_INVOKABLE void deleteCollection(qint64 collectionId);
    Q_INVOKABLE void clearRecent();

    // Small interface choices that should survive a restart (view mode,
    // thumbnail size, tone mapping). Stored in the catalogue's settings table.
    Q_INVOKABLE QString preference(const QString &key, const QString &fallback = {}) const;
    Q_INVOKABLE void setPreference(const QString &key, const QString &value);
    // Where the catalogue and the thumbnail cache are kept.
    Q_INVOKABLE QString dataFolder() const { return dataDirectory_; }
    // Moves the data to (a sub-folder of) `folder`: the catalogue is copied
    // there unless one already exists, the place is remembered, and this
    // library is closed so that nothing written afterwards can get lost. The
    // caller restarts the app right away. Returns "" on success, otherwise
    // what went wrong (then nothing has changed). The old data is not deleted.
    Q_INVOKABLE QString switchDataFolder(const QUrl &folder);
    Q_INVOKABLE QString switchToDefaultDataFolder();
    // For listeners of aboutToSwitchDataFolder(): `what` could not be saved,
    // so the switch must not go ahead.
    Q_INVOKABLE void reportUnsaved(const QString &what);
    Q_INVOKABLE void restart();
    // Empties the catalogue (folders, favourites, tags, notes, collections)
    // and the thumbnail cache. Image files are not touched. Returns "" when
    // everything went through, otherwise what did not.
    Q_INVOKABLE QString clearLibrary();
    // The data folder the user chose in an earlier run, empty for the default.
    static QString configuredDataFolder();
    static QString defaultDataFolder();

    // Brings over the folders, favourites and recent previews of HDR Shelf
    // 0.5.x found in `directory`, once. Old data that cannot be read is not
    // counted as done: the next start tries again. The old data is not changed.
    void importLegacy(const QString &directory);
    // One line about what was brought over, empty if nothing was.
    Q_INVOKABLE QString legacySummary() const;

    // What was dropped on the window.
    Q_INVOKABLE bool isFolder(const QUrl &url) const;
    Q_INVOKABLE bool isImage(const QUrl &url) const;

    // Preview support.
    Q_INVOKABLE QUrl fileUrl(qint64 assetId) const;
    Q_INVOKABLE QString assetName(qint64 assetId) const;
    // The cached thumbnail of an asset, empty when there is none yet.
    QString thumbnailFile(qint64 assetId) const;
    Q_INVOKABLE QUrl thumbnailUrl(qint64 assetId) const;
    Q_INVOKABLE void recordPreview(qint64 assetId);

signals:
    void folderTreeChanged();
    void collectionsChanged();
    void tagsChanged();
    void countsChanged();
    void excludedFoldersChanged();
    void viewChanged();
    void currentChanged();
    void statusChanged();
    void problemChanged();
    void folderRemoved(const QString &path);
    // Unsaved input (a note being typed) must be written now.
    void aboutToSwitchDataFolder();
    void libraryCleared();

private:
    void scanFinished(qint64 folderId, const QString &path, const ScanResult &result);
    void updateCollections();
    void updateTags();
    void updateCounts();
    QVariantList readFolders() const;
    void requestThumbnails(qint64 folderId);
    void storeSoon(const ImageInfo &info);
    void storeImageInfos();
    void fillMissingColors(qint64 folderId = 0);
    // The automatic look at every folder (start, window activated).
    void scanFolders();
    void startScan(const Folder &folder);
    void recaseSoon(const Folder &folder);
    QString switchDataTo(const QString &target, const QString &remembered);

    QString dataDirectory_;
    QString legacyProblem_; // why the 0.5.x import did not happen this time
    Library library_;
    FolderScanner scanner_;
    FolderWatcher watcher_;
    ThumbnailService thumbnails_;
    AssetListModel *model_ = nullptr;
    QString error_;
    QString problem_;
    QString unsaved_;
    QSet<QString> expanded_; // folders whose sub-folders show in the sidebar
    QTimer problemTimer_;
    QElapsedTimer sinceRescan_;
    QSet<qint64> colorJobs_; // assets whose colours are being read from their thumbnail
    int thumbnailChecks_ = 0; // folders whose missing thumbnails are being looked for
    // Set when this goes away, for jobs that have not started yet.
    std::shared_ptr<std::atomic_bool> closing_ = std::make_shared<std::atomic_bool>(false);

    // What the sidebar shows.
    QVariantList folderTree_;
    QVariantList collectionList_;
    QVariantList tagList_;
    int favoriteCount_ = 0;
    int shownTotal_ = -1;
    int shownFolders_ = -1;

    // Facts about images that arrived but are not in the catalogue yet.
    QVector<ImageInfo> imageInfos_;
    QTimer storeTimer_;
    QTimer statusTimer_;
};

} // namespace hdr
