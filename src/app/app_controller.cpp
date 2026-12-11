#include "app_controller.h"
#include "legacy_import.h"
#include <QFileInfo>
#include <algorithm>
#include <memory>
#include <QDir>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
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
} // namespace

AppController::AppController(const QString &dataDirectory, QObject *parent)
    : QObject(parent), dataDirectory_(dataDirectory), thumbnails_(QDir(dataDirectory).filePath("thumbnails-v1"))
{
    if (!library_.open(dataDirectory))
        error_ = "无法打开图库数据：" + library_.errorString();
    model_ = new AssetListModel(&library_, &thumbnails_, this);

    connect(&library_, &Library::foldersChanged, this, &AppController::sidebarChanged);
    connect(&library_, &Library::assetsReset, this, &AppController::sidebarChanged);
    connect(&library_, &Library::tagsChanged, this, &AppController::sidebarChanged);
    connect(&library_, &Library::collectionsChanged, this, &AppController::sidebarChanged);
    connect(&library_, &Library::collectionsChanged, this, &AppController::currentChanged);
    connect(&library_, &Library::assetsUpdated, this, &AppController::sidebarChanged);
    connect(model_, &AssetListModel::selectionChanged, this, &AppController::currentChanged);
    connect(&thumbnails_, &ThumbnailService::ready, this,
            [this](qint64 assetId, const QString &, int width, int height, const QString &format) {
                const Asset *asset = library_.asset(assetId);
                if (asset && (asset->width != width || asset->height != height || !asset->error.isEmpty()))
                    library_.setImageInfo(assetId, width, height, format, {});
                if (assetId == model_->currentId())
                    emit currentChanged();
            });
    connect(&thumbnails_, &ThumbnailService::failed, this, [this](qint64 assetId, const QString &message) {
        library_.setImageInfo(assetId, 0, 0, {}, message.isEmpty() ? QStringLiteral("无法读取") : message);
    });
    connect(&thumbnails_, &ThumbnailService::pendingChanged, this, &AppController::statusChanged);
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
    scanFolders();
}

// --- Sidebar data -----------------------------------------------------------------

// The folders as a tree, flattened for the sidebar: every library folder,
// followed (when opened) by the sub-folders that hold assets.
QVariantList AppController::folders() const
{
    const QString shared = library_.setting(SharedFolderKey);
    // How many assets lie in or below each directory.
    QHash<QString, int> counts;
    for (const Asset &asset : library_.assets()) {
        QString directory = asset.directory();
        while (!directory.isEmpty()) {
            ++counts[directory];
            const qsizetype slash = directory.lastIndexOf('/');
            if (slash <= 0)
                break;
            directory.truncate(slash);
        }
    }
    QStringList directories = counts.keys();
    directories.sort(Qt::CaseInsensitive);
    QVariantList list;
    for (const Folder &folder : library_.folders()) {
        // The shared folder has its own entry at the top of the sidebar.
        if (!shared.isEmpty() && folder.path.compare(shared, Qt::CaseInsensitive) == 0)
            continue;
        QStringList below;
        for (const QString &directory : directories) {
            if (directory.size() > folder.path.size() && isInside(directory, folder.path))
                below.append(directory);
        }
        const auto row = [&](const QString &path, const QString &name, int depth) {
            const bool expandable = std::any_of(below.begin(), below.end(), [&](const QString &other) {
                return other.size() > path.size() && isInside(other, path);
            });
            list.append(QVariantMap{
                {"id", folder.id},
                {"path", path},
                {"name", name},
                {"depth", depth},
                {"root", depth == 0},
                {"offline", folder.offline},
                {"count", counts.value(path)},
                {"expandable", expandable},
                {"expanded", expandable && expanded_.contains(path)},
            });
        };
        row(folder.path, QDir::toNativeSeparators(folder.path), 0);
        for (const QString &directory : below) {
            // Shown only when every folder above it is open.
            bool visible = true;
            int depth = 0;
            for (QString parent = directory.left(directory.lastIndexOf('/')); parent.size() >= folder.path.size();
                 parent.truncate(parent.lastIndexOf('/'))) {
                ++depth;
                visible = visible && expanded_.contains(parent);
            }
            if (visible)
                row(directory, directory.mid(directory.lastIndexOf('/') + 1), depth);
        }
    }
    return list;
}

void AppController::toggleFolder(const QString &path)
{
    if (!expanded_.remove(path))
        expanded_.insert(path);
    emit sidebarChanged();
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
    emit sidebarChanged();
}

void AppController::includeFolder(const QString &path)
{
    QStringList excluded = excludedFolders();
    if (excluded.removeAll(path) == 0)
        return;
    if (!library_.setSetting(ExcludedFoldersKey, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(excluded)).toJson(QJsonDocument::Compact))))
        return;
    emit sidebarChanged();
    scanFolders();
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

QVariantList AppController::collections() const
{
    QVariantList list;
    for (const Collection &collection : library_.collections())
        list.append(QVariantMap{{"id", collection.id}, {"name", collection.name}, {"count", collection.count}});
    return list;
}

QVariantList AppController::tags() const
{
    QVariantList list;
    for (const TagCount &tag : library_.tags())
        list.append(QVariantMap{{"name", tag.name}, {"count", tag.count}});
    return list;
}

int AppController::favoriteCount() const
{
    int count = 0;
    for (const Asset &asset : library_.assets())
        count += asset.favorite;
    return count;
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
        {"thumbnail", cached ? QUrl::fromLocalFile(thumbnails_.cachePath(*asset)).toString() : QString()},
    };
}

QString AppController::statusText() const
{
    if (scanner_.busy())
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
        if (added.id == id)
            startScan(added);
    }
    return true;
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

void AppController::scanFinished(qint64 folderId, const QString &path, const ScanResult &result)
{
    // The folder may have been removed while it was scanned, and its id given
    // to a folder added since. That result belongs to nobody.
    const QVector<Folder> folders = library_.folders();
    const auto folder = std::find_if(folders.begin(), folders.end(), [&](const Folder &f) { return f.id == folderId; });
    if (folder == folders.end() || folder->path != path)
        return;
    // A sub-folder excluded while this scan ran must not come back with it.
    for (const ScannedFile &file : result.files) {
        for (const QString &excluded : excludedFolders()) {
            if (isInside(file.path, excluded))
                return startScan(*folder);
        }
    }
    library_.applyScan(folderId, result.files, result.reachable, result.unreadable);
    if (!result.reachable)
        return;
    applyLegacyMarks(library_);
    watcher_.watch(folderId, result.directories);
    requestThumbnails(folderId);
}

void AppController::requestThumbnails(qint64 folderId)
{
    for (const Asset &asset : library_.assets()) {
        if (asset.folderId != folderId || asset.missing || !asset.error.isEmpty())
            continue;
        // Also read files whose picture exists but whose size is unknown.
        if (asset.width == 0 || !thumbnails_.isCached(asset))
            thumbnails_.request(asset);
    }
}

// --- Actions ----------------------------------------------------------------------

void AppController::setSelectionFavorite(bool favorite)
{
    library_.setFavorite(model_->selectedIds(), favorite);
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

void AppController::setFavorite(qint64 assetId, bool favorite)
{
    library_.setFavorite({assetId}, favorite);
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
    return asset && thumbnails_.isCached(*asset) ? thumbnails_.cachePath(*asset) : QString();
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

QString AppController::rememberDataFolder(const QString &directory)
{
    const auto settings = locationSettings();
    if (directory.isEmpty())
        settings->remove("dataFolder");
    else
        settings->setValue("dataFolder", directory);
    settings->sync();
    if (settings->status() != QSettings::NoError)
        return "没能记住新的数据位置，设置没有改变。";
    pendingDataFolder_ = directory.isEmpty() ? defaultDataFolder() : directory;
    if (QDir(pendingDataFolder_) == QDir(dataDirectory_))
        pendingDataFolder_.clear();
    emit dataFolderChanged();
    return {};
}

QString AppController::chooseDataFolder(const QUrl &folder)
{
    QString target = normalizedPath(folder.isLocalFile() ? folder.toLocalFile() : folder.toString());
    if (target.isEmpty())
        return "这个位置用不了。";
    // Never scatter the files directly into a folder the user keeps other things in.
    if (!QFileInfo::exists(target + "/library.sqlite"))
        target += '/' + DataFolderName;
    if (QDir(target) == QDir(dataDirectory_)) {
        const QString problem = rememberDataFolder(target);
        return problem.isEmpty() ? "数据已经在这个位置了。" : problem;
    }
    QString message;
    if (QFileInfo::exists(target + "/library.sqlite")) {
        message = "这个位置已经有一份图库数据，重启后会直接使用它。现在的数据原样留在旧位置。";
    } else {
        if (!QDir().mkpath(target))
            return "没能在这个位置创建文件夹，数据位置没有改变。";
        if (!library_.exportTo(target + "/library.sqlite"))
            return "没能把图库数据复制过去（" + library_.errorString() + "），数据位置没有改变。";
        message = "图库数据已经复制到新位置，重启后生效。缩略图会在新位置重新生成。旧位置的数据原样保留，确认没问题后可以手动删除。";
    }
    const QString problem = rememberDataFolder(target);
    return problem.isEmpty() ? message : problem;
}

QString AppController::useDefaultDataFolder()
{
    const QString problem = rememberDataFolder({});
    if (!problem.isEmpty())
        return problem;
    return pendingDataFolder_.isEmpty() ? "数据已经在默认位置了。" : "重启后会改用默认位置的数据。现在的数据原样留在当前位置。";
}

void AppController::restart()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    QCoreApplication::quit();
}

bool AppController::clearLibrary()
{
    const QVector<Folder> folders = library_.folders();
    if (!library_.clearAll())
        return false;
    for (const Folder &folder : folders) {
        watcher_.forget(folder.id);
        emit folderRemoved(folder.path);
    }
    library_.setSetting(SharedFolderKey, {});
    library_.setSetting(ExcludedFoldersKey, {});
    library_.setSetting("legacy.favorites", {});
    library_.setSetting("legacy.recent", {});
    library_.setSetting("legacy.summary", {});
    // Otherwise the next start would bring the 0.5.x data straight back.
    library_.setSetting("legacy.state", "done");
    expanded_.clear();
    // The pictures in the cache belong to the assets that were just forgotten.
    QDir cache(QDir(dataDirectory_).filePath("thumbnails-v1"));
    for (const QFileInfo &entry : cache.entryInfoList(QDir::Files))
        QFile::remove(entry.filePath());
    showScope("all");
    emit sidebarChanged();
    emit statusChanged();
    return true;
}

} // namespace hdr
