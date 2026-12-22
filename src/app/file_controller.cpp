#include "file_controller.h"
#include "app_controller.h"
#include "file_operations.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QMimeData>
#include <QPixmap>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMutex>
#include <QPointer>
#include <utility>

namespace hdr {

namespace {
const QString SharedFolderKey = QStringLiteral("shared_folder");
// "1" when the shared folder was added to the library just for this role.
// The key of an earlier build ("shared_folder_owned") is no longer trusted:
// it could be set for a folder that had absorbed one of the user's own.
const QString SharedFolderOwnedKey = QStringLiteral("shared_folder_added");

// Folders are compared once each; many assets share a folder.
class SharedCheck {
public:
    SharedCheck(const QString &shared, const QVector<Folder> &folders) : shared_(shared), folders_(folders) {}

    // Also true when it cannot be ruled out: such files are left alone.
    bool contains(const QString &path)
    {
        if (shared_.isEmpty())
            return false;
        if (isInside(path, shared_))
            return true;
        const QString directory = path.left(path.lastIndexOf('/'));
        const auto known = cache_.constFind(directory);
        if (known != cache_.constEnd())
            return *known;
        QString root;
        for (const Folder &folder : folders_) {
            if (isInside(path, folder.path))
                root = folder.path;
        }
        const bool inside = insideByIdentity(path, shared_, root) != SameFile::No;
        cache_.insert(directory, inside);
        return inside;
    }

private:
    QString shared_;
    QVector<Folder> folders_;
    QHash<QString, bool> cache_;
};
}

class FileController::RemovedAssets {
public:
    void add(qint64 id)
    {
        const QMutexLocker locker(&mutex_);
        ids_.append(id);
    }
    QVector<qint64> take()
    {
        const QMutexLocker locker(&mutex_);
        return std::exchange(ids_, {});
    }

private:
    QMutex mutex_;
    QVector<qint64> ids_;
};

// Tells the window from a background job how far it is.
void FileController::report(const QPointer<FileController> &self, double fraction)
{
    QMetaObject::invokeMethod(qApp, [=] {
        if (self)
            self->setProgress(fraction);
    });
}

FileController::FileController(AppController *app)
    : app_(app), cancelled_(std::make_shared<std::atomic_bool>(false)), removed_(std::make_shared<RemovedAssets>())
{
    jobs_.setMaxThreadCount(1);
    // The shared folder is only useful while the library shows it. Once the
    // folder that holds it is removed, the entry would lead to an empty list.
    connect(app_, &AppController::libraryCleared, this, &FileController::sharedFolderChanged);
    connect(app_, &AppController::folderRemoved, this, [this](const QString &path) {
        const QString shared = sharedFolder();
        if (!shared.isEmpty() && !path.isEmpty() && isInside(shared, path))
            clearSharedFolder();
    });
}

// Files that are in the recycle bin already must not come back as "missing" the
// next time. A job stops after the file it is at, so this takes a moment only.
FileController::~FileController()
{
    *cancelled_ = true;
    jobs_.waitForDone();
    forgetRemoved();
}

void FileController::forgetRemoved()
{
    const QVector<qint64> ids = removed_->take();
    if (!ids.isEmpty() && app_->library()->isOpen())
        app_->library()->removeAssets(ids);
}

void FileController::explainBusy()
{
    emit finished("上一个操作还没做完", "请等它结束，或者先取消它，再试一次。这一次没有改动任何文件。");
}

bool FileController::begin(const QString &text)
{
    if (busy_) {
        explainBusy();
        return false;
    }
    busy_ = true;
    busyText_ = text;
    progress_ = 0;
    cancelled_ = std::make_shared<std::atomic_bool>(false);
    emit busyChanged();
    emit progressChanged();
    return true;
}

void FileController::end(const QString &summary, const QStringList &details)
{
    busy_ = false;
    busyText_.clear();
    emit busyChanged();
    if (!summary.isEmpty())
        emit finished(summary, details.join('\n'));
}

void FileController::setProgress(double value)
{
    // Not with every file: the whole window follows a change of the library.
    if (!sinceForgotten_.isValid() || sinceForgotten_.elapsed() > 500) {
        forgetRemoved();
        sinceForgotten_.start();
    }
    progress_ = value;
    emit progressChanged();
}

void FileController::cancel()
{
    *cancelled_ = true;
}

// --- Shared assets and copying -------------------------------------------------------

QString FileController::sharedFolder() const
{
    return app_->library()->setting(SharedFolderKey);
}

void FileController::setSharedFolder(const QUrl &folder)
{
    const QString path = normalizedPath(folder.isLocalFile() ? folder.toLocalFile() : folder.toString());
    if (path.isEmpty() || path.compare(sharedFolder(), Qt::CaseInsensitive) == 0)
        return;
    // The scan skips excluded folders, so a shared folder that is excluded
    // would stay empty for ever. Its own exclusion is lifted below; one of a
    // folder around it hides more than this and stays the user's to undo.
    QString ownExclusion;
    for (const QString &excluded : app_->excludedFolders()) {
        if (excluded.compare(path, Qt::CaseInsensitive) == 0) {
            ownExclusion = excluded;
        } else if (isInside(path, excluded)) {
            emit finished("没有设为公用素材文件夹",
                          QString("这个文件夹在已排除的“%1”里面，图库不会扫描它。请先在设置里恢复扫描那个文件夹，再试一次。")
                              .arg(QDir::toNativeSeparators(excluded)));
            return;
        }
    }
    clearSharedFolder();
    Library *library = app_->library();
    if (!library->setSetting(SharedFolderKey, path))
        return;
    if (!ownExclusion.isEmpty())
        app_->includeFolder(ownExclusion);
    // The library has to know the folder to show what is in it. When the
    // library did not cover it before, it is there only as the shared folder.
    // A folder the user had added before stays theirs, also when the shared
    // folder now contains it: giving up the shared folder must not cost them
    // its favourites, tags and notes.
    bool containsOwn = false;
    for (const Folder &folder : library->folders())
        containsOwn = containsOwn || isInside(folder.path, path);
    const bool added = app_->addFolder(QUrl::fromLocalFile(path));
    library->setSetting(SharedFolderOwnedKey, added && !containsOwn ? "1" : "");
    emit sharedFolderChanged();
    app_->updateFolders();
}

void FileController::clearSharedFolder()
{
    Library *library = app_->library();
    const QString shared = sharedFolder();
    if (shared.isEmpty())
        return;
    const bool owned = library->setting(SharedFolderOwnedKey) == "1";
    library->setSetting(SharedFolderKey, {});
    library->setSetting(SharedFolderOwnedKey, {});
    if (app_->scopeKind() == "folder" && isInside(app_->scopeValue().toString(), shared))
        app_->showScope("all");
    library->setSetting(QStringLiteral("shared_folder_owned"), {}); // left by an earlier build
    // A folder that was in the library before stays there as a normal folder.
    // So does one that holds anything the user attached (favourites, tags,
    // notes, collections): when in doubt, nothing of theirs is dropped.
    if (owned) {
        for (const Folder &folder : library->folders()) {
            if (folder.path.compare(shared, Qt::CaseInsensitive) != 0)
                continue;
            bool marked = false;
            for (const Asset &asset : library->assets()) {
                marked = marked || (asset.folderId == folder.id
                                    && (asset.hasUserData() || !library->collectionsOf(asset.id).isEmpty()));
            }
            if (!marked)
                app_->removeFolder(folder.id);
        }
    }
    emit sharedFolderChanged();
    app_->updateFolders();
}

bool FileController::selectionInShared() const
{
    SharedCheck shared(sharedFolder(), app_->library()->folders());
    for (qint64 id : app_->assets()->selectedIds()) {
        const Asset *asset = app_->library()->asset(id);
        if (asset && shared.contains(asset->path))
            return true;
    }
    return false;
}

void FileController::copySelectionToShared()
{
    const QString folder = sharedFolder();
    if (!folder.isEmpty())
        copySelection(folder);
}

void FileController::copySelectionTo(const QUrl &folder)
{
    copySelection(folder.isLocalFile() ? folder.toLocalFile() : folder.toString());
}

void FileController::copySelection(const QString &directory)
{
    QStringList sources;
    for (qint64 id : app_->assets()->selectedIds()) {
        const Asset *asset = app_->library()->asset(id);
        if (asset && !asset->missing)
            sources.append(asset->path);
    }
    if (sources.isEmpty() || !begin(QString("正在复制 %1 个文件…").arg(sources.size())))
        return;
    const QPointer<FileController> self(this);
    const auto cancelled = cancelled_;
    jobs_.start([=] {
        qint64 total = 0, before = 0;
        for (const QString &source : sources)
            total += QFileInfo(source).size();
        int copied = 0, present = 0;
        QStringList problems;
        for (const QString &source : sources) {
            if (cancelled->load())
                break;
            const CopyResult result = copyInto(source, directory, *cancelled, [&](qint64 bytes) {
                report(self, double(before + bytes) / double(std::max<qint64>(1, total)));
            });
            if (result.outcome == CopyOutcome::Copied)
                ++copied;
            else if (result.outcome == CopyOutcome::AlreadyThere)
                ++present;
            else if (result.outcome == CopyOutcome::Failed)
                problems.append(QDir::toNativeSeparators(source) + "：" + result.error);
            before += QFileInfo(source).size();
            report(self, double(before) / double(std::max<qint64>(1, total)));
        }
        const bool stopped = cancelled->load();
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            QString summary = QString("已复制 %1 个文件到 %2").arg(copied).arg(QDir::toNativeSeparators(directory));
            if (present > 0)
                summary += QString("，%1 个目标里已有相同文件").arg(present);
            if (!problems.isEmpty())
                summary += QString("，%1 个失败").arg(problems.size());
            if (stopped)
                summary += "（已取消，剩余的没有复制）";
            self->app_->rescanAround(directory);
            self->end(summary, problems);
        });
    });
}

// --- Single-file actions ------------------------------------------------------------

void FileController::reveal(qint64 assetId)
{
    const Asset *asset = app_->library()->asset(assetId);
    if (asset && !asset->missing)
        revealInFileManager(asset->path);
}

void FileController::revealFolder(const QString &path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void FileController::copyPath(qint64 assetId)
{
    const Asset *asset = app_->library()->asset(assetId);
    if (asset)
        QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(asset->path));
}

void FileController::copyText(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void FileController::dragSelection()
{
    QList<QUrl> urls;
    QString picture;
    for (qint64 id : app_->assets()->selectedIds()) {
        const Asset *asset = app_->library()->asset(id);
        if (!asset || asset->missing)
            continue;
        urls.append(QUrl::fromLocalFile(asset->path));
        if (picture.isEmpty())
            picture = app_->thumbnailFile(id);
    }
    // Not while files are being copied or cleaned up.
    if (urls.isEmpty() || dragging_ || busy_)
        return;
    if (countDrags_) {
        ++dragCount_;
        return;
    }
    auto *data = new QMimeData;
    data->setUrls(urls);
    auto *drag = new QDrag(this); // Deletes itself (and the data) when done.
    drag->setMimeData(data);
    const QPixmap pixmap = QPixmap(picture).scaledToWidth(160, Qt::SmoothTransformation);
    if (!pixmap.isNull()) {
        drag->setPixmap(pixmap);
        drag->setHotSpot(QPoint(pixmap.width() / 2, pixmap.height() / 2));
    }
    dragging_ = true;
    emit draggingChanged();
    drag->exec(Qt::CopyAction, Qt::CopyAction);
    dragging_ = false;
    emit draggingChanged();
}

void FileController::trashSelection()
{
    if (selectionInShared())
        return;
    struct Entry {
        qint64 id;
        QString path;
        QString root; // the library folder it belongs to
        bool missing;
    };
    QHash<qint64, QString> roots;
    for (const Folder &folder : app_->library()->folders())
        roots.insert(folder.id, folder.path);
    QVector<Entry> entries;
    for (qint64 id : app_->assets()->selectedIds()) {
        if (const Asset *asset = app_->library()->asset(id))
            entries.append({id, asset->path, roots.value(asset->folderId), asset->missing});
    }
    if (entries.isEmpty() || !begin(QString("正在把 %1 个文件移到回收站…").arg(entries.size())))
        return;
    const QPointer<FileController> self(this);
    const auto cancelled = cancelled_;
    jobs_.start([=, removed = removed_] {
        QStringList problems;
        int trashed = 0, forgotten = 0, unknown = 0;
        for (qsizetype index = 0; index < entries.size() && !cancelled->load(); ++index) {
            report(self, double(index) / double(entries.size()));
            const Entry &entry = entries[index];
            const Presence presence = presenceOf(entry.path, entry.root);
            if (presence == Presence::OutOfReach) {
                // The file may well be there. Its stars, tags and notes would
                // be lost for good, and it would be back with the drive.
                problems.append(QDir::toNativeSeparators(entry.path) + "：这个位置现在连不上，没有改动");
                ++unknown;
                continue;
            }
            if (presence == Presence::Gone) {
                removed->add(entry.id); // Nothing on disk to delete.
                ++forgotten;
                continue;
            }
            // The image went away and something else took its name (a folder of
            // the same name, a link). That is not what the user selected: only
            // the record goes, the disk stays as it is.
            if (!isPlainFile(entry.path)) {
                if (entry.missing) {
                    removed->add(entry.id);
                    ++forgotten;
                } else {
                    problems.append(QDir::toNativeSeparators(entry.path) + "：这里现在不是一个普通文件，没有移动");
                }
                continue;
            }
            QString error;
            if (moveToTrash(entry.path, &error)) {
                removed->add(entry.id);
                ++trashed;
            } else {
                problems.append(QDir::toNativeSeparators(entry.path) + "：" + error);
            }
        }
        const bool stopped = cancelled->load();
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            self->forgetRemoved();
            QString summary = QString("已把 %1 个文件移到回收站").arg(trashed);
            if (forgotten > 0)
                summary += QString("，清除了 %1 条文件已不在的记录").arg(forgotten);
            if (unknown > 0)
                summary += QString("，%1 个所在的位置现在连不上，没有改动").arg(unknown);
            if (problems.size() > unknown)
                summary += QString("，%1 个失败（文件原样保留）").arg(problems.size() - unknown);
            if (stopped)
                summary += "（已取消，剩余的没有动）";
            self->end(summary, problems);
        });
    });
}

// --- Duplicates -----------------------------------------------------------------------

QVariantList FileController::duplicateGroups() const
{
    QVariantList groups;
    for (const MarkedGroup &entry : duplicates_) {
        QVariantList files;
        for (const FileEntry &file : entry.group.files) {
            files.append(QVariantMap{
                {"id", file.id},
                {"path", QDir::toNativeSeparators(file.path)},
            });
        }
        groups.append(QVariantMap{{"size", humanSize(entry.group.size)}, {"files", files}});
    }
    return groups;
}

void FileController::findDuplicates()
{
    QVector<FileEntry> files;
    for (const Asset &asset : app_->library()->assets()) {
        if (!asset.missing)
            files.append({asset.id, asset.path, asset.size});
    }
    const QString shared = sharedFolder();
    const QVector<Folder> folders = app_->library()->folders();
    if (!begin("正在查找重复文件…"))
        return;
    duplicates_.clear();
    duplicateSummary_.clear();
    emit duplicatesChanged();
    emit marksChanged();
    const QPointer<FileController> self(this);
    const auto cancelled = cancelled_;
    jobs_.start([=] {
        // The shared folder holds copies on purpose; they are not duplicates,
        // by whichever path the library reaches them.
        SharedCheck sharedCheck(shared, folders);
        QVector<FileEntry> candidates;
        for (const FileEntry &file : files) {
            if (!sharedCheck.contains(file.path))
                candidates.append(file);
        }
        const DuplicateReport found = hdr::findDuplicates(candidates, *cancelled, [=](double done) { report(self, done); });
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            qint64 wasted = 0;
            for (const DuplicateGroup &group : found.groups) {
                self->duplicates_.append({group, QVector<bool>(group.files.size(), false)});
                wasted += group.size * (group.files.size() - 1);
            }
            self->duplicateSummary_ = found.cancelled ? QStringLiteral("已取消")
                : found.groups.isEmpty() ? QStringLiteral("没有发现重复文件")
                : QString("发现 %1 组重复文件，多占用 %2").arg(found.groups.size()).arg(humanSize(wasted));
            if (!found.aliases.isEmpty())
                self->duplicateSummary_ += QString("；%1 个路径指向的是同一个文件，不算重复").arg(found.aliases.size());
            if (!found.unreadable.isEmpty())
                self->duplicateSummary_ += QString("；%1 个文件读不了，没有参与比较").arg(found.unreadable.size());
            emit self->duplicatesChanged();
            emit self->marksChanged();
            self->end({});
        });
    });
}

void FileController::clearDuplicates()
{
    duplicates_.clear();
    duplicateSummary_.clear();
    emit duplicatesChanged();
    emit marksChanged();
}

void FileController::markDuplicate(int group, int file, bool marked)
{
    if (group < 0 || group >= duplicates_.size())
        return;
    MarkedGroup &entry = duplicates_[group];
    if (file < 0 || file >= entry.marked.size())
        return;
    // At least one copy of every group always stays.
    if (!marked || entry.marked[file] || entry.marked.count(false) > 1)
        entry.marked[file] = marked;
    emit marksChanged();
}

bool FileController::isMarked(int group, int file) const
{
    return group >= 0 && group < duplicates_.size() && file >= 0 && file < duplicates_[group].marked.size()
        && duplicates_[group].marked[file];
}

int FileController::markedCount() const
{
    int count = 0;
    for (const MarkedGroup &entry : duplicates_)
        count += int(entry.marked.count(true));
    return count;
}

void FileController::trashMarkedDuplicates()
{
    if (!begin("正在清理重复文件…"))
        return;
    const QVector<MarkedGroup> groups = duplicates_;
    const QString shared = sharedFolder();
    const QVector<Folder> folders = app_->library()->folders();
    const QPointer<FileController> self(this);
    const auto cancelled = cancelled_;
    jobs_.start([=, removed = removed_] {
        QStringList problems;
        int trashed = 0;
        SharedCheck sharedCheck(shared, folders);
        qsizetype total = 0, done = 0;
        for (const MarkedGroup &entry : groups)
            total += entry.marked.count(true);
        for (const MarkedGroup &entry : groups) {
            const qsizetype keep = entry.marked.indexOf(false);
            if (keep < 0)
                continue; // Never happens: markDuplicate keeps one. Checked anyway.
            const QString kept = entry.group.files[keep].path;
            for (qsizetype index = 0; index < entry.marked.size() && !cancelled->load(); ++index) {
                if (!entry.marked[index])
                    continue;
                report(self, double(done++) / double(total));
                const FileEntry &file = entry.group.files[index];
                // The shared folder may have been set since the search.
                if (sharedCheck.contains(file.path)) {
                    problems.append(QDir::toNativeSeparators(file.path) + "：属于公用素材，没有删除");
                    continue;
                }
                // Never remove a path that leads to the very file being kept.
                if (sameFile(kept, file.path) != SameFile::No) {
                    problems.append(QDir::toNativeSeparators(file.path) + "：和保留的那份是同一个文件，没有删除");
                    continue;
                }
                // Files may have changed since the search: compare again right before deleting.
                const bool identical = filesIdentical(kept, file.path, *cancelled);
                if (cancelled->load())
                    break; // The comparison was not finished either.
                if (!identical) {
                    problems.append(QDir::toNativeSeparators(file.path) + "：和保留的那份已经不一样了，没有删除");
                    continue;
                }
                QString error;
                if (moveToTrash(file.path, &error)) {
                    removed->add(file.id);
                    ++trashed;
                } else {
                    problems.append(QDir::toNativeSeparators(file.path) + "：" + error);
                }
            }
        }
        const bool stopped = cancelled->load();
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            self->forgetRemoved();
            self->duplicates_.clear();
            self->duplicateSummary_.clear();
            emit self->duplicatesChanged();
            emit self->marksChanged();
            QString summary = QString("已把 %1 个重复文件移到回收站").arg(trashed);
            if (!problems.isEmpty())
                summary += QString("，%1 个没有处理").arg(problems.size());
            if (stopped)
                summary += "（已取消，剩余的没有动）";
            self->end(summary, problems);
        });
    });
}

} // namespace hdr
