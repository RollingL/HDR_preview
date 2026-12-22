#include "app_controller.h"
#include "legacy_import.h"
#include <QFileInfo>
#include <algorithm>
#include <memory>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QProcess>
#include <QThreadPool>
#include <QSettings>
#include <QStandardPaths>

namespace hdr {

namespace {
const QString SharedFolderKey = QStringLiteral("shared_folder");
const QString ExcludedFoldersKey = QStringLiteral("excluded_folders");
const QString DataFolderName = QStringLiteral("HDRShelfData");

// Where the data folder is remembered. It cannot live in the data folder
// itself. HDRSHELF_SETTINGS_FILE redirects it for trial runs.
std::unique_ptr<QSettings> locationSettings()
{
    const QString file = qEnvironmentVariable("HDRSHELF_SETTINGS_FILE");
    if (!file.isEmpty())
        return std::make_unique<QSettings>(file, QSettings::IniFormat);
    return std::make_unique<QSettings>();
}

// Only what names a file and its version, for work on another thread.
Asset fileVersion(const Asset &asset)
{
    Asset version;
    version.id = asset.id;
    version.path = asset.path;
    version.size = asset.size;
    version.modified = asset.modified;
    return version;
}
} // namespace

AppController::AppController(const QString &dataDirectory, QObject *parent)
    : QObject(parent), dataDirectory_(dataDirectory), thumbnails_(QDir(dataDirectory).filePath("thumbnails-v1"))
{
    if (!library_.open(dataDirectory))
        error_ = "无法打开图库数据：" + library_.errorString();
    // HDR Shelf 0.5.x kept folder paths in lower case, and they came over that
    // way. Show them the way the disk spells them.
    for (const Folder &folder : library_.folders())
        recaseSoon(folder);
    model_ = new AssetListModel(&library_, &thumbnails_, this);

    connect(&library_, &Library::foldersChanged, this, [this] {
        updateFolders();
        updateCounts();
    });
    connect(&library_, &Library::assetsReset, this, [this] {
        updateFolders();
        updateCounts();
    });
    connect(&library_, &Library::tagsChanged, this, &AppController::updateTags);
    connect(&library_, &Library::collectionsChanged, this, &AppController::updateCollections);
    connect(&library_, &Library::collectionsChanged, this, &AppController::currentChanged);
    // Of what the sidebar shows only the number of favourites can be affected.
    connect(&library_, &Library::assetsUpdated, this, &AppController::updateCounts);
    connect(model_, &AssetListModel::selectionChanged, this, &AppController::currentChanged);
    storeTimer_.setSingleShot(true);
    storeTimer_.setInterval(150);
    connect(&storeTimer_, &QTimer::timeout, this, &AppController::storeImageInfos);
    connect(&thumbnails_, &ThumbnailService::ready, this,
            [this](qint64 assetId, const QString &file, int width, int height, const QString &format,
                   const QString &colors) {
                const Asset *asset = library_.asset(assetId);
                // A thumbnail of an earlier version of the file (it was replaced
                // while the job ran) says nothing about the file as it is now.
                if (asset && thumbnails_.cachePath(*asset) != file)
                    return;
                if (asset && (asset->width != width || asset->height != height || !asset->error.isEmpty()
                              || (asset->colors.isEmpty() && !colors.isEmpty())))
                    storeSoon({assetId, width, height, format, {}, colors});
                if (assetId == model_->currentId())
                    emit currentChanged();
            });
    connect(&thumbnails_, &ThumbnailService::failed, this,
            [this](qint64 assetId, const QString &file, const QString &message, bool temporary) {
        // Like above: a failure to read what the file used to be is not an
        // error of the file that is there now.
        const Asset *asset = library_.asset(assetId);
        if (!asset || thumbnails_.cachePath(*asset) != file)
            return;
        const QString text = message.isEmpty() ? QStringLiteral("无法读取") : message;
        if (temporary && asset->retry && asset->error == text)
            return; // Tried again, and nothing is different.
        storeSoon({assetId, 0, 0, {}, text, {}, temporary});
    });
    // The number in the status line counts down a hundred times a second when
    // the images are small; nobody can read that.
    statusTimer_.setSingleShot(true);
    statusTimer_.setInterval(100);
    connect(&statusTimer_, &QTimer::timeout, this, &AppController::statusChanged);
    connect(&thumbnails_, &ThumbnailService::pendingChanged, this, [this] {
        if (!statusTimer_.isActive())
            statusTimer_.start();
    });
    connect(&scanner_, &FolderScanner::finished, this, &AppController::scanFinished);
    problemTimer_.setSingleShot(true);
    problemTimer_.setInterval(10000);
    connect(&problemTimer_, &QTimer::timeout, this, [this] {
        problem_.clear();
        emit problemChanged();
    });
    connect(&library_, &Library::writeFailed, this, [this](const QString &message) {
        problem_ = "没能保存刚才的改动，请稍后再试（" + message + "）";
        problemTimer_.start();
        emit problemChanged();
    });
    connect(&scanner_, &FolderScanner::busyChanged, this, &AppController::statusChanged);
    connect(&watcher_, &FolderWatcher::changed, this, [this](qint64 folderId) {
        for (const Folder &folder : library_.folders()) {
            if (folder.id == folderId)
                startScan(folder);
        }
    });
    // Network drives often send no change notifications, so also look again
    // whenever the user comes back to the app.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && sinceRescan_.elapsed() > 30000)
            scanFolders();
    });
    updateFolders();
    updateCollections();
    updateTags();
    updateCounts();
    scanFolders();
    fillMissingColors();
}

AppController::~AppController()
{
    *closing_ = true;
    storeImageInfos();
}

// --- Sidebar data -----------------------------------------------------------------

void AppController::updateFolders()
{
    QVariantList now = readFolders();
    if (now == folderTree_)
        return;
    folderTree_ = std::move(now);
    emit folderTreeChanged();
}

void AppController::updateCollections()
{
    QVariantList now;
    for (const Collection &collection : library_.collections())
        now.append(QVariantMap{{"id", collection.id}, {"name", collection.name}, {"count", collection.count}});
    if (now == collectionList_)
        return;
    collectionList_ = std::move(now);
    emit collectionsChanged();
}

void AppController::updateTags()
{
    QVariantList now;
    for (const TagCount &tag : library_.tags())
        now.append(QVariantMap{{"name", tag.name}, {"count", tag.count}});
    if (now == tagList_)
        return;
    tagList_ = std::move(now);
    emit tagsChanged();
}

void AppController::updateCounts()
{
    int favorites = 0;
    for (const Asset &asset : library_.assets())
        favorites += asset.favorite;
    if (favorites == favoriteCount_ && totalCount() == shownTotal_ && folderCount() == shownFolders_)
        return;
    favoriteCount_ = favorites;
    shownTotal_ = totalCount();
    shownFolders_ = folderCount();
    emit countsChanged();
}

// The folders as a tree, flattened for the sidebar: every library folder,
// followed (when opened) by the sub-folders that hold assets.
QVariantList AppController::readFolders() const
{
    const QString shared = library_.setting(SharedFolderKey);
    QVariantList list;
    for (const Folder &folder : library_.folders()) {
        // The shared folder has its own entry at the top of the sidebar.
        if (!shared.isEmpty() && isInside(folder.path, shared))
            continue;
        // "D:/" already ends with a slash, "D:/HDRI" does not.
        const QString prefix = folder.path.endsWith('/') ? folder.path : folder.path + '/';
        // How many assets lie in or below each sub-folder, by path relative to the folder.
        QMap<QString, int> below;
        int total = 0;
        for (const Asset &asset : library_.assets()) {
            if (asset.folderId != folder.id || !asset.path.startsWith(prefix, Qt::CaseInsensitive))
                continue;
            if (!shared.isEmpty() && isInside(asset.path, shared))
                continue;
            ++total;
            const QString relative = asset.path.mid(prefix.size());
            for (qsizetype slash = relative.indexOf('/'); slash > 0; slash = relative.indexOf('/', slash + 1))
                ++below[relative.left(slash)];
        }
        const auto row = [&](const QString &relative, int count) {
            const bool root = relative.isEmpty();
            const QString path = root ? folder.path : prefix + relative;
            const bool expandable = root ? !below.isEmpty()
                : std::any_of(below.keyBegin(), below.keyEnd(),
                              [&](const QString &other) { return other.startsWith(relative + '/'); });
            list.append(QVariantMap{
                {"id", folder.id},
                {"path", path},
                {"name", root ? QDir::toNativeSeparators(folder.path) : relative.mid(relative.lastIndexOf('/') + 1)},
                {"depth", root ? 0 : int(relative.count('/')) + 1},
                {"root", root},
                {"offline", folder.offline},
                {"count", count},
                {"expandable", expandable},
                {"expanded", expandable && expanded_.contains(path)},
            });
        };
        row({}, total);
        // QMap keeps the keys sorted, so parents come before their children.
        for (auto it = below.cbegin(); it != below.cend(); ++it) {
            // Shown only when every folder above it is open.
            bool visible = expanded_.contains(folder.path);
            for (qsizetype slash = it.key().indexOf('/'); visible && slash > 0; slash = it.key().indexOf('/', slash + 1))
                visible = expanded_.contains(prefix + it.key().left(slash));
            if (visible)
                row(it.key(), it.value());
        }
    }
    return list;
}

void AppController::toggleFolder(const QString &path)
{
    if (!expanded_.remove(path))
        expanded_.insert(path);
    updateFolders();
}

QStringList AppController::excludedFolders() const
{
    QStringList list;
    for (const QJsonValue &value : QJsonDocument::fromJson(library_.setting(ExcludedFoldersKey).toUtf8()).array())
        list.append(value.toString());
    return list;
}

void AppController::excludeFolder(const QString &path)
{
    const QString clean = normalizedPath(path);
    QStringList excluded = excludedFolders();
    const QVector<Folder> known = library_.folders();
    const auto folder = std::find_if(known.begin(), known.end(), [&](const Folder &f) {
        return clean.size() > f.path.size() && isInside(clean, f.path);
    });
    // Only sub-folders can be left out; a whole library folder is removed instead.
    if (folder == known.end() || excluded.contains(clean, Qt::CaseInsensitive))
        return;
    // The shared folder has its own page; excluding it (or a folder around it) would empty that.
    if (const QString shared = library_.setting(SharedFolderKey); !shared.isEmpty() && isInside(shared, clean))
        return;
    excluded.append(clean);
    if (!library_.setSetting(ExcludedFoldersKey, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(excluded)).toJson(QJsonDocument::Compact))))
        return;
    QVector<qint64> inside;
    for (const Asset &asset : library_.assets()) {
        if (isInside(asset.path, clean))
            inside.append(asset.id);
    }
    library_.removeAssets(inside);
    if (model_->scope() == AssetListModel::Scope::Folder && isInside(scopeValue().toString(), clean))
        showScope("folder", folder->path);
    startScan(*folder); // Also renews what the watcher looks at.
    emit excludedFoldersChanged();
}

void AppController::includeFolder(const QString &path)
{
    QStringList excluded = excludedFolders();
    if (excluded.removeAll(path) == 0)
        return;
    if (!library_.setSetting(ExcludedFoldersKey, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(excluded)).toJson(QJsonDocument::Compact))))
        return;
    emit excludedFoldersChanged();
    scanFolders(); // A scan that is already running is repeated with the new list.
}

qint64 AppController::assetIdForPath(const QString &path) const
{
    const QString clean = normalizedPath(path);
    for (const Asset &asset : library_.assets()) {
        if (asset.path.compare(clean, Qt::CaseInsensitive) == 0)
            return asset.id;
    }
    return 0;
}

// --- View state -------------------------------------------------------------------

QString AppController::scopeKind() const
{
    switch (model_->scope()) {
    case AssetListModel::Scope::All:
        return "all";
    case AssetListModel::Scope::Favorites:
        return "favorites";
    case AssetListModel::Scope::Recent:
        return "recent";
    case AssetListModel::Scope::Collection:
        return "collection";
    case AssetListModel::Scope::Folder:
        return "folder";
    case AssetListModel::Scope::Tag:
        return "tag";
    }
    return "all";
}

QString AppController::scopeTitle() const
{
    switch (model_->scope()) {
    case AssetListModel::Scope::All:
        return "全部素材";
    case AssetListModel::Scope::Favorites:
        return "收藏";
    case AssetListModel::Scope::Recent:
        return "最近预览";
    case AssetListModel::Scope::Collection:
        for (const Collection &collection : library_.collections()) {
            if (collection.id == scopeValue().toLongLong())
                return collection.name;
        }
        return "合集";
    case AssetListModel::Scope::Folder:
        return QDir::toNativeSeparators(scopeValue().toString());
    case AssetListModel::Scope::Tag:
        return "标签：" + scopeValue().toString();
    }
    return {};
}

void AppController::showScope(const QString &kind, const QVariant &value)
{
    using Scope = AssetListModel::Scope;
    const Scope scope = kind == "favorites" ? Scope::Favorites
        : kind == "recent" ? Scope::Recent
        : kind == "collection" ? Scope::Collection
        : kind == "folder" ? Scope::Folder
        : kind == "tag" ? Scope::Tag
        : Scope::All;
    model_->setScope(scope, value);
    emit viewChanged();
}

void AppController::setSearch(const QString &text)
{
    model_->setSearch(text);
    emit viewChanged();
}

void AppController::setFormatFilter(const QString &format)
{
    model_->setFormatFilter(format);
    emit viewChanged();
}

void AppController::setMinimumWidth(int pixels)
{
    model_->setMinimumWidth(pixels);
    emit viewChanged();
}

void AppController::setTagFilter(const QString &tag)
{
    model_->setTagFilter(tag);
    emit viewChanged();
}

void AppController::setSortKey(int key)
{
    model_->setSort(AssetListModel::Sort(key), model_->descending());
    emit viewChanged();
}

void AppController::setMatchColor(const QColor &color)
{
    model_->setMatchColor(color);
    emit viewChanged();
}

void AppController::clearMatchColor()
{
    setMatchColor(QColor());
}

void AppController::setFavoritesOnly(bool only)
{
    model_->setFavoritesOnly(only);
    emit viewChanged();
}

void AppController::setSortDescending(bool descending)
{
    model_->setSort(model_->sort(), descending);
    emit viewChanged();
}

QVariantMap AppController::current() const
{
    const Asset *asset = library_.asset(model_->currentId());
    if (!asset)
        return {};
    QVariantList memberOf;
    for (const Collection &collection : library_.collectionsOf(asset->id))
        memberOf.append(QVariantMap{{"id", collection.id}, {"name", collection.name}});
    const bool cached = thumbnails_.isCached(*asset);
    QVariantList swatches;
    for (const ColorSwatch &swatch : asset->colors)
        swatches.append(QVariantMap{{"color", swatch.color()}, {"share", qRound(swatch.weight * 100)}});
    return {
        {"id", asset->id},
        {"name", asset->name()},
        {"directory", QDir::toNativeSeparators(asset->directory())},
        {"resolution", asset->width > 0 ? QString("%1 × %2").arg(asset->width).arg(asset->height) : QString("—")},
        {"size", humanSize(asset->size)},
        {"format", asset->path.section('.', -1).toUpper()},
        {"favorite", asset->favorite},
        {"missing", asset->missing},
        {"error", asset->error},
        {"note", asset->note},
        {"tags", asset->tags},
        {"collections", memberOf},
        {"colors", swatches},
        {"thumbnail", cached ? QUrl::fromLocalFile(thumbnails_.cachePath(*asset)).toString() : QString()},
    };
}

QString AppController::statusText() const
{
    if (scanner_.busy() || thumbnailChecks_ > 0)
        return "正在扫描文件夹…";
    if (thumbnails_.pending() > 0)
        return QString("正在生成缩略图，剩余 %1 张").arg(thumbnails_.pending());
    const qsizetype folderCount = library_.folders().size();
    if (folderCount == 0)
        return "还没有添加文件夹";
    return QString("已同步 · %1 个文件夹").arg(folderCount);
}

// --- Folders ----------------------------------------------------------------------

bool AppController::addFolder(const QUrl &folder)
{
    const QString path = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    const qint64 id = library_.addFolder(path);
    if (id == 0)
        return false;
    for (const Folder &added : library_.folders()) {
        if (added.id == id) {
            startScan(added);
            recaseSoon(added);
        }
    }
    return true;
}

// Looking up how the disk spells a path lists every folder on the way, which
// can take long on a network share. So it happens off the interface thread.
void AppController::recaseSoon(const Folder &folder)
{
    const QPointer<AppController> self(this);
    QThreadPool::globalInstance()->start([self, id = folder.id, path = folder.path] {
        const QString spelled = trueCasePath(path);
        if (spelled == path)
            return;
        QMetaObject::invokeMethod(qApp, [=] {
            // Refuses by itself when the folder is gone or means another path now.
            if (!self || !self->library_.recaseFolder(id, spelled))
                return;
            emit self->viewChanged();
            // A scan started under the old spelling is not accepted any more
            // (see scanFinished): look again under the name the folder has now.
            for (const Folder &folder : self->library_.folders()) {
                if (folder.id == id)
                    self->startScan(folder);
            }
        });
    });
}

void AppController::startScan(const Folder &folder)
{
    scanner_.scan(folder.id, folder.path, excludedFolders());
}

void AppController::removeFolder(qint64 folderId)
{
    QString path;
    for (const Folder &folder : library_.folders()) {
        if (folder.id == folderId)
            path = folder.path;
    }
    if (!library_.removeFolder(folderId))
        return;
    watcher_.forget(folderId);
    if (model_->scope() == AssetListModel::Scope::Folder)
        showScope("all");
    emit folderRemoved(path);
}

void AppController::scanFolders()
{
    sinceRescan_.start();
    // Nothing to scan into when the data could not be opened.
    if (!library_.isOpen())
        return;
    for (const Folder &folder : library_.folders())
        startScan(folder);
}

void AppController::rescanAll()
{
    for (const Asset &asset : library_.assets()) {
        if (!asset.missing && !asset.error.isEmpty())
            thumbnails_.request(asset);
    }
    scanFolders();
}

void AppController::rescanAround(const QString &path)
{
    const QString clean = normalizedPath(path);
    for (const Folder &folder : library_.folders()) {
        if (isInside(clean, folder.path))
            startScan(folder);
    }
}

void AppController::scanFinished(qint64 folderId, const QString &path, const ScanResult &result)
{
    // The folder may have been removed while it was scanned, and its id given
    // to a folder added since. That result belongs to nobody.
    const QVector<Folder> folders = library_.folders();
    const auto folder = std::find_if(folders.begin(), folders.end(), [&](const Folder &f) { return f.id == folderId; });
    if (folder == folders.end() || folder->path != path)
        return;
    // What is known about images belongs to the files as they were so far.
    storeImageInfos();
    library_.applyScan(folderId, result.files, result.reachable, result.unreadable);
    if (!result.reachable)
        return;
    applyLegacyMarks(library_);
    watcher_.watch(folderId, result.directories, excludedFolders());
    requestThumbnails(folderId);
    fillMissingColors(folderId);
}

// Pictures whose thumbnail was made before colours were recorded get theirs
// from that thumbnail: no image is decoded again. Looking for and reading
// thousands of small pictures takes a while, so both happen on other threads,
// in portions. `folderId` 0 means every folder.
void AppController::fillMissingColors(qint64 folderId)
{
    if (!library_.isOpen())
        return;
    QVector<QVector<Asset>> portions;
    for (const Asset &asset : library_.assets()) {
        if ((folderId != 0 && asset.folderId != folderId) || !asset.colors.isEmpty() || asset.missing
            || !asset.error.isEmpty() || colorJobs_.contains(asset.id))
            continue;
        if (portions.isEmpty() || portions.last().size() >= 200)
            portions.append(QVector<Asset>());
        portions.last().append(fileVersion(asset));
        colorJobs_.insert(asset.id);
    }
    const QPointer<AppController> self(this);
    const QString cache = thumbnails_.cacheDirectory();
    for (const QVector<Asset> &portion : std::as_const(portions)) {
        QThreadPool::globalInstance()->start([self, cache, portion, closing = closing_] {
            QVector<ColorResult> found;
            for (const Asset &asset : portion) {
                if (closing->load())
                    return; // Closing the window should not wait for this.
                const QString file = ThumbnailService::cachePathIn(cache, asset);
                // No thumbnail yet: its colours will come with it.
                const QImage picture = QFileInfo::exists(file) ? QImage(file) : QImage();
                found.append({asset.id, file, encodeSignature(colorSignature(picture))});
            }
            QMetaObject::invokeMethod(qApp, [self, found] {
                if (self)
                    self->applyColorResults(found);
            });
        });
    }
}

void AppController::applyColorResults(const QVector<ColorResult> &results)
{
    QVector<QPair<qint64, QString>> current;
    for (const ColorResult &result : results) {
        colorJobs_.remove(result.id);
        const Asset *asset = library_.asset(result.id);
        // The file may have been replaced since the thumbnail was read: then
        // these are the colours of what it used to be.
        if (asset && !result.colors.isEmpty() && thumbnails_.cachePath(*asset) == result.file)
            current.append({result.id, result.colors});
    }
    if (library_.isOpen())
        library_.setColors(current);
}

// Looks for thumbnails that are not there yet. For that every file's name in
// the cache is worked out, and this happens whenever the user comes back to the
// window: with a large library that is work for another thread.
void AppController::requestThumbnails(qint64 folderId)
{
    QVector<Asset> wanted;
    for (const Asset &asset : library_.assets()) {
        if (asset.folderId != folderId || asset.missing || (!asset.error.isEmpty() && !asset.retry))
            continue;
        // Also read files whose picture exists but whose size is unknown.
        if (asset.width == 0) {
            thumbnails_.request(asset);
            continue;
        }
        wanted.append(fileVersion(asset));
    }
    if (wanted.isEmpty())
        return;
    ++thumbnailChecks_;
    const QPointer<AppController> self(this);
    const QString cache = thumbnails_.cacheDirectory();
    QThreadPool::globalInstance()->start([self, cache, wanted, closing = closing_] {
        // One look at the folder instead of one for each picture.
        const QStringList names = QDir(cache).entryList(QDir::Files);
        const QSet<QString> cached(names.begin(), names.end());
        QVector<qint64> absent;
        for (const Asset &asset : wanted) {
            if (closing->load())
                return;
            const QString file = ThumbnailService::cachePathIn(cache, asset);
            if (!cached.contains(file.mid(file.lastIndexOf('/') + 1)))
                absent.append(asset.id);
        }
        QMetaObject::invokeMethod(qApp, [self, absent] {
            if (!self)
                return;
            --self->thumbnailChecks_;
            for (qint64 id : absent) {
                const Asset *asset = self->library_.asset(id);
                if (asset && !asset->missing && asset->error.isEmpty())
                    self->thumbnails_.request(*asset);
            }
            emit self->statusChanged();
        });
    });
}

// Thumbnails arrive one by one, up to a hundred a second. Every write to the
// catalogue waits for the disk and every change moves through the whole
// window, so they are taken in together, a few times a second.
void AppController::storeSoon(const ImageInfo &info)
{
    imageInfos_.append(info);
    if (thumbnails_.pending() == 0)
        storeImageInfos();
    else if (!storeTimer_.isActive())
        storeTimer_.start();
}

void AppController::storeImageInfos()
{
    storeTimer_.stop();
    const QVector<ImageInfo> infos = std::exchange(imageInfos_, {});
    if (library_.isOpen())
        library_.setImageInfos(infos);
}

// --- Actions ----------------------------------------------------------------------

void AppController::setSelectionFavorite(bool favorite)
{
    library_.setFavorite(model_->selectedIds(), favorite);
}

bool AppController::selectionAllFavorite() const
{
    const QVector<qint64> ids = model_->selectedIds();
    return !ids.isEmpty() && std::all_of(ids.begin(), ids.end(), [&](qint64 id) {
        const Asset *asset = library_.asset(id);
        return asset && asset->favorite;
    });
}

void AppController::addTagToSelection(const QString &tag)
{
    library_.addTag(model_->selectedIds(), tag);
}

void AppController::removeTagFromSelection(const QString &tag)
{
    library_.removeTag(model_->selectedIds(), tag);
}

void AppController::addSelectionToCollection(qint64 collectionId)
{
    library_.addToCollection(collectionId, model_->selectedIds());
}

void AppController::removeSelectionFromCollection(qint64 collectionId)
{
    library_.removeFromCollection(collectionId, model_->selectedIds());
}

bool AppController::setFavorite(qint64 assetId, bool favorite)
{
    return library_.setFavorite({assetId}, favorite);
}

bool AppController::setNote(qint64 assetId, const QString &note)
{
    return library_.setNote(assetId, note);
}

qint64 AppController::createCollection(const QString &name)
{
    return library_.createCollection(name);
}

void AppController::renameCollection(qint64 collectionId, const QString &name)
{
    library_.renameCollection(collectionId, name);
    emit viewChanged();
}

void AppController::deleteCollection(qint64 collectionId)
{
    if (model_->scope() == AssetListModel::Scope::Collection && scopeValue().toLongLong() == collectionId)
        showScope("all");
    library_.deleteCollection(collectionId);
}

void AppController::clearRecent()
{
    library_.clearRecent();
}

QUrl AppController::fileUrl(qint64 assetId) const
{
    const Asset *asset = library_.asset(assetId);
    return asset ? QUrl::fromLocalFile(asset->path) : QUrl();
}

QString AppController::assetName(qint64 assetId) const
{
    const Asset *asset = library_.asset(assetId);
    return asset ? asset->name() : QString();
}

bool AppController::isFolder(const QUrl &url) const
{
    return url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir();
}

bool AppController::isImage(const QUrl &url) const
{
    const QString path = url.toLocalFile();
    return QFileInfo(path).isFile()
        && (path.endsWith(".hdr", Qt::CaseInsensitive) || path.endsWith(".exr", Qt::CaseInsensitive));
}

QString AppController::thumbnailFile(qint64 assetId) const
{
    const Asset *asset = library_.asset(assetId);
    const QString file = asset ? thumbnails_.cachePath(*asset) : QString();
    return QFileInfo::exists(file) ? file : QString();
}

QUrl AppController::thumbnailUrl(qint64 assetId) const
{
    const QString file = thumbnailFile(assetId);
    return file.isEmpty() ? QUrl() : QUrl::fromLocalFile(file);
}

void AppController::recordPreview(qint64 assetId)
{
    library_.recordPreview(assetId);
}

QString AppController::preference(const QString &key, const QString &fallback) const
{
    const QString value = library_.setting("ui." + key);
    return value.isEmpty() ? fallback : value;
}

void AppController::setPreference(const QString &key, const QString &value)
{
    if (library_.setting("ui." + key) != value)
        library_.setSetting("ui." + key, value);
}

void AppController::importLegacy(const QString &directory)
{
    if (!library_.isOpen() || library_.setting("legacy.state") == "done")
        return;
    const LegacyData data = readLegacyData(directory);
    if (!data.problems.isEmpty()) {
        // Nothing is taken over half-way and nothing is marked as done, so the
        // next start tries again once the files can be read.
        QStringList names;
        for (const QString &path : data.problems)
            names << QFileInfo(path).fileName();
        legacyProblem_ = QString("旧版数据暂时读不了（%1），这次没有导入，下次启动会再试").arg(names.join("、"));
        return;
    }
    if (!data.isEmpty()) {
        if (!storeLegacyMarks(library_, data)
            || !library_.setSetting("legacy.summary", QString("已从旧版带过来：%1 个文件夹、%2 个收藏、%3 条最近预览")
                                                          .arg(data.folders.size()).arg(data.favorites.size()).arg(data.recent.size()))) {
            legacyProblem_ = "旧版数据没能保存到新图库，下次启动会再试";
            return;
        }
        for (const QString &folder : data.folders)
            addFolder(QUrl::fromLocalFile(folder));
        for (const QString &folder : data.folders) {
            const QVector<Folder> known = library_.folders();
            const bool covered = std::any_of(known.begin(), known.end(),
                                             [&](const Folder &f) { return isInside(normalizedPath(folder), f.path); });
            if (!covered) {
                legacyProblem_ = "旧版的文件夹没能全部加入图库，下次启动会再试";
                return;
            }
        }
        // Folders that were already scanned (a retry) get their marks now.
        applyLegacyMarks(library_);
    }
    library_.setSetting("legacy.state", "done");
}

QString AppController::legacySummary() const
{
    return legacyProblem_.isEmpty() ? library_.setting("legacy.summary") : legacyProblem_;
}

// --- Data folder ------------------------------------------------------------------

QString AppController::defaultDataFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/library-v1";
}

QString AppController::configuredDataFolder()
{
    return locationSettings()->value("dataFolder").toString();
}

QString AppController::switchDataFolder(const QUrl &folder)
{
    QString target = normalizedPath(folder.isLocalFile() ? folder.toLocalFile() : folder.toString());
    if (target.isEmpty())
        return "这个位置用不了。";
    // Never scatter the files directly into a folder the user keeps other things in.
    if (!QFileInfo::exists(target + "/library.sqlite"))
        target += '/' + DataFolderName;
    return switchDataTo(target, target);
}

QString AppController::switchToDefaultDataFolder()
{
    return switchDataTo(defaultDataFolder(), {});
}

// `remembered` is what goes into the settings: empty stands for the default.
QString AppController::switchDataTo(const QString &target, const QString &remembered)
{
    if (QDir(target) == QDir(dataDirectory_))
        return "数据已经在这个位置了。";
    // Going back to the default must always be possible, also when the data
    // in use cannot be opened (its drive is away) and the default place is
    // empty: then the app starts there with an empty library.
    const bool startEmpty = !library_.isOpen() && remembered.isEmpty();
    if (!library_.isOpen() && !startEmpty && !QFileInfo::exists(target + "/library.sqlite"))
        return "现在的图库数据打不开，没法复制到新位置。";
    // Whatever is still being typed (a note) has to be in the database first.
    // A listener that cannot save says so with reportUnsaved().
    unsaved_.clear();
    storeImageInfos();
    emit aboutToSwitchDataFolder();
    if (!unsaved_.isEmpty())
        return unsaved_ + "还没能保存，数据位置没有改变。请稍后再试，输入的内容还在。";
    if (!startEmpty && !QFileInfo::exists(target + "/library.sqlite")) {
        if (!QDir().mkpath(target))
            return "没能在这个位置创建文件夹，数据位置没有改变。";
        if (!library_.exportTo(target + "/library.sqlite"))
            return "没能把图库数据复制过去（" + library_.errorString() + "），数据位置没有改变。";
    }
    const auto settings = locationSettings();
    if (remembered.isEmpty())
        settings->remove("dataFolder");
    else
        settings->setValue("dataFolder", remembered);
    settings->sync();
    if (settings->status() != QSettings::NoError)
        return "没能记住新的数据位置，设置没有改变。";
    // From here on the other folder is the truth. Nothing more may be written
    // to this one, or it would be missing after the restart.
    library_.close();
    return {};
}

void AppController::reportUnsaved(const QString &what)
{
    unsaved_ = what;
}

void AppController::restart()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    QCoreApplication::quit();
}

QString AppController::clearLibrary()
{
    if (!library_.isOpen())
        return "图库数据打不开，什么都没有清空。";
    const QVector<Folder> folders = library_.folders();
    imageInfos_.clear();
    if (!library_.clearAll())
        return "没能清空图库数据，什么都没有改变。";
    for (const Folder &folder : folders)
        watcher_.forget(folder.id);
    QStringList problems;
    // Otherwise the next start would bring the 0.5.x data straight back.
    bool saved = library_.setSetting("legacy.state", "done");
    for (const QString &key : {SharedFolderKey, QStringLiteral("shared_folder_owned"), ExcludedFoldersKey,
                               QStringLiteral("legacy.favorites"), QStringLiteral("legacy.recent"),
                               QStringLiteral("legacy.summary")})
        saved = library_.setSetting(key, {}) && saved;
    if (!saved)
        problems.append("部分设置没能重置");
    expanded_.clear();
    // The pictures in the cache belong to the assets that were just forgotten.
    QStringList cacheProblems;
    if (!thumbnails_.clearCache(&cacheProblems))
        problems.append(cacheProblems);
    showScope("all");
    emit libraryCleared();
    emit excludedFoldersChanged();
    updateFolders();
    emit statusChanged();
    if (problems.isEmpty())
        return {};
    return "图库已清空，但有些地方没清干净：\n" + problems.join('\n');
}

} // namespace hdr
