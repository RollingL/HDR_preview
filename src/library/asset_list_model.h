#pragma once
#include "library.h"
#include "thumbnail_service.h"
#include <QAbstractListModel>
#include <QColor>
#include <QSet>
#include <QTimer>

namespace hdr {

QString humanSize(qint64 bytes);

// The list of assets currently shown in the library view: one scope
// (everything, favourites, a collection, ...) narrowed by search and filters,
// in the chosen order. Also tracks which rows are selected.
class AssetListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    Q_PROPERTY(qint64 currentId READ currentId NOTIFY selectionChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        NameRole,
        PathRole,
        ResolutionRole,
        DetailRole,
        FavoriteRole,
        MissingRole,
        ErrorRole,
        TemporaryRole, // the error will be looked into again by itself
        ThumbnailRole,
        SelectedRole,
        TagsRole,
    };
    enum class Scope { All, Favorites, Recent, Collection, Folder, Tag };
    enum class Sort { Name, Resolution, Size, Modified, Added };

    AssetListModel(Library *library, ThumbnailService *thumbnails, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(rows_.size()); }

    // --- What is shown -------------------------------------------------------
    void setScope(Scope scope, const QVariant &value = {});
    Scope scope() const { return scope_; }
    QVariant scopeValue() const { return scopeValue_; }
    void setSearch(const QString &text);
    void setFormatFilter(const QString &format);   // "", "hdr" or "exr"
    void setMinimumWidth(int pixels);              // 0 = any
    void setTagFilter(const QString &tag);         // "" = any
    void setFavoritesOnly(bool only);              // narrows whatever scope is shown
    bool favoritesOnly() const { return favoritesOnly_; }
    void setSort(Sort sort, bool descending);
    // A valid colour orders the list by how close each picture is to it,
    // closest first, in place of the chosen sort. Nothing is hidden.
    void setMatchColor(const QColor &color);
    // Temporary ordering only. The toolbar and filters keep the committed value.
    Q_INVOKABLE void previewMatchColor(const QColor &color);
    Q_INVOKABLE void cancelColorPreview();
    QColor matchColor() const { return matchColor_; }
    QString search() const { return search_; }
    QString formatFilter() const { return formatFilter_; }
    int minimumWidth() const { return minimumWidth_; }
    QString tagFilter() const { return tagFilter_; }
    Sort sort() const { return sort_; }
    bool descending() const { return descending_; }

    // --- Selection ---------------------------------------------------------
    // Plain click selects one row; `toggle` (Ctrl) adds or removes it;
    // `range` (Shift) selects everything from the last clicked row.
    Q_INVOKABLE void select(int row, bool toggle = false, bool range = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE int rowOf(qint64 assetId) const;
    Q_INVOKABLE qint64 idAt(int row) const;
    // The listed assets in display order, as they are at this moment.
    Q_INVOKABLE QVariantList ids() const;
    int selectionCount() const { return int(selected_.size()); }
    qint64 currentId() const { return currentId_; }
    QVector<qint64> selectedIds() const;

signals:
    void countChanged();
    void selectionChanged();

private:
    // Works out the list anew. `keepPlace`: the user did not ask for another
    // list, assets came or went by themselves. Then the rows that stay do so
    // under the user's eyes, instead of the view starting over from the top.
    void rebuild(bool keepPlace = false);
    void rebuildLater();
    bool changeInPlace(const QVector<qint64> &rows);
    void refill(const QVector<qint64> &rows);
    void setRows(const QVector<qint64> &rows);
    const QVector<qint64> &nameOrder();
    QVector<qint64> colorOrder(const QColor &target) const;
    void replaceSlots(const QVector<qint64> &rows);
    void clearPreview();
    bool matches(const Asset &asset) const;
    void assetsUpdated(const QVector<qint64> &ids);
    QString thumbnailUrl(const Asset &asset) const;

    Library *library_;
    ThumbnailService *thumbnails_;
    QVector<qint64> rows_;
    QHash<qint64, int> rowById_;

    Scope scope_ = Scope::All;
    QVariant scopeValue_;
    QSet<qint64> scopeMembers_; // for Scope::Collection
    QString search_, formatFilter_, tagFilter_;
    QStringList searchTerms_;
    int minimumWidth_ = 0;
    bool favoritesOnly_ = false;
    Sort sort_ = Sort::Name;
    bool descending_ = false;
    QColor matchColor_; // invalid = not ordering by colour

    QColor previewColor_;
    QVector<qint64> beforePreview_;
    QVector<qint64> shownByName_; // what is listed, by name

    QSet<qint64> selected_;
    qint64 currentId_ = 0;
    qint64 anchorId_ = 0; // where selecting with Shift started
    QTimer rebuildSoon_;
    // Every asset of the library, by name. Comparing names the way people read
    // them is slow; typing in the search box should not do it again and again.
    QVector<qint64> nameOrder_;
};

} // namespace hdr
