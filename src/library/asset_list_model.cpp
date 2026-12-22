#include "asset_list_model.h"
#include <QCollator>
#include <QFileInfo>
#include <QUrl>
#include <algorithm>
#include <vector>

namespace hdr {

QString humanSize(qint64 bytes)
{
    if (bytes < 1024)
        return QString::number(bytes) + " B";
    if (bytes < 1024 * 1024)
        return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    if (bytes < 1024LL * 1024 * 1024)
        return QString::number(bytes / (1024.0 * 1024), 'f', 1) + " MB";
    return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + " GB";
}

AssetListModel::AssetListModel(Library *library, ThumbnailService *thumbnails, QObject *parent)
    : QAbstractListModel(parent), library_(library), thumbnails_(thumbnails)
{
    rebuildSoon_.setSingleShot(true);
    rebuildSoon_.setInterval(200);
    connect(&rebuildSoon_, &QTimer::timeout, this, [this] { rebuild(true); });
    connect(library_, &Library::assetsReset, this, [this] {
        nameOrder_.clear();
        rebuild(true);
    });
    connect(library_, &Library::foldersChanged, this, [this] { nameOrder_.clear(); }); // may respell paths
    connect(library_, &Library::assetsUpdated, this, &AssetListModel::assetsUpdated);
    connect(library_, &Library::collectionsChanged, this, [this] {
        if (scope_ == Scope::Collection) {
            scopeMembers_ = library_->collectionAssets(scopeValue_.toLongLong());
            rebuild(true);
        }
    });
    if (thumbnails_) {
        connect(thumbnails_, &ThumbnailService::ready, this, [this](qint64 assetId) {
            const int row = rowOf(assetId);
            if (row >= 0)
                emit dataChanged(index(row), index(row), {ThumbnailRole});
        });
    }
    rebuild();
}

int AssetListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(rows_.size());
}

QHash<int, QByteArray> AssetListModel::roleNames() const
{
    return {
        {IdRole, "assetId"},
        {NameRole, "name"},
        {PathRole, "path"},
        {ResolutionRole, "resolution"},
        {DetailRole, "detail"},
        {FavoriteRole, "favorite"},
        {MissingRole, "missing"},
        {ErrorRole, "error"},
        {TemporaryRole, "temporary"},
        {ThumbnailRole, "thumbnail"},
        {SelectedRole, "selected"},
        {TagsRole, "tags"},
    };
}

QString AssetListModel::thumbnailUrl(const Asset &asset) const
{
    if (!thumbnails_ || asset.missing || !asset.error.isEmpty())
        return {};
    const QString file = thumbnails_->cachePath(asset);
    if (QFileInfo::exists(file))
        return QUrl::fromLocalFile(file).toString();
    thumbnails_->request(asset, true); // It is on screen now: do it first.
    return {};
}

QVariant AssetListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= rows_.size())
        return {};
    const Asset *asset = library_->asset(rows_[index.row()]);
    if (!asset)
        return {};
    switch (role) {
    case IdRole:
        return asset->id;
    case Qt::DisplayRole:
    case NameRole:
        return asset->name();
    case PathRole:
        return asset->path;
    case ResolutionRole:
        return asset->width > 0 ? QString("%1×%2").arg(asset->width).arg(asset->height) : QString();
    case DetailRole: {
        QStringList parts;
        if (asset->width > 0)
            parts << QString("%1×%2").arg(asset->width).arg(asset->height);
        parts << asset->path.section('.', -1).toUpper() << humanSize(asset->size);
        return parts.join(" · ");
    }
    case FavoriteRole:
        return asset->favorite;
    case MissingRole:
        return asset->missing;
    case ErrorRole:
        return asset->error;
    case TemporaryRole:
        return asset->retry && !asset->missing;
    case ThumbnailRole:
        return thumbnailUrl(*asset);
    case SelectedRole:
        return selected_.contains(asset->id);
    case TagsRole:
        return asset->tags;
    }
    return {};
}

// --- Filtering and sorting ------------------------------------------------------

void AssetListModel::setScope(Scope scope, const QVariant &value)
{
    scope_ = scope;
    scopeValue_ = value;
    scopeMembers_ = scope == Scope::Collection ? library_->collectionAssets(value.toLongLong()) : QSet<qint64>();
    clearSelection();
    rebuild();
}

void AssetListModel::setSearch(const QString &text)
{
    if (text == search_)
        return;
    search_ = text;
    searchTerms_ = text.simplified().split(' ', Qt::SkipEmptyParts);
    rebuild();
}

void AssetListModel::setFormatFilter(const QString &format)
{
    if (format == formatFilter_)
        return;
    formatFilter_ = format;
    rebuild();
}

void AssetListModel::setMinimumWidth(int pixels)
{
    if (pixels == minimumWidth_)
        return;
    minimumWidth_ = pixels;
    rebuild();
}

void AssetListModel::setTagFilter(const QString &tag)
{
    if (tag == tagFilter_)
        return;
    tagFilter_ = tag;
    rebuild();
}

void AssetListModel::setFavoritesOnly(bool only)
{
    if (only == favoritesOnly_)
        return;
    favoritesOnly_ = only;
    rebuild();
}

const QVector<qint64> &AssetListModel::nameOrder()
{
    const QVector<Asset> &assets = library_->assets();
    if (nameOrder_.size() == assets.size())
        return nameOrder_;
    QCollator collator;
    collator.setNumericMode(true); // "sky2" before "sky10"
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    // The "C" locale compares plain character codes and ignores numeric mode
    // ("sky10" before "sky2"). Any real language orders digits as numbers.
    if (collator.locale().language() == QLocale::C)
        collator.setLocale(QLocale(QLocale::English, QLocale::UnitedStates));
    struct Entry {
        QCollatorSortKey key;
        const Asset *asset;
    };
    std::vector<Entry> entries;
    entries.reserve(size_t(assets.size()));
    for (const Asset &asset : assets)
        entries.push_back({collator.sortKey(asset.name()), &asset});
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        const int order = a.key.compare(b.key);
        return order != 0 ? order < 0 : a.asset->path < b.asset->path;
    });
    nameOrder_.clear();
    nameOrder_.reserve(assets.size());
    for (const Entry &entry : entries)
        nameOrder_.append(entry.asset->id);
    return nameOrder_;
}

// Closest first. Starts in name order, so that even identical or missing
// signatures have a stable tie-breaker.
QVector<qint64> AssetListModel::colorOrder(const QColor &target) const
{
    struct Match {
        qint64 id;
        double score;
    };
    const ColorMatcher matcher(target);
    QVector<Match> matches;
    matches.reserve(shownByName_.size());
    for (qint64 id : shownByName_)
        matches.append({id, matcher.score(library_->asset(id)->colors)});
    std::stable_sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) {
        return a.score > b.score;
    });
    QVector<qint64> result;
    result.reserve(matches.size());
    for (const Match &match : std::as_const(matches))
        result.append(match.id);
    return result;
}

// Only the contents of existing slots change during a drag. Keep the visible
// delegates and their image buffers alive.
void AssetListModel::replaceSlots(const QVector<qint64> &rows)
{
    if (rows == rows_)
        return;
    Q_ASSERT(rows.size() == rows_.size());
    rows_ = rows;
    for (int i = 0; i < rows.size(); ++i)
        rowById_[rows[i]] = i;
    emit dataChanged(index(0), index(count() - 1));
}

void AssetListModel::previewMatchColor(const QColor &color)
{
    if (!color.isValid() || color == previewColor_)
        return;
    if (!previewColor_.isValid())
        beforePreview_ = rows_;
    previewColor_ = color;
    replaceSlots(colorOrder(color));
}

void AssetListModel::clearPreview()
{
    previewColor_ = QColor(); // {} would select the Qt::GlobalColor assignment overload.
    beforePreview_ = {};
}

void AssetListModel::cancelColorPreview()
{
    if (!previewColor_.isValid())
        return;
    replaceSlots(beforePreview_);
    clearPreview();
}

void AssetListModel::setMatchColor(const QColor &color)
{
    if (color == matchColor_ && !previewColor_.isValid())
        return;
    const bool alreadySorted = previewColor_.isValid() && color == previewColor_;
    clearPreview();
    matchColor_ = color;
    if (!alreadySorted)
        rebuild();
}

void AssetListModel::setSort(Sort sort, bool descending)
{
    if (sort == sort_ && descending == descending_)
        return;
    sort_ = sort;
    descending_ = descending;
    rebuild();
}

bool AssetListModel::matches(const Asset &asset) const
{
    switch (scope_) {
    case Scope::All:
        break;
    case Scope::Favorites:
        if (!asset.favorite)
            return false;
        break;
    case Scope::Recent:
        if (asset.previewed == 0)
            return false;
        break;
    case Scope::Collection:
        if (!scopeMembers_.contains(asset.id))
            return false;
        break;
    case Scope::Folder:
        if (!isInside(asset.path, scopeValue_.toString()))
            return false;
        break;
    case Scope::Tag:
        if (!asset.tags.contains(scopeValue_.toString(), Qt::CaseInsensitive))
            return false;
        break;
    }
    if (favoritesOnly_ && !asset.favorite)
        return false;
    if (!formatFilter_.isEmpty() && !asset.path.endsWith('.' + formatFilter_, Qt::CaseInsensitive))
        return false;
    if (minimumWidth_ > 0 && asset.width < minimumWidth_)
        return false;
    if (!tagFilter_.isEmpty() && !asset.tags.contains(tagFilter_, Qt::CaseInsensitive))
        return false;
    for (const QString &term : searchTerms_) {
        const bool found = asset.path.contains(term, Qt::CaseInsensitive)
            || asset.note.contains(term, Qt::CaseInsensitive)
            || std::any_of(asset.tags.begin(), asset.tags.end(),
                           [&](const QString &tag) { return tag.contains(term, Qt::CaseInsensitive); });
        if (!found)
            return false;
    }
    return true;
}

void AssetListModel::rebuild(bool keepPlace)
{
    rebuildSoon_.stop();
    shownByName_.clear();
    QVector<const Asset *> shown;
    for (qint64 id : nameOrder()) {
        const Asset *asset = library_->asset(id);
        if (!matches(*asset))
            continue;
        shownByName_.append(id);
        shown.append(asset);
    }

    // `shown` is in name order; stable sorting keeps that among equals.
    const auto sortBy = [&](auto value, bool descending) {
        std::stable_sort(shown.begin(), shown.end(), [&](const Asset *a, const Asset *b) {
            return descending ? value(a) > value(b) : value(a) < value(b);
        });
    };
    if (matchColor_.isValid()) {
        // Ordered below.
    } else if (scope_ == Scope::Recent) {
        sortBy([](const Asset *asset) { return asset->previewed; }, true); // newest first, always
    } else {
        switch (sort_) {
        case Sort::Name:
            if (descending_)
                std::reverse(shown.begin(), shown.end());
            break;
        case Sort::Resolution:
            sortBy([](const Asset *asset) { return qint64(asset->width) * asset->height; }, descending_);
            break;
        case Sort::Size:
            sortBy([](const Asset *asset) { return asset->size; }, descending_);
            break;
        case Sort::Modified:
            sortBy([](const Asset *asset) { return asset->modified; }, descending_);
            break;
        case Sort::Added:
            sortBy([](const Asset *asset) { return asset->added; }, descending_);
            break;
        }
    }

    QVector<qint64> rows;
    rows.reserve(shown.size());
    for (const Asset *asset : std::as_const(shown))
        rows.append(asset->id);
    if (matchColor_.isValid())
        rows = colorOrder(matchColor_);
    if (previewColor_.isValid()) {
        // Keep rollback in sync with scans and changes to the visible set.
        beforePreview_ = rows;
        rows = colorOrder(previewColor_);
    }
    if (rows == rows_)
        return; // Nothing moved: keep the view's scroll position.

    if (!keepPlace || rows.isEmpty() || rows_.isEmpty()) {
        beginResetModel();
        setRows(rows);
        endResetModel();
    } else if (!changeInPlace(rows)) {
        refill(rows);
    }

    // Drop selected assets that are no longer listed.
    selected_.removeIf([&](qint64 id) { return !rowById_.contains(id); });
    if (!rowById_.contains(currentId_))
        currentId_ = selected_.isEmpty() ? 0 : *selected_.constBegin();
    if (!rowById_.contains(anchorId_))
        anchorId_ = currentId_;
    emit countChanged();
    emit selectionChanged();
}

void AssetListModel::setRows(const QVector<qint64> &rows)
{
    rows_ = rows;
    rowById_.clear();
    rowById_.reserve(rows_.size());
    for (int row = 0; row < rows_.size(); ++row)
        rowById_.insert(rows_[row], row);
}

// Removes and inserts only the rows that differ. False, with nothing done, when
// rows changed places or when that would take too many steps.
bool AssetListModel::changeInPlace(const QVector<qint64> &rows)
{
    constexpr int MaximumSteps = 50; // each takes time proportional to the list
    struct Range {
        int first;
        int last;
    };
    const QSet<qint64> wanted(rows.begin(), rows.end());
    QVector<Range> removals;
    QVector<qint64> staying;
    for (int row = 0; row < rows_.size(); ++row) {
        if (wanted.contains(rows_[row]))
            staying.append(rows_[row]);
        else if (!removals.isEmpty() && removals.last().last == row - 1)
            removals.last().last = row;
        else
            removals.append({row, row});
    }
    QVector<Range> insertions; // in positions of the finished list
    qsizetype next = 0;
    for (int row = 0; row < rows.size(); ++row) {
        if (next < staying.size() && staying[next] == rows[row])
            ++next;
        else if (rowById_.contains(rows[row]))
            return false; // It was listed before, in another order.
        else if (!insertions.isEmpty() && insertions.last().last == row - 1)
            insertions.last().last = row;
        else
            insertions.append({row, row});
    }
    if (removals.size() + insertions.size() > MaximumSteps)
        return false;

    for (auto range = removals.crbegin(); range != removals.crend(); ++range) {
        beginRemoveRows({}, range->first, range->last);
        QVector<qint64> left = rows_;
        left.remove(range->first, range->last - range->first + 1);
        setRows(left);
        endRemoveRows();
    }
    for (const Range &range : std::as_const(insertions)) {
        beginInsertRows({}, range.first, range.last);
        QVector<qint64> more = rows_.first(range.first);
        more += rows.sliced(range.first, range.last - range.first + 1);
        more += rows_.sliced(range.first);
        setRows(more);
        endInsertRows();
    }
    return true;
}

// Puts other contents into the rows there are, and adds or drops the difference
// at the end. Sorted by resolution or colour, the order changes several times a
// second while thumbnails are made. The view would start over from its top each
// time the model is reset; this way it stays where the user has scrolled to.
void AssetListModel::refill(const QVector<qint64> &rows)
{
    const int before = int(rows_.size());
    const int after = int(rows.size());
    if (after > before)
        beginInsertRows({}, before, after - 1);
    else if (after < before)
        beginRemoveRows({}, after, before - 1);
    setRows(rows);
    if (after > before)
        endInsertRows();
    else if (after < before)
        endRemoveRows();
    emit dataChanged(index(0), index(std::min(before, after) - 1));
}

// Changes come one by one while thumbnails are made. The timer is left alone
// when it runs already: put off by every one of them, the list would not
// follow until the last thumbnail is done.
void AssetListModel::rebuildLater()
{
    if (!rebuildSoon_.isActive())
        rebuildSoon_.start();
}

void AssetListModel::assetsUpdated(const QVector<qint64> &ids)
{
    for (qint64 id : ids) {
        const int row = rowOf(id);
        if (row >= 0)
            emit dataChanged(index(row), index(row));
    }
    // A change can move an asset in or out of what is shown (un-favouriting in
    // the favourites view, a tag typed into the search...). Refresh shortly,
    // but not on every single thumbnail that arrives.
    const bool membershipMayChange = scope_ == Scope::Favorites || scope_ == Scope::Recent || scope_ == Scope::Tag
        || !tagFilter_.isEmpty() || !searchTerms_.isEmpty() || minimumWidth_ > 0 || favoritesOnly_;
    // Sizes arrive one by one while thumbnails are made; sorted by resolution
    // the list has to follow them (rebuild() keeps still when nothing moves).
    // The same goes for colours while ordering by colour.
    if (membershipMayChange || sort_ == Sort::Resolution || matchColor_.isValid() || previewColor_.isValid())
        rebuildLater();
    if (ids.contains(currentId_))
        emit selectionChanged();
}

// --- Selection ------------------------------------------------------------------

int AssetListModel::rowOf(qint64 assetId) const
{
    return rowById_.value(assetId, -1);
}

qint64 AssetListModel::idAt(int row) const
{
    return row >= 0 && row < rows_.size() ? rows_[row] : 0;
}

QVariantList AssetListModel::ids() const
{
    QVariantList list;
    list.reserve(rows_.size());
    for (qint64 id : rows_)
        list.append(id);
    return list;
}

QVector<qint64> AssetListModel::selectedIds() const
{
    QVector<qint64> ids;
    for (qint64 id : rows_) { // in display order
        if (selected_.contains(id))
            ids.append(id);
    }
    return ids;
}

void AssetListModel::select(int row, bool toggle, bool range)
{
    if (row < 0 || row >= rows_.size())
        return;
    const qint64 id = rows_[row];
    if (const int anchor = rowOf(anchorId_); range && anchor >= 0) {
        if (!toggle)
            selected_.clear();
        for (int r = std::min(anchor, row); r <= std::max(anchor, row); ++r)
            selected_.insert(rows_[r]);
    } else if (toggle) {
        if (!selected_.remove(id))
            selected_.insert(id);
        anchorId_ = id;
    } else {
        selected_ = {id};
        anchorId_ = id;
    }
    currentId_ = selected_.contains(id) ? id : (selected_.isEmpty() ? 0 : *selected_.constBegin());
    if (!rows_.isEmpty())
        emit dataChanged(index(0), index(int(rows_.size()) - 1), {SelectedRole});
    emit selectionChanged();
}

void AssetListModel::selectAll()
{
    selected_ = QSet<qint64>(rows_.begin(), rows_.end());
    if (currentId_ == 0 && !rows_.isEmpty())
        currentId_ = rows_.first();
    if (!rows_.isEmpty())
        emit dataChanged(index(0), index(int(rows_.size()) - 1), {SelectedRole});
    emit selectionChanged();
}

void AssetListModel::clearSelection()
{
    if (selected_.isEmpty() && currentId_ == 0)
        return;
    selected_.clear();
    currentId_ = 0;
    anchorId_ = 0;
    if (!rows_.isEmpty())
        emit dataChanged(index(0), index(int(rows_.size()) - 1), {SelectedRole});
    emit selectionChanged();
}

} // namespace hdr
