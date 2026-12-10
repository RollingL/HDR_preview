#pragma once
#include "catalog.h"
#include "decode.h"
#include <QAbstractListModel>
#include <QCache>
#include <QHash>
#include <QMainWindow>
#include <QPixmap>
#include <QSortFilterProxyModel>
#include <memory>

namespace hdr {
class GalleryModel : public QAbstractListModel {
    Q_OBJECT
public:
    explicit GalleryModel(DecodeService &decoder, QObject *parent=nullptr);
    int rowCount(const QModelIndex &parent={}) const override;
    QVariant data(const QModelIndex &index, int role=Qt::DisplayRole) const override;
    void setEntries(Entries entries);
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    Qt::DropActions supportedDragActions() const override;
    const Entry &entry(int row) const { return entries_.at(row); }
    const Entries &entries() const { return entries_; }
    void thumbnailReady(const QString &path, const Entry *updated = nullptr);
    bool hasThumbnail(const Entry &entry) const;
    void clearThumbnails() { images_.clear(); thumbnailFiles_.clear(); if(rowCount())emit dataChanged(index(0,0),index(rowCount()-1,0),{Qt::DecorationRole}); }
signals:
    void thumbnailMissing(const QString &key, bool previouslyAvailable) const;
private:
    Entries entries_;
    DecodeService &decoder_;
    mutable QHash<QString,bool> thumbnailFiles_;
    mutable QCache<QString,QPixmap> images_{64*1024}; // KiB, bounded independently of library size.
};
class GalleryFilter : public QSortFilterProxyModel {
public:
    enum Sort { Name, Resolution, Size, Modified };
    explicit GalleryFilter(QObject *parent=nullptr);
    void setFilters(const QString &text,const QString &format,const QString &root,int resolution,bool favorite,int status);
    void setSort(Sort field, Qt::SortOrder order);
    void setRecent(const QStringList &paths, bool enabled);
protected:
    bool filterAcceptsRow(int row,const QModelIndex &parent) const override;
    bool lessThan(const QModelIndex &a,const QModelIndex &b) const override;
private:
    QString text_,format_,root_;
    int resolution_=0,status_=0;
    bool favorite_=false;
    Sort sort_=Name;
    Qt::SortOrder normalOrder_=Qt::AscendingOrder;
    QStringList recent_; bool recentOnly_=false;
};
class GalleryWindow : public QMainWindow {
    Q_OBJECT
public:
    GalleryWindow(Catalog &catalog, DecodeService &decoder, QWidget *parent=nullptr);
    ~GalleryWindow() override;
    void setFileOperationsBusy(bool busy);
    bool fileOperationsBusy() const;
    void setReadingPaused(bool paused);
    bool readingPaused() const;
    void resetThumbnailScheduling();
    bool readsIdle() const;
    bool resetReady() const;
    QString cacheDirectory() const;
    void setCacheDirectory(const QString &directory);
    QString sharedAssetsDirectory() const;
    QString setSharedAssetsDirectory(const QString &directory);
signals:
    void duplicatesRequested();
    void diagnosticsRequested();
    void fileOperationsCloseRequested();
    void resetRequested();
protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched,QEvent *event) override;
private:
    struct State;
    std::unique_ptr<State> s_;
};
}
