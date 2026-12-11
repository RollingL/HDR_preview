#pragma once
#include "asset_list_model.h"
#include "folder_scanner.h"
#include "folder_watcher.h"
#include "library.h"
#include "thumbnail_service.h"
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariant>

namespace hdr {

// Everything the QML interface talks to: the asset list, the sidebar
// contents, and the actions a user can take on the library.
class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(hdr::AssetListModel *assets READ assets CONSTANT)
    Q_PROPERTY(QVariantList folders READ folders NOTIFY sidebarChanged)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY sidebarChanged)
    Q_PROPERTY(QVariantList tags READ tags NOTIFY sidebarChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY sidebarChanged)
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY sidebarChanged)
    Q_PROPERTY(QString scopeKind READ scopeKind NOTIFY viewChanged)
    Q_PROPERTY(QVariant scopeValue READ scopeValue NOTIFY viewChanged)
    Q_PROPERTY(QString scopeTitle READ scopeTitle NOTIFY viewChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY viewChanged)
    Q_PROPERTY(QString formatFilter READ formatFilter WRITE setFormatFilter NOTIFY viewChanged)
    Q_PROPERTY(int minimumWidth READ minimumWidth WRITE setMinimumWidth NOTIFY viewChanged)
    Q_PROPERTY(QString tagFilter READ tagFilter WRITE setTagFilter NOTIFY viewChanged)
    Q_PROPERTY(int sortKey READ sortKey WRITE setSortKey NOTIFY viewChanged)
    Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending NOTIFY viewChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    // A change that could not be saved just now. Clears itself after a while.
    Q_PROPERTY(QString problemText READ problemText NOTIFY problemChanged)

public:
    // `dataDirectory` holds the catalogue and the thumbnail cache.
    explicit AppController(const QString &dataDirectory, QObject *parent = nullptr);

    AssetListModel *assets() { return model_; }
    Library *library() { return &library_; }
    QVariantList folders() const;
    QVariantList collections() const;
    QVariantList tags() const;
    int totalCount() const { return int(library_.assets().size()); }
    int favoriteCount() const;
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
    QVariantMap current() const;
    QString statusText() const;
    QString errorText() const { return error_; }
    QString problemText() const { return problem_; }
    // True while folders are being scanned or thumbnails are being made.
    bool busy() const { return scanner_.busy() || thumbnails_.pending() > 0; }

    // kind: "all", "favorites", "recent", "collection" (value = id),
    // "folder" (value = path) or "tag" (value = name).
    Q_INVOKABLE void showScope(const QString &kind, const QVariant &value = {});

    Q_INVOKABLE void addFolder(const QUrl &folder);
    Q_INVOKABLE void removeFolder(qint64 folderId);
    // Asked for by the user: also tries again the pictures that failed
    // earlier (cache not writable, a time-out, a drive that was away).
    Q_INVOKABLE void rescanAll();

    // Actions on the selected assets.
    Q_INVOKABLE void setSelectionFavorite(bool favorite);
    Q_INVOKABLE void addTagToSelection(const QString &tag);
    Q_INVOKABLE void removeTagFromSelection(const QString &tag);
    Q_INVOKABLE void addSelectionToCollection(qint64 collectionId);
    Q_INVOKABLE void removeSelectionFromCollection(qint64 collectionId);

    Q_INVOKABLE void setFavorite(qint64 assetId, bool favorite);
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

    // Brings over the folders, favourites and recent previews of HDR Shelf
    // 0.5.x found in `directory`, once. Old data that cannot be read is not
    // counted as done: the next start tries again. The old data is not changed.
    void importLegacy(const QString &directory);
    // One line about what was brought over, empty if nothing was.
    Q_INVOKABLE QString legacySummary() const;

    // Preview support.
    Q_INVOKABLE QUrl fileUrl(qint64 assetId) const;
    Q_INVOKABLE QString assetName(qint64 assetId) const;
    Q_INVOKABLE void recordPreview(qint64 assetId);

signals:
    void sidebarChanged();
    void viewChanged();
    void currentChanged();
    void statusChanged();
    void problemChanged();
    void folderRemoved(const QString &path);

private:
    void scanFinished(qint64 folderId, const QString &path, const ScanResult &result);
    void requestThumbnails(qint64 folderId);
    // The automatic look at every folder (start, window activated).
    void scanFolders();

    QString dataDirectory_;
    QString legacyProblem_; // why the 0.5.x import did not happen this time
    Library library_;
    FolderScanner scanner_;
    FolderWatcher watcher_;
    ThumbnailService thumbnails_;
    AssetListModel *model_ = nullptr;
    QString error_;
    QString problem_;
    QTimer problemTimer_;
    QElapsedTimer sinceRescan_;
};

} // namespace hdr
