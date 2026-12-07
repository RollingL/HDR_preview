#include "cache_settings.h"
#include "cache_store.h"
#include "gallery_shell.h"
#include "asset_widgets.h"
#include "ui_icons.h"
#include "ui_tokens.h"
#include <QStackedWidget>
#include "file_operations.h"
#include <QClipboard>
#include <QMimeData>
#include <QCloseEvent>
#include <QFutureWatcher>
#include <QtConcurrent>
#include "gallery.h"
#include "scan.h"
#include "preview.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QTimeZone>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMessageBox>
#include <QMenu>
#include <QFile>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QStyleHints>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QEvent>
#include <QSlider>
#include <QSplitter>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QThread>
#include <QToolButton>
#include <QButtonGroup>
#include <QWheelEvent>
#include <QMouseEvent>
#include <vector>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

namespace hdr {
namespace {
constexpr auto SharedAssetsDirectoryKey = "gallery/sharedAssetsDirectory";

bool validSharedAssetsDirectory(const QString &path) {
    if (path.isEmpty()) return true;
    if (!QDir::isAbsolutePath(path) || path.startsWith(":/")) return false;
#ifdef Q_OS_WIN
    if (path.startsWith("//")) {
        const auto parts = path.mid(2).split('/', Qt::KeepEmptyParts);
        return parts.size() >= 2 && !parts[0].isEmpty() && parts[0] != "." && parts[0] != ".." &&
            parts[0] != "?" && !parts[1].isEmpty() && parts[1] != "." && parts[1] != "..";
    }
    return path.size() >= 3 && path[0].isLetter() && path[1] == ':' && path[2] == '/';
#else
    return true;
#endif
}

class BrandMark final : public QLabel {
public:
    BrandMark(){setObjectName("brandMark");setFixedSize(40,40);}
protected:
    void paintEvent(QPaintEvent *) override {QPainter painter(this);ui::icon(u"aperture",QColor(ui::AccentColor),40).paint(&painter,rect());}
};
}
static QString parentDirectory(const QString &path) {
    auto parent=QFileInfo(path).absolutePath();
#ifdef Q_OS_WIN
    // QFileInfo may capitalize the drive letter; catalog keys are case-folded.
    parent=parent.toCaseFolded();
#endif
    return parent;
}

static QString stateText(const Entry &e) {
    if(e.status=="ready") return "就绪";
    if(e.status=="pending") return "等待读取";
    if(e.status=="offline") return "位置不可用";
    if(e.status=="missing") return "文件丢失 · 请检查路径";
    if(e.status=="changed") return "文件已变化 · 请刷新";
    return "读取异常";
}
GalleryModel::GalleryModel(DecodeService &decoder,QObject *p):QAbstractListModel(p),decoder_(decoder) {}
int GalleryModel::rowCount(const QModelIndex &p) const { return p.isValid()?0:int(entries_.size()); }
QVariant GalleryModel::data(const QModelIndex &i,int role) const {
    if(!i.isValid()||i.row()<0||i.row()>=entries_.size()) return {};
    const auto &e=entries_[i.row()];
    if(role==Qt::DisplayRole) return QFileInfo(entryDisplayPath(e)).fileName();
    if(role==Qt::ToolTipRole) return entryDisplayPath(e)+"\n"+stateText(e)+(e.error.isEmpty()?"":"\n"+e.error);
    if(role==Qt::DecorationRole) {
        if(e.status=="missing"||e.status=="offline"||e.status=="changed") return {};
        const auto key=cacheKey(e.path,e.version);
        if(auto *p=images_.object(key)) return *p;
        if(thumbnailFiles_.contains(key)&&!thumbnailFiles_.value(key))return {};
        QPixmap image(decoder_.thumbnailPath(e));
        if(!image.isNull()) {
            const int cost=std::max(1,int(image.width()*image.height()*4/1024));
            thumbnailFiles_.insert(key,true);images_.insert(key,new QPixmap(image),cost); return image;
        }
        const bool previouslyAvailable=thumbnailFiles_.value(key,false);
        thumbnailFiles_.insert(key,false);emit thumbnailMissing(key,previouslyAvailable);
    }
    return {};
}
bool GalleryModel::hasThumbnail(const Entry &entry) const {
    const auto key=cacheKey(entry.path,entry.version);
    auto found=thumbnailFiles_.constFind(key);
    if(found!=thumbnailFiles_.cend())return found.value();
    const bool exists=QFileInfo::exists(decoder_.thumbnailPath(entry));thumbnailFiles_.insert(key,exists);return exists;
}
Qt::ItemFlags GalleryModel::flags(const QModelIndex &index) const {return QAbstractListModel::flags(index)|(index.isValid()?Qt::ItemIsDragEnabled:Qt::NoItemFlags);}
QStringList GalleryModel::mimeTypes() const {return {"text/uri-list"};}
QMimeData *GalleryModel::mimeData(const QModelIndexList &indexes) const {Entries items;for(const auto &i:indexes)if(i.isValid()&&i.row()<entries_.size())items<<entries_[i.row()];auto *mime=new QMimeData;mime->setUrls(fileUrls(items));return mime;}
Qt::DropActions GalleryModel::supportedDragActions() const {return Qt::CopyAction;}
void GalleryModel::setEntries(Entries next) {
    bool same=next.size()==entries_.size();
    if(same) for(int i=0;i<next.size();++i) if(next[i].path!=entries_[i].path) {same=false;break;}
    if(same) {
        int first=-1,last=-1;
        for(int i=0;i<next.size();++i) {
            const auto &a=entries_[i]; const auto &b=next[i];
            if(a.displayPath!=b.displayPath||a.version!=b.version||a.favorite!=b.favorite||a.status!=b.status||a.width!=b.width||a.height!=b.height||a.error!=b.error||a.size!=b.size||a.modified!=b.modified||a.format!=b.format||a.channels!=b.channels||a.color!=b.color) {
                if(a.version!=b.version){const auto key=cacheKey(a.path,a.version);images_.remove(key);thumbnailFiles_.remove(key);}
                entries_[i]=b; if(first<0)first=i;last=i;
            }
        }
        if(first>=0)emit dataChanged(index(first),index(last));
    } else { beginResetModel(); images_.clear(); thumbnailFiles_.clear(); entries_=std::move(next); endResetModel(); }
}
void GalleryModel::thumbnailReady(const QString &path, const Entry *updated) {
    for (int row = 0; row < entries_.size(); ++row) {
        auto &entry = entries_[row];
        if (entry.path != path) continue;
        if (updated && entry.version != updated->version) return;
        const auto key = cacheKey(entry.path, entry.version);
        images_.remove(key);
        thumbnailFiles_.remove(key);
        if (updated) {
            entry = *updated;
            emit dataChanged(index(row), index(row));
        } else {
            emit dataChanged(index(row), index(row), {Qt::DecorationRole});
        }
        return;
    }
}
GalleryFilter::GalleryFilter(QObject *p):QSortFilterProxyModel(p) { setDynamicSortFilter(true); }
void GalleryFilter::setFilters(const QString &text,const QString &format,const QString &root,int resolution,bool favorite,int status) {
    const auto trimmed=text.trimmed();
    if(text_==trimmed&&format_==format&&root_==root&&resolution_==resolution&&favorite_==favorite&&status_==status)return;
    beginFilterChange(); text_=trimmed;format_=format;root_=root;resolution_=resolution;favorite_=favorite;status_=status;endFilterChange();
}
void GalleryFilter::setSort(Sort s,Qt::SortOrder order) {
    normalOrder_=order;const auto effective=recentOnly_?Qt::AscendingOrder:order;
    if(sort_==s&&sortColumn()==0&&sortOrder()==effective)return;
    sort_=s;invalidate();sort(0,effective);
}
void GalleryFilter::setRecent(const QStringList &paths,bool enabled) {
    if(recent_==paths&&recentOnly_==enabled)return;
    beginFilterChange();recent_=paths;recentOnly_=enabled;endFilterChange();invalidate();sort(0,recentOnly_?Qt::AscendingOrder:normalOrder_);
}
bool GalleryFilter::filterAcceptsRow(int row,const QModelIndex &) const {
    const auto &e=static_cast<GalleryModel*>(sourceModel())->entry(row);
    if(recentOnly_&&!recent_.contains(e.path)) return false;
    if(!text_.isEmpty()&&!e.path.contains(text_,Qt::CaseInsensitive)) return false;
    if(!format_.isEmpty()&&e.format.compare(format_,Qt::CaseInsensitive)!=0) return false;
    if(!root_.isEmpty()&&!inside(e.path,root_)) return false;
    if(favorite_&&!e.favorite) return false;
    const int side=std::max(e.width,e.height);
    if(resolution_==1&&(side==0||side>=4096)) return false;
    if(resolution_==2&&(side<4096||side>=8192)) return false;
    if(resolution_==3&&(side<8192||side>=16384)) return false;
    if(resolution_==4&&side<16384) return false;
    if(resolution_==5&&side!=0) return false;
    if(status_==1&&e.status!="ready") return false;
    if(status_==2&&(e.status=="ready"||e.status=="pending")) return false;
    if(status_==3&&e.status!="pending") return false;
    if(status_==4&&e.status!="offline"&&e.status!="missing") return false;
    return true;
}
bool GalleryFilter::lessThan(const QModelIndex &a,const QModelIndex &b) const {
    auto *m=static_cast<GalleryModel*>(sourceModel());const auto &x=m->entry(a.row()),&y=m->entry(b.row());
    if(recentOnly_) return recent_.indexOf(x.path)<recent_.indexOf(y.path);
    qint64 vx=0,vy=0;
    if(sort_==Resolution) {vx=qint64(x.width)*x.height;vy=qint64(y.width)*y.height;}
    if(sort_==Size) {vx=x.size;vy=y.size;}
    if(sort_==Modified) {vx=x.modified;vy=y.modified;}
    if(vx!=vy) return vx<vy;
    const int n=QString::compare(QFileInfo(x.path).fileName(),QFileInfo(y.path).fileName(),Qt::CaseInsensitive);
    return n==0?x.path<y.path:n<0;
}
namespace {
struct RefreshResult { Entries expected,updated;QString error; };
// Disk metadata and cache invalidation never run on the GUI thread.
RefreshResult prepareRefresh(const Entries &entries,const QStringList &roots,const QString &cache,const Cancel &cancel) {
    RefreshResult result;
    const auto cacheRoot=QDir::cleanPath(QDir(cache).absoluteFilePath(".."));
    QHash<QString,bool> available;
    for(const auto &root:roots){if(cancel->load())return {};available.insert(root,QFileInfo(root).isDir());}
    for(const auto &original:entries) {
        if(cancel->load())return {};
        Entry entry=original;
        if(!CacheStore::removeThumbnail(cacheRoot,cacheKey(original.path,original.version),&result.error))return result;
        QFileInfo info(entry.path);const auto version=fileVersion(entry.path);
        if(version.isEmpty()) {
            bool offline=entry.status=="offline";
            for(const auto &root:roots)if(inside(entry.path,root)&&!available.value(root))offline=true;
            entry.status=offline?"offline":"missing";entry.error="刷新失败：文件丢失或位置不可用。";
        } else {
            entry.version=version;entry.displayPath=displayPathForFile(entry.path);
            entry.size=info.size();entry.modified=info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch();entry.format=info.suffix().toLower();
            if(cancel->load())return {};
            if(entry.version!=original.version&&!CacheStore::removeThumbnail(cacheRoot,cacheKey(entry.path,entry.version),&result.error))return result;
            entry.status="pending";entry.error.clear();
        }
        result.expected<<original;result.updated<<entry;
    }
    return result;
}
}
struct GalleryWindow::State {
    GalleryWindow *window; Catalog &catalog; DecodeService &decoder; ScanService scanner;
    ScanService sharedScanner;
    QString sharedDirectory;
    QString sharedScanDirectory,sharedFailure;
    QHash<QString, Entry> sharedEntries, sharedScanEntries;
    bool sharedView = false, sharedScanning = false, sharedScanPending = false;
    int sharedScanErrors = 0,sharedErrors = 0;
    QPushButton *sharedButton;
    QWidget *bulkToolbar;
    QList<QAction *> libraryFileActions;
    QFutureWatcher<FileOperationResults> sharedCopy;
    Cancel sharedCopyCancel;
    PreviewDialog *preview=nullptr;
    Entry previewEntry;
    QString previewOrigin;
    bool recordPreviewPending=false;
    GalleryModel model; GalleryFilter filter;
    QListView *view; QLineEdit *search; QComboBox *format,*resolution,*sort;QToolButton *ascending,*descending;Qt::SortOrder sortOrder=Qt::AscendingOrder;QSlider *thumbnailSize;int wheelRemainder=0;QString selectedRoot;QCheckBox *favorites;
    QTreeWidget *directoryTree; QPushButton *allButton,*recentButton,*clearRecent,*missingBanner;bool missingOnly=false;int missingCount=0; AssetInspector *details; GalleryShell *shell; QStackedWidget *pages; QLabel *emptyState; QPushButton *favoritesNav; bool listMode=false; QLabel *count,*tasks; QPushButton *refresh,*cancel,*add,*remove,*exclude,*pause;QList<QPushButton*> bulkButtons;QTimer reload,tick,searchDelay,detailsRefresh,viewLayout;bool reloading=false;
    struct Slot { DecodeService *service; quint64 running=0; QString path; bool shared=false; };
    std::vector<std::unique_ptr<DecodeService>> owned; std::vector<Slot> workers;
    QFutureWatcher<RefreshResult> refreshWorker;QTimer refreshWait;Cancel refreshCancel;Entries refreshPending;quint64 refreshSerial=0;bool refreshInFlight=false;
    bool scanActive=false,pruneUnavailable=false;QStringList scanScope,scanExcluded,unavailableDirectories;
    Cancel trashCancel;bool fileBusy=false,wasPaused=false,suppressScanResults=false;QPushButton *duplicates=nullptr;
    bool editing=false,readingPaused=false; int backgroundCursor=0;QSet<QString> attempted;int processed=0; QStringList displayedDirectories; Entries manualQueue;
    State(GalleryWindow *w,Catalog &c,DecodeService &d):window(w),catalog(c),decoder(d),scanner(w),sharedScanner(w),model(d,w),filter(w) {
        sharedDirectory = QDir::fromNativeSeparators(QSettings().value(SharedAssetsDirectoryKey).toString());
        if (!validSharedAssetsDirectory(sharedDirectory)) sharedDirectory.clear();
        QObject::connect(&model,&GalleryModel::thumbnailMissing,w,[this](const QString &key,bool previouslyAvailable){if(previouslyAvailable)attempted.remove(key);tick.start();});
    }
    Entries selected() const {Entries out;for(const auto &i:view->selectionModel()->selectedIndexes())out<<model.entry(filter.mapToSource(i).row());return out;}
    void applyFilters() {
        const bool recent = recentButton->isChecked();
        const bool library = !sharedView && !recent && selectedRoot.isEmpty() && !missingOnly;
        clearRecent->setVisible(recent);
        clearRecent->setEnabled(!catalog.recentPaths().isEmpty());
        favoritesNav->setChecked(library && favorites->isChecked());
        allButton->setChecked(library && !favorites->isChecked());
        sharedButton->setChecked(sharedView);
        filter.setSort(static_cast<GalleryFilter::Sort>(sort->currentIndex()),sortOrder);
        filter.setRecent(catalog.recentPaths(), recent);
        filter.setFilters(search->text(),format->currentData().toString(),selectedRoot,resolution->currentIndex(),favorites->isChecked(),missingOnly?4:0);
        updateMissingBanner();updateSummary();tick.start();
    }
    void updateMissingBanner() {missingBanner->setVisible(!sharedView&&(missingCount>0||missingOnly));missingBanner->setChecked(missingOnly);missingBanner->setText(missingOnly?QString("正在查看全部丢失或离线素材 · %1 项").arg(missingCount):QString("%1 个素材丢失或位置不可用 · 点击查看全部").arg(missingCount));}
    void updateSummary(qsizetype selectedCount=-1) {
        if(selectedCount<0)selectedCount=view->selectionModel()->selectedIndexes().size();
        count->setText(QString("已选择 %1 项，共 %2 项").arg(selectedCount).arg(filter.rowCount()));
        for(auto *button:bulkButtons)button->setEnabled(selectedCount>0&&(button->objectName()!="retryButton"||!fileBusy));
        pages->setCurrentIndex(filter.rowCount()?0:1);
        if (!sharedView) {
            emptyState->setText(model.rowCount()?"没有匹配的素材\n调整搜索或筛选条件，或点击全部素材。":"添加文件夹，开始浏览素材\n只建立索引，原文件保留在原位置。");
        } else if (sharedDirectory.isEmpty()) {
            emptyState->setText("在设置中填写公用素材目录。");
        } else if (sharedScanning) {
            emptyState->setText("正在读取公用素材…");
        } else if (model.rowCount()==0&&(!sharedFailure.isEmpty()||sharedErrors)) {
            emptyState->setText(sharedFailure.isEmpty()?QString("无法读取公用素材。请检查共享目录和访问权限。"):sharedFailure);
        } else {
            emptyState->setText(model.rowCount() ? "没有匹配的素材。" : "公用目录中没有 HDR 或 EXR 素材。");
        }
    }
    void showDetails() {
        if(reloading)return;
        detailsRefresh.stop();
        const auto indexes=view->selectionModel()->selectedIndexes();
        const Entry *entry=nullptr;QPixmap thumbnail;
        if(!indexes.isEmpty()) {
            const auto source=filter.mapToSource(indexes.front());
            if(source.isValid()){entry=&model.entry(source.row());thumbnail=indexes.front().data(Qt::DecorationRole).value<QPixmap>();}
        }
        details->setEntry(entry,thumbnail,indexes.size(),!sharedView);updateSummary(indexes.size());
    }
    void updateViewSize() {
        const int value=std::min(thumbnailSize->value(),std::max(100,view->viewport()->width()-12));
        const QSize grid=listMode?QSize(std::max(100,view->viewport()->width()-8),76):QSize(value,(value-32)*2/3+114);
        const QSize icon(value-14,value*2/3);
        if(view->gridSize()!=grid)view->setGridSize(grid);
        if(view->iconSize()!=icon)view->setIconSize(icon);
        tick.start();
    }
    void reloadCatalog() {
        const QString current=selectedRoot;const QStringList roots=catalog.roots();
        auto entries=catalog.entries(); QSet<QString> directories;
        for(const auto &p:roots) directories.insert(p);
        for(const auto &e:entries) for(const auto &r:roots) if(inside(e.path,r)) {
            QString p=parentDirectory(e.path);
            while(inside(p,r)) {directories.insert(p);if(p==r)break;const auto next=parentDirectory(p);if(next==p)break;p=next;}
        }
        QStringList ordered=directories.values();std::sort(ordered.begin(),ordered.end());
        if(ordered!=displayedDirectories||directoryTree->topLevelItemCount()==0) {
            displayedDirectories=ordered;QSet<QString> expanded;
            QTreeWidgetItemIterator it(directoryTree);while(*it){if((*it)->isExpanded())expanded.insert((*it)->data(0,Qt::UserRole).toString());++it;}
            QSignalBlocker blockTree(directoryTree);directoryTree->clear();QHash<QString,QTreeWidgetItem*> nodes;
            for(const auto &p:ordered) {
                auto *parent=nodes.value(parentDirectory(p));
                auto *item=parent?new QTreeWidgetItem(parent):new QTreeWidgetItem(directoryTree);
                item->setIcon(0,ui::icon(u"folder"));item->setText(0,parent?QFileInfo(catalog.displayPath(p)).fileName():catalog.displayPath(p));item->setToolTip(0,catalog.displayPath(p));item->setData(0,Qt::UserRole,p);nodes.insert(p,item);
                item->setExpanded(expanded.contains(p)||roots.contains(p));
            }
            directoryTree->setCurrentItem(nodes.value(current,nullptr));if(!nodes.contains(current))selectedRoot.clear();
        }
        QTreeWidgetItemIterator labels(directoryTree);while(*labels){auto *item=*labels;const auto key=item->data(0,Qt::UserRole).toString();if(!key.isEmpty()){const auto label=catalog.displayPath(key);item->setText(0,item->parent()?QFileInfo(label).fileName():label);item->setToolTip(0,label);}++labels;}
        int missing=0;for(const auto &e:entries)if(e.status=="missing"||e.status=="offline")++missing;
        missingCount=missing;updateMissingBanner();
        if (!sharedView) replaceEntries(std::move(entries));
    }
    void replaceEntries(Entries entries) {
        reloading=true;
        QSet<QString> paths;for(const auto &i:view->selectionModel()->selectedIndexes())paths.insert(model.entry(filter.mapToSource(i).row()).path);
        QSet<QString> currentKeys,currentPaths;
        for(const auto &e:entries){currentKeys.insert(cacheKey(e.path,e.version));currentPaths.insert(e.path);}
        for(auto &slot:workers)if(slot.running&&slot.shared==sharedView&&!currentPaths.contains(slot.path)){slot.running=0;slot.path.clear();slot.service->cancelAll();}
        if (!sharedView) manualQueue.erase(std::remove_if(manualQueue.begin(),manualQueue.end(),[&](const Entry &e){return !currentPaths.contains(e.path);}),manualQueue.end());
        attempted.intersect(currentKeys);
        // Pending is an index state, independent of a surviving PNG on disk.
        // Offline recovery / explicit retry must refresh metadata even when pixels are cached.
        QHash<QString,QString> previousStates;
        for(const auto &e:model.entries())previousStates.insert(cacheKey(e.path,e.version),e.status);
        for(const auto &e:entries)if(e.status=="pending"&&previousStates.value(cacheKey(e.path,e.version))!="pending")attempted.remove(cacheKey(e.path,e.version));
        model.setEntries(std::move(entries));
        // Reset only occurs when paths are added/removed. Restore multi-selection by stable path.
        QItemSelection selection;int start=-1;
        for(int i=0;i<=filter.rowCount();++i) {
            const bool selected=i<filter.rowCount()&&paths.contains(model.entry(filter.mapToSource(filter.index(i,0)).row()).path);
            if(selected&&start<0)start=i;
            if(!selected&&start>=0){selection.select(filter.index(start,0),filter.index(i-1,0));start=-1;}
        }
        view->selectionModel()->select(selection,QItemSelectionModel::ClearAndSelect);applyFilters();reloading=false;showDetails();
    }
    void clearDirectorySelection() {
        selectedRoot.clear();
        QSignalBlocker block(directoryTree);
        directoryTree->clearSelection();
        directoryTree->setCurrentItem(nullptr);
    }
    void clearFilters() {
        search->clear();
        format->setCurrentIndex(0);
        resolution->setCurrentIndex(0);
        favorites->setChecked(false);
    }
    void setSharedView(bool active) {
        if (sharedView == active) return;
        sharedView = active;
        const QList<QWidget *> libraryWidgets{add, exclude, remove, favorites, bulkToolbar};
        for (auto *widget : libraryWidgets) widget->setVisible(!active);
        for (auto *action : libraryFileActions) action->setVisible(!active);
        if (active) replaceEntries(sharedEntries.values());
        else reloadCatalog();
        updateProgress();
    }
    void scanShared() {
        if (sharedDirectory.isEmpty() || fileBusy) return;
        if (sharedScanning) {
            sharedScanPending = true;
            return;
        }
        sharedScanning = true;
        sharedScanEntries.clear();
        sharedScanErrors = 0;
        sharedFailure.clear();
        sharedScanDirectory=sharedDirectory;
        sharedScanner.start({sharedDirectory}, {}, {},decoder.cacheDirectory());
        if (sharedView) updateSummary();
        updateProgress();
    }
    void finishSharedScan(bool canceled) {
        sharedScanning = false;
        if (!canceled) {
            for (auto &entry : sharedScanEntries) {
                const auto previous = sharedEntries.constFind(entry.path);
                if (previous != sharedEntries.cend() && previous->version == entry.version && previous->status == "ready") {
                    const auto label = entry.displayPath;
                    entry = *previous;
                    entry.displayPath = label;
                }
            }
            sharedEntries.swap(sharedScanEntries);
            sharedErrors=sharedScanErrors;
        }
        sharedScanEntries.clear();
        if (sharedView) replaceEntries(sharedEntries.values());
        if (std::exchange(sharedScanPending, false)) scanShared();
        updateProgress();
    }
    void sharedDecoded(const DecodeResult &result) {
        auto entry = sharedEntries.find(result.path);
        if (entry == sharedEntries.end() || entry->version != result.version) return;
        if (result.error.isEmpty()) {
            entry->width = result.metadata["width"].toInt();
            entry->height = result.metadata["height"].toInt();
            entry->channels = result.metadata["channels"].toInt();
            entry->color = result.metadata["color"].toString();
            entry->status = "ready";
        } else {
            entry->status = result.code;
        }
        entry->error = result.error;
        if (sharedView) model.thumbnailReady(result.path, &entry.value());
    }
    void previewSourceChanged(const Entry &expected,bool fromShared,const QString &origin,const DecodeResult &result) {
        auto next=expected;
        next.status=result.code;next.error=result.error;
        const auto newVersion=result.metadata["sourceVersion"].toString();
        if(result.code=="changed"&&!newVersion.isEmpty()&&newVersion!=expected.version) {
            next.version=newVersion;
            next.size=result.metadata["sourceSize"].toInteger();
            next.modified=result.metadata["sourceModified"].toInteger();
            next.width=next.height=next.channels=0;next.color.clear();
            next.status="pending";next.error.clear();
        }
        if(fromShared) {
            auto current=sharedEntries.find(expected.path);
            if(origin!=sharedDirectory||current==sharedEntries.end()||current->version!=expected.version)return;
            if(sharedScanning){sharedScanPending=true;sharedScanner.cancel();}
            *current=next;
        } else {
            Entries applied;
            if(!catalog.refreshEntries({expected},{next},&applied)||applied.isEmpty())return;
            if(scanActive){suppressScanResults=true;scanner.cancel();}
        }
        for(auto &slot:workers)if(slot.running&&slot.shared==fromShared&&slot.path==expected.path) {
            slot.running=0;slot.path.clear();slot.service->cancelAll();
        }
        if(fromShared) {
            if(sharedView)replaceEntries(sharedEntries.values());
        } else {reload.stop();reloadCatalog();}
    }
    void beginSharedCopy() {
        if (sharedView || fileBusy) return;
        const auto entries = selected();
        if (entries.isEmpty()) return;
        const auto directory = sharedDirectory;
        if (directory.isEmpty()) {
            window->statusBar()->showMessage("请先在设置中填写公用素材目录。", 8000);
            return;
        }
        window->setFileOperationsBusy(true);
        sharedCopyCancel = std::make_shared<std::atomic_bool>(false);
        cancel->show();
        cancel->setEnabled(true);
        updateProgress();
        sharedCopy.setFuture(QtConcurrent::run(copyToSharedAssets, entries, directory, sharedCopyCancel));
    }
    void finishSharedCopy() {
        const auto results = sharedCopy.result();
        int copied = 0, canceled = 0;
        QStringList errors,leftovers;
        for (const auto &result : results) {
            if (result.success) ++copied;
            else if (result.code == "canceled") ++canceled;
            else errors << result.displayPath + "\n" + result.error;
            if(!result.remainingTemporaryPath.isEmpty())leftovers<<result.remainingTemporaryPath;
        }
        window->setFileOperationsBusy(false);
        scanShared();
        QString message = QString("已复制 %1 项到公用素材。").arg(copied);
        if (canceled) message += QString("已取消 %1 项。").arg(canceled);
        window->statusBar()->showMessage(message, 10000);
        if (!errors.isEmpty()||!leftovers.isEmpty()) {
            if(errors.size()==1)message+="\n"+errors.front();
            else if(!errors.isEmpty())message+=QString("\n有 %1 项未复制。").arg(errors.size());
            if(leftovers.size()==1)message+="\n无法清理临时文件\n"+leftovers.front();
            else if(!leftovers.isEmpty())message+=QString("\n有 %1 个临时文件未清理。").arg(leftovers.size());
            QMessageBox report(QMessageBox::Warning, "添加到公用素材", {}, QMessageBox::Ok, window);
            report.setTextFormat(Qt::PlainText);
            report.setText(message);
            report.setObjectName("sharedAssetsCopyReport");
            QStringList details;
            if(errors.size()>1)details<<errors;
            if(leftovers.size()>1)details<<leftovers;
            if(!details.isEmpty())report.setDetailedText(details.join("\n\n"));
            report.exec();
        }
    }
    void scan(const QStringList &scope={},bool prune=false) {if(editing||fileBusy||scanActive||scanner.busy()||refreshInFlight||!refreshPending.isEmpty())return;scanActive=true;pruneUnavailable=prune;unavailableDirectories.clear();scanScope=scope.isEmpty()?catalog.roots():scope;scanExcluded=catalog.exclusions();suppressScanResults=false;duplicates->setEnabled(false);attempted.clear();refresh->setEnabled(false);add->setEnabled(false);remove->setEnabled(false);exclude->setEnabled(false);tasks->setText("正在扫描…");scanner.start(scanScope,scanExcluded,catalog.entries());}
    void cleanUnavailableDirectories() {
        Entries entries;
        for(const auto &entry:catalog.entries()) {
            bool scoped=false,unavailable=false,excluded=false;
            for(const auto &root:scanScope)if(inside(entry.path,root))scoped=true;
            for(const auto &root:unavailableDirectories)if(inside(entry.path,root))unavailable=true;
            for(const auto &root:scanExcluded)if(inside(entry.path,root))excluded=true;
            if(scoped&&unavailable&&!excluded)entries<<entry;
        }
        unavailableDirectories.clear();pruneUnavailable=false;
        if(entries.isEmpty())return;
        window->setFileOperationsBusy(true);
        tasks->setText("正在清理不可访问目录的图库记录和缩略图…");
        auto *watcher=new QFutureWatcher<FileOperationResults>(window);
        QObject::connect(watcher,&QFutureWatcher<FileOperationResults>::finished,window,[this,watcher]{
            const auto results=watcher->result();QStringList removed,errors;
            for(const auto &result:results)if(result.success)removed<<result.path;else errors<<result.displayPath+"："+result.error;
            const bool updated=catalog.removeFiles(removed);
            reload.stop();reloadCatalog();
            watcher->deleteLater();window->setFileOperationsBusy(false);
            window->statusBar()->showMessage(QString("扫描完成：清理不可访问素材 %1 项，失败 %2 项。原文件未改动。")
                .arg(updated?removed.size():0).arg(errors.size()+(updated?0:removed.size())),15000);
            if(!errors.isEmpty())QMessageBox::warning(window,"部分缩略图未清理", "未清理的项目保留记录，可再次刷新重试。\n"+errors.mid(0,5).join("\n"));
        });
        const auto root=QDir::cleanPath(QDir(decoder.cacheDirectory()).absoluteFilePath(".."));
        watcher->setFuture(QtConcurrent::run([entries,root]{
            FileOperationResults results;
            for(const auto &entry:entries) {
                FileOperationResult result{entry.path,entryDisplayPath(entry),"unavailable",{},false};
                result.success=CacheStore::removeThumbnail(root,cacheKey(entry.path,entry.version),&result.error);
                results<<result;
            }
            return results;
        }));
    }
    bool decodersIdle() const {return std::all_of(workers.begin(),workers.end(),[](const Slot &slot){return slot.service->isIdle();});}
    void cancelRefresh() {
        ++refreshSerial;if(refreshCancel)refreshCancel->store(true);
        refreshPending.clear();refreshWait.stop();
    }
    void requestRefresh() {
        if(fileBusy||sharedView)return;
        const auto entries=selected();if(entries.isEmpty())return;
        // Drain the older scan before a selected refresh can publish a newer version.
        if(scanActive){suppressScanResults=true;scanner.cancel();}
        cancelRefresh();refreshPending=entries;
        QSet<QString> paths;for(const auto &e:entries){paths.insert(e.path);attempted.remove(cacheKey(e.path,e.version));}
        manualQueue.erase(std::remove_if(manualQueue.begin(),manualQueue.end(),[&](const Entry &e){return paths.contains(e.path);}),manualQueue.end());
        // Wait for terminated readers before deleting any thumbnail. Preserve
        // unrelated explicit work, and let automatic work resume afterwards.
        for(auto &slot:workers) {
            if(slot.running)for(const auto &e:model.entries())if(e.path==slot.path){
                attempted.remove(cacheKey(e.path,e.version));
                if(readingPaused&&!paths.contains(e.path))manualQueue<<e;
                break;
            }
            slot.running=0;slot.path.clear();slot.service->cancelAll();
        }
        tick.stop();refreshWait.start();updateProgress();
    }
    void finishRefresh() {refreshInFlight=false;tick.start();updateProgress();}
    void beginRefresh() {
        if(refreshPending.isEmpty()){refreshWait.stop();return;}
        if(refreshInFlight||scanActive||scanner.busy()||!decodersIdle())return;
        refreshWait.stop();
        const auto entries=std::move(refreshPending);refreshPending.clear();
        const auto roots=catalog.roots(),exclusions=catalog.exclusions();
        const auto cache=decoder.cacheDirectory();const auto serial=refreshSerial;
        refreshCancel=std::make_shared<std::atomic_bool>(false);const auto cancel=refreshCancel;
        // One completion connection per request, removed before reuse.
        QObject::disconnect(&refreshWorker,nullptr,window,nullptr);
        QObject::connect(&refreshWorker,&QFutureWatcher<RefreshResult>::finished,window,[this,serial,cancel,roots,exclusions,cache]{
            if(serial!=refreshSerial||cancel->load()){finishRefresh();return;}
            const auto result=refreshWorker.result();
            if(cache!=decoder.cacheDirectory()||roots!=catalog.roots()||exclusions!=catalog.exclusions()){finishRefresh();return;}
            if(!result.error.isEmpty()){window->statusBar()->showMessage("刷新所选失败："+result.error,10000);finishRefresh();return;}
            Entries applied;
            if(catalog.refreshEntries(result.expected,result.updated,&applied)) {
                for(const auto &e:applied) {
                    attempted.remove(cacheKey(e.path,e.version));
                    if(e.status=="pending")manualQueue<<e;
                }
                // Update immediately so no old model version is rescheduled.
                reload.stop();reloadCatalog();model.clearThumbnails();
            }
            finishRefresh();
        });
        refreshInFlight=true;
        refreshWorker.setFuture(QtConcurrent::run([entries,roots,cache,cancel]{return prepareRefresh(entries,roots,cache,cancel);}));
    }
    void cancelReads() {
        cancelRefresh();manualQueue.clear();
        for(auto &slot:workers) {
            if(slot.running)for(const auto &e:model.entries())if(e.path==slot.path)attempted.remove(cacheKey(e.path,e.version));
            slot.running=0;slot.path.clear();slot.service->cancelAll();
        }
        tick.stop();
    }
    void updateProgress() {
        const bool canScan=!fileBusy&&!scanActive&&!scanner.busy()&&!refreshInFlight&&refreshPending.isEmpty();
        for(auto *button:{add,remove,exclude})button->setEnabled(canScan);
        refresh->setEnabled(sharedView ? !fileBusy && !sharedScanning && !sharedDirectory.isEmpty() : canScan);
        if (fileBusy) {
            if (sharedCopyCancel) tasks->setText(sharedCopyCancel->load() ? "正在取消复制…" : "正在复制到公用素材…");
            else tasks->setText(trashCancel?"正在移入回收站… · 可取消剩余操作":"正在执行文件操作…");
            return;
        }
        if (sharedView && sharedScanning) {tasks->setText("正在读取公用素材…");return;}
        if(sharedView&&!sharedFailure.isEmpty()){tasks->setText(sharedFailure);return;}
        if (!sharedView && scanner.busy()) return;
        int active=0;for(const auto &slot:workers)if(slot.running)++active;
        window->setProperty("activeDecodeTasks",active);
        if(!refreshPending.isEmpty()||refreshInFlight){tasks->setText("正在检查所选文件并更新缩略图缓存…");return;}
        auto status=readingPaused?(active?QString("自动读取已暂停 · 正在刷新所选 %1 项").arg(active):QString("自动读取已暂停 · 可使用刷新所选")):active?QString("生成缩略图 · %1 个并行任务 · 本次完成 %2 项").arg(active).arg(processed):QString("就绪 · 本次已读取 %1 项").arg(processed);
        if(sharedView&&sharedErrors)status+=QString(" · %1 个目录未读取").arg(sharedErrors);
        tasks->setText(status);
    }
    void schedule() {
        if(fileBusy||!refreshPending.isEmpty()||refreshInFlight)return;
        if(readingPaused&&manualQueue.isEmpty()){updateProgress();return;}
        constexpr int limit=4;
        const int stepX=std::max(16,view->gridSize().width()/2),stepY=std::max(16,view->gridSize().height()/2);
        const int columns=std::max(1,view->viewport()->width()/std::max(1,view->gridSize().width()));QSet<int> visibleRows;
        for(int y=0;y<view->viewport()->height();y+=stepY)for(int x=0;x<view->viewport()->width();x+=stepX) {
            const auto i=view->indexAt(QPoint(x,y));if(!i.isValid())continue;
            for(int r=std::max(0,i.row()-columns);r<=std::min(filter.rowCount()-1,i.row()+columns);++r)visibleRows.insert(r);
        }
        auto candidates=visibleRows.values();std::sort(candidates.begin(),candidates.end());
        auto wanted=[this](const Entry &e){for(const auto &slot:workers)if(slot.running&&slot.path==e.path)return false;return (e.status=="pending"||e.status=="ready")&&!attempted.contains(cacheKey(e.path,e.version))&&(e.status=="pending"||!model.hasThumbnail(e));};
        for(int slotIndex=0;slotIndex<limit;++slotIndex) {
            auto &slot=workers[slotIndex];if(slot.running)continue;
            if(!manualQueue.isEmpty()) {const auto e=manualQueue.takeFirst();attempted.insert(cacheKey(e.path,e.version));slot.path=e.path;slot.shared=false;slot.running=slot.service->request(e);continue;}
            if(readingPaused)continue;
            const Entry *next=nullptr;
            for(int i:candidates){const auto &e=model.entry(filter.mapToSource(filter.index(i,0)).row());if(wanted(e)){next=&e;break;}}
            if(!next)for(int n=0;n<model.rowCount();++n){backgroundCursor%=std::max(1,model.rowCount());const auto &e=model.entry(backgroundCursor++);if(wanted(e)){next=&e;break;}}
            if(!next)break;attempted.insert(cacheKey(next->path,next->version));slot.path=next->path;slot.shared=sharedView;slot.running=slot.service->request(*next);
        }
        updateProgress();
    }

};

GalleryWindow::GalleryWindow(Catalog &catalog,DecodeService &decoder,QWidget *parent):QMainWindow(parent),s_(std::make_unique<State>(this,catalog,decoder)) {
    auto &s=*s_;setWindowTitle("HDR Shelf · 素材库");resize(1672,940);setMinimumSize(960,620);
    s.shell=new GalleryShell(this);setCentralWidget(s.shell);
    auto *heading=s.shell->header;auto *tools=s.shell->tools;auto *combinedFilters=s.shell->filters;
    auto *filterGroup=new QWidget;auto *filters=new FlowLayout(filterGroup);filters->setSpacing(12);combinedFilters->addWidget(filterGroup);
    auto *sortGroup=new QWidget;auto *sorting=new FlowLayout(sortGroup);sorting->setSpacing(10);sortGroup->setObjectName("sortingGroup");combinedFilters->addWidget(sortGroup);
    auto *bulkGroup=new QWidget;s.bulkToolbar=bulkGroup;bulkGroup->setObjectName("batchToolbar");auto *bulk=new FlowLayout(bulkGroup);auto *sideLayout=s.shell->navigation;auto *layout=s.shell->content;
    auto *brand=new QWidget;brand->setObjectName("brandHeader");auto *brandRow=new QHBoxLayout(brand);brandRow->setContentsMargins(12,0,8,30);brandRow->setSpacing(0);
    auto *mark=new BrandMark;brandRow->addWidget(mark,0,Qt::AlignVCenter);brandRow->addSpacing(20);
    auto *brandText=new QVBoxLayout;brandText->setSpacing(6);auto *title=new QLabel("HDR Shelf");title->setObjectName("appTitle");brandText->addWidget(title);auto *subtitle=new QLabel("光影素材库");subtitle->setObjectName("appSubtitle");brandText->addWidget(subtitle);brandRow->addLayout(brandText);brandRow->addStretch();sideLayout->addWidget(brand);
    auto nav=[&](const QString &text,const char *name,QStringView iconName){auto *b=new QPushButton(text);b->setObjectName(name);b->setProperty("nav",true);b->setCheckable(true);b->setIcon(ui::icon(iconName));b->setIconSize({22,22});connect(b,&QPushButton::toggled,b,[b,name=iconName.toString()](bool checked){b->setIcon(ui::icon(name,checked?QColor(Qt::white):QColor()));});sideLayout->addWidget(b);return b;};
    s.allButton=nav("全部素材","allMaterialsButton",u"grid-2x2");s.allButton->setChecked(true);
    s.recentButton=nav("最近预览","recentButton",u"clock");sideLayout->removeWidget(s.recentButton);
    auto *recentRow=new QWidget;recentRow->setObjectName("recentNavigationRow");auto *recentLayout=new QHBoxLayout(recentRow);recentLayout->setContentsMargins(0,0,0,0);recentLayout->setSpacing(4);
    recentLayout->addWidget(s.recentButton,1);s.clearRecent=new QPushButton("清空");s.clearRecent->setObjectName("clearRecentButton");s.clearRecent->setProperty("role","quiet");s.clearRecent->setToolTip("清空最近预览记录；素材与收藏保持不变");s.clearRecent->setAccessibleName("清空最近预览记录");s.clearRecent->hide();recentLayout->addWidget(s.clearRecent);sideLayout->addWidget(recentRow);
    connect(s.clearRecent,&QPushButton::clicked,this,[&s]{s.catalog.clearRecent();s.applyFilters();});
    s.favoritesNav=nav("收藏","favoritesNavButton",u"star");
    s.sharedButton=nav("公用素材","sharedAssetsButton",u"hard-drive");
    s.duplicates=nav("文件查重","duplicatesButton",u"files");s.duplicates->setCheckable(false);
    sideLayout->addSpacing(20);auto *folderTitle=new QLabel("文件夹");folderTitle->setObjectName("sectionLabel");sideLayout->addWidget(folderTitle);
    s.directoryTree=new QTreeWidget;s.directoryTree->setObjectName("directoryTree");s.directoryTree->setHeaderHidden(true);s.directoryTree->setMinimumWidth(0);s.directoryTree->setIndentation(18);s.directoryTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);s.directoryTree->setTextElideMode(Qt::ElideMiddle);sideLayout->addWidget(s.directoryTree,1);
    s.search=new SearchField;s.search->setPlaceholderText("搜索文件名或路径…");s.search->setObjectName("searchEdit");s.search->setMinimumWidth(160);s.search->setClearButtonEnabled(true);s.search->setMaximumWidth(ui::SearchWidth);s.search->setFixedHeight(ui::SearchHeight);heading->addWidget(s.search,0,Qt::AlignVCenter);heading->addStretch(1);
    auto tool=[&](QStringView iconName,const QString &tip,const char *name){auto *b=new QToolButton;b->setIcon(ui::icon(iconName));b->setToolTip(tip);b->setAccessibleName(tip);b->setObjectName(name);connect(b,&QToolButton::toggled,b,[b,name=iconName.toString()](bool checked){b->setIcon(ui::icon(name,checked?QColor(Qt::white):QColor()));});heading->addWidget(b);return b;};
    auto *gridMode=tool(u"grid-2x2","网格视图","gridModeButton"),*listMode=tool(u"list","列表视图","listModeButton");auto *segments=new QWidget;segments->setObjectName("viewSegments");auto *segmentsLayout=new QHBoxLayout(segments);segmentsLayout->setContentsMargins(4,4,4,4);segmentsLayout->setSpacing(2);heading->removeWidget(gridMode);heading->removeWidget(listMode);segmentsLayout->addWidget(gridMode);segmentsLayout->addWidget(listMode);heading->addWidget(segments);auto *viewModes=new QButtonGroup(this);viewModes->setExclusive(true);for(auto *b:{gridMode,listMode}){b->setCheckable(true);viewModes->addButton(b);}gridMode->setChecked(true);
    auto *smaller=tool(u"minus","缩小缩略图","smallerThumbnailsButton");auto *size=new QSlider(Qt::Horizontal);s.thumbnailSize=size;size->setObjectName("thumbnailSize");size->setAccessibleName("缩略图大小");size->setRange(128,320);size->setFixedWidth(148);heading->addWidget(size);auto *larger=tool(u"plus","放大缩略图","largerThumbnailsButton");
    smaller->setProperty("role","quiet");larger->setProperty("role","quiet");
    connect(smaller,&QToolButton::clicked,this,[size]{size->setValue(size->value()-16);});connect(larger,&QToolButton::clicked,this,[size]{size->setValue(size->value()+16);});
    auto button=[&](const QString &title,const char *name,QStringView iconName){auto *b=new QPushButton(ui::icon(iconName),title);b->setObjectName(name);b->setIconSize({20,20});tools->addWidget(b);return b;};
    s.add=button("添加文件夹","addFolderButton",u"plus");s.add->setIcon(ui::icon(u"plus",QColor(Qt::white)));s.exclude=button("排除子目录","excludeFolderButton",u"folder");s.refresh=button("刷新扫描","refreshButton",u"refresh-cw");s.pause=button("暂停读取","pauseReadingButton",u"pause");s.pause->setCheckable(true);
    s.remove=new QPushButton(ui::icon(u"folder-minus"),"移除目录");s.remove->setObjectName("removeFolderButton");s.remove->setProperty("role","quiet");sideLayout->addWidget(s.remove);
    auto combo=[&](const char *name){auto *c=new QComboBox;c->setObjectName(name);filters->addWidget(c);return c;};
    s.format=combo("formatFilter");s.format->setAccessibleName("筛选格式");s.format->setToolTip("筛选素材格式");s.format->addItem("所有格式",QString());s.format->addItem("HDR","hdr");s.format->addItem("EXR","exr");
    s.resolution=combo("resolutionFilter");s.resolution->setAccessibleName("筛选分辨率");s.resolution->addItems({"所有分辨率","小于 4K","4K–8K","8K–16K","16K 及以上","尚未读取"});s.resolution->setToolTip("按图像长边像素数分组；4K = 4096 像素");
    s.favorites=new QCheckBox("仅收藏");s.favorites->setObjectName("favoriteFilter");filters->addWidget(s.favorites);
    s.sort=new QComboBox;s.sort->setObjectName("sortCombo");s.sort->setAccessibleName("排序方式");s.sort->setToolTip("排序字段");s.sort->addItems({"名称","分辨率","文件大小","修改时间"});sorting->addWidget(s.sort);
    auto *directions=new QButtonGroup(this);directions->setExclusive(true);
    auto direction=[&](const char *name,QStringView iconName,const QString &tip){auto *b=new QToolButton;b->setObjectName(name);b->setIcon(ui::icon(iconName));b->setToolTip(tip);b->setAccessibleName(tip);b->setCheckable(true);connect(b,&QToolButton::toggled,b,[b,name=iconName.toString()](bool checked){b->setIcon(ui::icon(name,checked?QColor(Qt::white):QColor()));});directions->addButton(b);sorting->addWidget(b);return b;};
    s.ascending=direction("sortAscendingButton",u"arrow-up","升序");s.ascending->setChecked(true);s.descending=direction("sortDescendingButton",u"arrow-down","降序");
    auto *fileMenu=new QMenu(this);fileMenu->setObjectName("fileContextMenu");
    auto *favorite=fileMenu->addAction(ui::icon(u"star"),"收藏所选");favorite->setObjectName("favoriteAction");
    auto *unfavorite=fileMenu->addAction("取消收藏");unfavorite->setObjectName("unfavoriteAction");
    auto *retry=fileMenu->addAction(ui::icon(u"refresh-cw"),"刷新所选");retry->setObjectName("refreshSelectedAction");fileMenu->addSeparator();
    for(const auto &pair:{std::pair<QAction*,const char*>{favorite,"favoriteButton"},{unfavorite,"unfavoriteButton"},{retry,"retryButton"}}){auto *b=new QPushButton(pair.first->text());b->setObjectName(pair.second);bulk->addWidget(b);s.bulkButtons<<b;connect(b,&QPushButton::clicked,pair.first,&QAction::trigger);}
    auto *copyPaths=fileMenu->addAction(ui::icon(u"copy"),"复制所选路径");copyPaths->setObjectName("copyPathsAction");
    auto *reveal=fileMenu->addAction(ui::icon(u"folder-open"),"打开所在文件夹");reveal->setObjectName("revealFileAction");
    auto *share=fileMenu->addAction(ui::icon(u"folder-plus"),"添加到公用素材");share->setObjectName("addToSharedAssetsAction");fileMenu->addSeparator();
    auto *trash=fileMenu->addAction(ui::icon(u"trash-2"),"删除文件");trash->setObjectName("trashFilesAction");
    s.libraryFileActions={favorite,unfavorite,retry,share,trash};
    connect(s.duplicates,&QPushButton::clicked,this,[this,&s]{if(!s.fileBusy&&!s.scanner.busy())emit duplicatesRequested();});
    s.missingBanner=new QPushButton;s.missingBanner->setObjectName("missingBanner");s.missingBanner->setCheckable(true);layout->addWidget(s.missingBanner);
    s.count=new QLabel;s.count->setObjectName("selectionSummary");layout->addWidget(new SummaryRow(s.count,bulkGroup));
    s.pages=new QStackedWidget;layout->addWidget(s.pages,1);s.view=new QListView;s.view->setObjectName("galleryView");s.pages->addWidget(s.view);s.emptyState=new QLabel;s.emptyState->setObjectName("galleryEmptyState");s.emptyState->setAlignment(Qt::AlignCenter);s.emptyState->setWordWrap(true);s.pages->addWidget(s.emptyState);
    s.view->setViewMode(QListView::IconMode);s.view->setResizeMode(QListView::Adjust);s.view->setMovement(QListView::Static);s.view->setDragEnabled(true);s.view->setDragDropMode(QAbstractItemView::DragOnly);s.view->setDefaultDropAction(Qt::CopyAction);s.view->setSelectionMode(QAbstractItemView::ExtendedSelection);s.view->setUniformItemSizes(true);s.view->setLayoutMode(QListView::Batched);s.view->setBatchSize(128);s.view->setSpacing(0);s.view->setMouseTracking(true);s.view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);s.view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);s.view->setItemDelegate(new AssetDelegate(s.view));
    s.filter.setSourceModel(&s.model);s.view->setModel(&s.filter);s.details=new AssetInspector;s.shell->inspector->addWidget(s.details);
    auto changeViewMode=[&s](bool list){
        s.listMode=list;s.view->setViewMode(list?QListView::ListMode:QListView::IconMode);
        // Qt resets dragEnabled/acceptDrops when changing QListView mode, even
        // when Static movement was explicitly set for fixed asset positions.
        s.view->setDragDropMode(QAbstractItemView::DragOnly);s.view->setDefaultDropAction(Qt::CopyAction);
        s.view->setAcceptDrops(false);s.view->viewport()->setAcceptDrops(false);s.view->setDragEnabled(!s.fileBusy);
        s.updateViewSize();
    };
    connect(listMode,&QToolButton::clicked,this,[changeViewMode]{changeViewMode(true);});
    connect(gridMode,&QToolButton::clicked,this,[changeViewMode]{changeViewMode(false);});
    s.tasks=new QLabel("就绪");s.tasks->setObjectName("galleryTaskStatus");statusBar()->addWidget(s.tasks,1);s.cancel=new QPushButton("取消文件操作");s.cancel->setObjectName("cancelFileOperationButton");statusBar()->addPermanentWidget(s.cancel);s.cancel->hide();
    s.detailsRefresh.setSingleShot(true);s.detailsRefresh.setInterval(0);
    connect(&s.model,&QAbstractItemModel::dataChanged,this,[&s]{if(!s.reloading)s.detailsRefresh.start();});
    connect(&s.detailsRefresh,&QTimer::timeout,this,[&s]{s.showDetails();});
    s.reload.setSingleShot(true);s.reload.setInterval(100);s.tick.setSingleShot(true);s.tick.setInterval(0);s.searchDelay.setSingleShot(true);s.searchDelay.setInterval(150);
    connect(&catalog,&Catalog::changed,this,[&s]{if(!s.reload.isActive())s.reload.start();});connect(&s.reload,&QTimer::timeout,this,[&s]{s.reloadCatalog();});
    connect(&catalog,&Catalog::failure,this,[this](const QString &error){QMessageBox::warning(this,"图库操作失败",error);});
    s.viewLayout.setSingleShot(true);s.viewLayout.setInterval(16);connect(&s.viewLayout,&QTimer::timeout,this,[&s]{s.updateViewSize();});
    s.refreshWait.setInterval(10);connect(&s.refreshWait,&QTimer::timeout,this,[&s]{s.beginRefresh();});
    connect(&s.tick,&QTimer::timeout,this,[&s]{s.schedule();});connect(s.view->verticalScrollBar(),&QScrollBar::valueChanged,this,[&s]{s.tick.start();});s.view->viewport()->installEventFilter(this);
    connect(s.search,&QLineEdit::textChanged,this,[&s]{s.searchDelay.start();});connect(&s.searchDelay,&QTimer::timeout,this,[&s]{s.applyFilters();});
    for(auto *c:{s.format,s.resolution})connect(c,&QComboBox::currentIndexChanged,this,[&s]{s.applyFilters();});connect(s.favorites,&QCheckBox::toggled,this,[&s]{s.applyFilters();});
    auto sortingChanged=[&s]{s.filter.setSort(static_cast<GalleryFilter::Sort>(s.sort->currentIndex()),s.sortOrder);s.tick.start();};connect(s.sort,&QComboBox::currentIndexChanged,this,sortingChanged);connect(s.ascending,&QToolButton::clicked,this,[&s,sortingChanged]{s.sortOrder=Qt::AscendingOrder;sortingChanged();});connect(s.descending,&QToolButton::clicked,this,[&s,sortingChanged]{s.sortOrder=Qt::DescendingOrder;sortingChanged();});sortingChanged();
    connect(size,&QSlider::valueChanged,this,[&s](int value){s.updateViewSize();QSettings().setValue("gallery/thumbnailSize",value);});size->setValue(QSettings().value("gallery/thumbnailSize",ui::DefaultThumbnailSize).toInt());s.updateViewSize();
    connect(s.favoritesNav,&QPushButton::clicked,this,[&s](bool checked){if(checked){s.allButton->click();s.favorites->setChecked(true);}else s.favorites->setChecked(false);});

    connect(s.directoryTree,&QTreeWidget::currentItemChanged,this,[&s](QTreeWidgetItem *item){
        if(!item)return;s.missingOnly=false;s.selectedRoot=item->data(0,Qt::UserRole).toString();s.recentButton->setChecked(false);s.setSharedView(false);s.applyFilters();
    });
    connect(s.recentButton,&QPushButton::toggled,this,[&s](bool active){
        if(active){s.missingOnly=false;s.favorites->setChecked(false);s.clearDirectorySelection();s.setSharedView(false);}
        s.applyFilters();s.sort->setEnabled(!active);s.ascending->setEnabled(!active);s.descending->setEnabled(!active);
    });
    connect(s.allButton,&QPushButton::clicked,this,[&s]{
        s.missingOnly=false;s.recentButton->setChecked(false);s.clearDirectorySelection();s.clearFilters();s.setSharedView(false);s.applyFilters();
    });
    connect(s.sharedButton, &QPushButton::clicked, this, [&s] {
        if (!s.sharedView) {
            s.missingOnly = false;
            s.recentButton->setChecked(false);
            s.clearDirectorySelection();
            s.clearFilters();
            s.setSharedView(true);
        }
        s.sharedButton->setChecked(true);
        if (!s.sharedScanning) s.scanShared();
    });
    connect(s.missingBanner,&QPushButton::clicked,this,[&s]{
        s.missingOnly=true;s.recentButton->setChecked(false);s.clearDirectorySelection();s.clearFilters();s.applyFilters();
    });
    connect(s.view->selectionModel(),&QItemSelectionModel::selectionChanged,this,[&s]{s.showDetails();});connect(s.view,&QListView::doubleClicked,this,[this,&s](const QModelIndex &i){
        if(s.fileBusy)return;
        if(s.preview&&s.preview->isVisible()){s.preview->raise();return;}
        const auto source=s.filter.mapToSource(i);
        if(!source.isValid())return;
        const auto e=s.model.entry(source.row());
        s.previewEntry=e;
        s.previewOrigin=s.sharedView?s.sharedDirectory:QString();
        s.recordPreviewPending=!s.sharedView&&!s.recentButton->isChecked();
        QStringList roots;
        if(s.sharedView)roots<<s.previewOrigin;
        else for(const auto &root:s.catalog.roots())if(inside(e.path,root))roots<<root;
        if(!s.preview) {
            s.preview=new PreviewDialog({},-1,s.decoder.cacheDirectory(),this);
            connect(s.preview,&PreviewDialog::sourceInvalidated,this,[&s](const DecodeResult &result){
                s.previewSourceChanged(s.previewEntry,!s.previewOrigin.isEmpty(),s.previewOrigin,result);
            });
            connect(s.preview,&PreviewDialog::imageDisplayed,this,[&s](int){
                if(std::exchange(s.recordPreviewPending,false))s.catalog.recordPreview(s.previewEntry.path);
            });
        }
        s.preview->openEntry(e,s.decoder.cacheDirectory(),roots);});
    connect(favorite,&QAction::triggered,this,[&s]{if(!s.sharedView)s.catalog.setFavorites(s.selected(),true);});connect(unfavorite,&QAction::triggered,this,[&s]{if(!s.sharedView)s.catalog.setFavorites(s.selected(),false);});
    connect(retry,&QAction::triggered,this,[&s]{s.requestRefresh();});
    connect(copyPaths,&QAction::triggered,this,[&s]{QApplication::clipboard()->setText(filePathsText(s.selected()));});
    connect(reveal,&QAction::triggered,this,[this,&s]{
        const auto entries=s.selected();if(entries.isEmpty())return;const auto entry=entries.front();
        auto *watcher=new QFutureWatcher<bool>(this);
        connect(watcher,&QFutureWatcher<bool>::finished,this,[this,watcher]{const bool opened=watcher->result();watcher->deleteLater();if(!opened)QMessageBox::warning(this,"无法打开文件夹","文件已丢失、位置不可用，或系统未能打开所在文件夹。");});
        watcher->setFuture(QtConcurrent::run([entry]{return QFileInfo::exists(entry.path)&&revealFile(entryDisplayPath(entry));}));
    });
    connect(trash,&QAction::triggered,this,[this,&s]{
        const auto entries=s.selected();if(entries.isEmpty()||s.fileBusy||s.sharedView)return;
        setFileOperationsBusy(true);
        QDialog confirm(this);confirm.setWindowTitle("删除文件");confirm.setObjectName("trashConfirmation");confirm.resize(660,440);
        QVBoxLayout confirmLayout(&confirm);QLabel question(QString("删除以下 %1 项？现存文件移入回收站；丢失、离线或无权限访问的文件仅清理图库记录和缩略图，不改动源文件。").arg(entries.size()),&confirm);question.setWordWrap(true);confirmLayout.addWidget(&question);
        QTextEdit paths(&confirm);paths.setObjectName("trashConfirmationPaths");paths.setReadOnly(true);paths.setPlainText(filePathsText(entries));confirmLayout.addWidget(&paths);
        QDialogButtonBox buttons(QDialogButtonBox::Yes|QDialogButtonBox::No,&confirm);buttons.button(QDialogButtonBox::Yes)->setText("删除文件");buttons.button(QDialogButtonBox::Yes)->setDefault(false);buttons.button(QDialogButtonBox::Yes)->setAutoDefault(false);buttons.button(QDialogButtonBox::No)->setText("取消");buttons.button(QDialogButtonBox::No)->setDefault(true);buttons.button(QDialogButtonBox::No)->setFocus();confirmLayout.addWidget(&buttons);
        connect(buttons.button(QDialogButtonBox::Yes),&QPushButton::clicked,&confirm,&QDialog::accept);connect(buttons.button(QDialogButtonBox::No),&QPushButton::clicked,&confirm,&QDialog::reject);
        if(confirm.exec()!=QDialog::Accepted){setFileOperationsBusy(false);return;}
        s.trashCancel=std::make_shared<std::atomic_bool>(false);s.cancel->show();s.cancel->setEnabled(true);s.updateProgress();
        auto *watcher=new QFutureWatcher<FileOperationResults>(this);
        connect(watcher,&QFutureWatcher<FileOperationResults>::finished,this,[this,&s,watcher]{
            const auto results=watcher->result();int success=0,missing=0;QStringList lines,removed;
            for(const auto &r:results){if(r.success){++success;if(r.code=="unavailable")++missing;removed<<r.path;}lines<<QString("%1 · %2%3").arg(r.success?(r.code=="unavailable"?"已清理不可访问记录":"已移入回收站"):"失败",r.displayPath,r.success?QString():"\n"+r.error);}
            const bool indexUpdated=s.catalog.removeFiles(removed);s.reload.stop();s.reloadCatalog();watcher->deleteLater();setFileOperationsBusy(false);
            QMessageBox report(QMessageBox::Information,"文件操作结果",QString("已移入回收站 %1 项，已清理不可访问记录 %2 项，失败 %3 项。").arg(success-missing).arg(missing).arg(results.size()-success),QMessageBox::Ok,this);if(!indexUpdated)report.setInformativeText("图库记录清理失败，请刷新图库后重试。已成功移入回收站的文件可从系统回收站恢复。");report.setDetailedText(lines.join("\n"));report.exec();
        });
        watcher->setFuture(QtConcurrent::run([entries,cancel=s.trashCancel,cache=s.decoder.cacheDirectory()]{
            auto results=trashFiles(entries,cancel);
            const auto root=QDir::cleanPath(QDir(cache).absoluteFilePath(".."));
            QHash<QString,QString> keys;
            for(const auto &entry:entries)keys.insert(entry.path,cacheKey(entry.path,entry.version));
            for(auto &result:results)if(result.success) {
                QString error;
                if(!CacheStore::removeThumbnail(root,keys.value(result.path),&error)) {
                    result.success=false;result.error="源文件不可访问或已移入回收站，但缩略图清理失败，保留记录供重试："+error;result.code="cache_failed";
                }
            }
            return results;
        }));
    });
    connect(share, &QAction::triggered, this, [&s] { s.beginSharedCopy(); });
    connect(&s.sharedCopy, &QFutureWatcher<FileOperationResults>::finished, this, [&s] { s.finishSharedCopy(); });
    s.view->setContextMenuPolicy(Qt::CustomContextMenu);connect(s.view,&QWidget::customContextMenuRequested,this,[&s,fileMenu](const QPoint &point){
        if(s.fileBusy)return;const auto clicked=s.view->indexAt(point);if(!clicked.isValid())return;
        if(!s.view->selectionModel()->isSelected(clicked))s.view->selectionModel()->setCurrentIndex(clicked,QItemSelectionModel::ClearAndSelect);
        if(!s.selected().isEmpty())fileMenu->exec(s.view->viewport()->mapToGlobal(point));
    });
    connect(s.details,&AssetInspector::requestOpen,this,[&s]{const auto rows=s.view->selectionModel()->selectedIndexes();if(!rows.isEmpty())emit s.view->doubleClicked(rows.front());});
    connect(s.details,&AssetInspector::requestFavorite,this,[&s,favorite,unfavorite]{auto rows=s.selected();if(!rows.isEmpty())(rows.front().favorite?unfavorite:favorite)->trigger();});
    connect(s.details,&AssetInspector::requestCopy,copyPaths,&QAction::trigger);
    connect(s.details,&AssetInspector::requestMenu,this,[fileMenu]{fileMenu->exec(QCursor::pos());});
    connect(s.refresh,&QPushButton::clicked,this,[&s]{if(s.sharedView)s.scanShared();else s.scan({},true);});
    connect(s.cancel,&QPushButton::clicked,this,[&s]{
        const auto cancellation=s.sharedCopyCancel ? s.sharedCopyCancel : s.trashCancel;
        if(!cancellation)return;
        cancellation->store(true);s.cancel->setEnabled(false);
        s.tasks->setText(s.sharedCopyCancel ? "正在取消复制…" : "正在完成当前项目；其余操作将取消…");
    });
    connect(s.add,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);const auto p=QFileDialog::getExistingDirectory(this,"添加素材文件夹");if(p.isEmpty())return;auto excluded=s.catalog.exclusions();if(excluded.removeAll(normalizedPath(p)))s.catalog.setExclusions(excluded);s.catalog.addRoot(p);QTimer::singleShot(0,this,[&s]{s.scan();});});
    auto removeDirectory=[this,&s](const QString &p){
        if(p.isEmpty()||s.fileBusy||s.scanActive||s.scanner.busy()||s.refreshInFlight||!s.refreshPending.isEmpty())return;
        QScopedValueRollback guard(s.editing,true);const bool root=s.catalog.roots().contains(p);
        const auto text=root?QString("取消管理以下目录及其索引？原文件不会删除。\n"):QString("将以下子目录加入排除列表并取消管理？原文件不会删除。\n");
        if(QMessageBox::question(this,"移除素材目录",text+s.catalog.displayPath(p))!=QMessageBox::Yes)return;
        if(root)s.catalog.removeRoot(p);
        bool covered=!root;for(const auto &other:s.catalog.roots())if(inside(p,other))covered=true;
        if(covered){auto excluded=s.catalog.exclusions();if(!excluded.contains(p))excluded<<p;s.catalog.setExclusions(excluded);}
    };
    connect(s.remove,&QPushButton::clicked,this,[&s,removeDirectory]{removeDirectory(s.selectedRoot);});
    s.directoryTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(s.directoryTree,&QWidget::customContextMenuRequested,this,[&s,removeDirectory](const QPoint &position){
        auto *item=s.directoryTree->itemAt(position);if(!item)return;
        const auto path=item->data(0,Qt::UserRole).toString();if(path.isEmpty())return;
        s.directoryTree->setCurrentItem(item);QMenu menu(s.directoryTree);menu.setObjectName("directoryContextMenu");
        auto *action=menu.addAction(s.catalog.roots().contains(path)?"移除目录":"移除子目录（加入排除）");action->setObjectName("removeDirectoryAction");action->setEnabled(!s.scanActive&&!s.scanner.busy()&&!s.fileBusy&&!s.refreshInFlight&&s.refreshPending.isEmpty());
        auto *refresh=menu.addAction("刷新扫描选定目录");refresh->setObjectName("refreshDirectoryAction");refresh->setEnabled(!s.scanActive&&!s.scanner.busy()&&!s.fileBusy&&!s.refreshInFlight&&s.refreshPending.isEmpty());
        const auto chosen=menu.exec(s.directoryTree->viewport()->mapToGlobal(position));if(chosen==action)removeDirectory(path);else if(chosen==refresh)s.scan({path},true);
    });
    connect(s.exclude,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);QDialog dialog(this);dialog.setWindowTitle("排除子目录");dialog.resize(620,340);QVBoxLayout box(&dialog);QLabel hint("排除目录及所有子目录；不会删除磁盘文件。",&dialog);box.addWidget(&hint);QListWidget paths(&dialog);for(const auto &p:s.catalog.exclusions()){auto *item=new QListWidgetItem(s.catalog.displayPath(p),&paths);item->setData(Qt::UserRole,p);}box.addWidget(&paths);QHBoxLayout row;QPushButton add("添加排除目录",&dialog),remove("移除所选排除项",&dialog);row.addWidget(&add);row.addWidget(&remove);box.addLayout(&row);QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);box.addWidget(&buttons);connect(&add,&QPushButton::clicked,&dialog,[&]{auto p=QFileDialog::getExistingDirectory(&dialog,"选择排除目录");if(p.isEmpty())return;const auto key=normalizedPath(p);for(int i=0;i<paths.count();++i)if(paths.item(i)->data(Qt::UserRole).toString()==key)return;auto *item=new QListWidgetItem(p,&paths);item->setData(Qt::UserRole,key);});connect(&remove,&QPushButton::clicked,&dialog,[&]{delete paths.takeItem(paths.currentRow());});connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()==QDialog::Accepted){QStringList values;for(int i=0;i<paths.count();++i)values<<paths.item(i)->data(Qt::UserRole).toString();s.catalog.setExclusions(values);QTimer::singleShot(0,this,[&s]{s.scan();});}});
    connect(&s.scanner,&ScanService::batch,this,[&s](const Entries &entries){if(!s.fileBusy&&!s.suppressScanResults)s.catalog.upsert(entries);});connect(&s.scanner,&ScanService::unavailableBatch,this,[&s](const QStringList &paths,const QString &status,const QString &error){if(!s.fileBusy&&!s.suppressScanResults)s.catalog.setStatuses(paths,status,error);});
    connect(&s.scanner,&ScanService::unavailableDirectories,this,[&s](const QStringList &paths){if(s.scanActive&&s.pruneUnavailable&&!s.fileBusy&&!s.suppressScanResults)s.unavailableDirectories=paths;});
    connect(&s.scanner,&ScanService::progress,this,[&s](int files,int errors){if(s.fileBusy||s.suppressScanResults||s.sharedView)return;s.tasks->setText(QString("扫描：%1 个素材 · %2 个目录错误").arg(files).arg(errors));});
    connect(&s.scanner,&ScanService::failed,this,[this,&s](const QString &error){if(!s.suppressScanResults&&!s.fileBusy)statusBar()->showMessage(error,10000);});
    connect(&s.scanner,&ScanService::finished,this,[&s](bool canceled){const bool clean=s.scanActive&&s.pruneUnavailable&&!canceled&&!s.suppressScanResults&&!s.fileBusy;s.scanActive=false;s.suppressScanResults=false;if(!clean){s.unavailableDirectories.clear();s.pruneUnavailable=false;}if(s.fileBusy)return;s.refresh->setEnabled(true);s.cancel->setEnabled(false);s.add->setEnabled(true);s.remove->setEnabled(true);s.exclude->setEnabled(true);s.pause->setEnabled(true);s.duplicates->setEnabled(true);s.tasks->setText(canceled?"扫描已取消，保留已完成结果":"扫描完成；缩略图和信息继续逐项读取");s.reload.start();s.updateProgress();if(clean)s.cleanUnavailableDirectories();});
    connect(&s.sharedScanner, &ScanService::batch, this, [&s](const Entries &entries) {
        for (const auto &entry : entries) s.sharedScanEntries.insert(entry.path, entry);
    });
    connect(&s.sharedScanner, &ScanService::progress, this, [&s](int, int errors) {
        s.sharedScanErrors = errors;
    });
    connect(&s.sharedScanner,&ScanService::failed,this,[&s](const QString &error){
        if(s.sharedScanDirectory==s.sharedDirectory)s.sharedFailure=error;
    });
    connect(&s.sharedScanner, &ScanService::finished, this, [&s](bool canceled) { s.finishSharedScan(canceled); });
    s.workers.push_back({&decoder});for(int i=1;i<4;++i){s.owned.push_back(std::make_unique<DecodeService>(QFileInfo(decoder.thumbnailPath(Entry{})).absolutePath()));s.workers.push_back({s.owned.back().get()});}
    for(int i=0;i<4;++i)connect(s.workers[i].service,&DecodeService::ready,this,[&s,i](const DecodeResult &r){
        auto &slot=s.workers[i];if(r.id!=slot.running)return;slot.running=0;
        if(slot.shared)s.sharedDecoded(r);
        else {s.catalog.decoded(r);if(!s.sharedView)s.model.thumbnailReady(r.path);}
        ++s.processed;s.tick.start();
    });
    connect(s.pause,&QPushButton::toggled,this,[this](bool paused){setReadingPaused(paused);});

    auto *diagnostics=new QPushButton("导出诊断…",this);diagnostics->setObjectName("diagnosticsButton");diagnostics->setToolTip("导出版本和错误日志，可能包含本地路径；分享前请检查内容。");diagnostics->setProperty("role","quiet");statusBar()->addPermanentWidget(diagnostics);connect(diagnostics,&QPushButton::clicked,this,&GalleryWindow::diagnosticsRequested);
    auto *cacheSettings=new QPushButton("设置…",this);cacheSettings->setObjectName("cacheSettingsButton");
    auto *separator=new QFrame;separator->setFrameShape(QFrame::VLine);separator->setFixedHeight(26);heading->addWidget(separator);heading->addWidget(cacheSettings);cacheSettings->setProperty("role","quiet");cacheSettings->setText("");cacheSettings->setIcon(ui::icon(u"settings"));cacheSettings->setToolTip("设置");cacheSettings->setAccessibleName("设置");
    connect(cacheSettings,&QPushButton::clicked,this,[this]{CacheSettingsDialog dialog(*this);dialog.exec();});
    restoreGeometry(QSettings().value("gallery/geometry").toByteArray());
    s.reloadCatalog();
}
void GalleryWindow::setFileOperationsBusy(bool busy) {
    auto &s=*s_;if(s.fileBusy==busy)return;
    if(busy){s.wasPaused=s.readingPaused;s.fileBusy=true;s.suppressScanResults=true;s.scanner.cancel();s.sharedScanner.cancel();s.sharedScanPending=false;setReadingPaused(true);}
    else {s.trashCancel.reset();s.sharedCopyCancel.reset();s.cancel->hide();s.fileBusy=false;setReadingPaused(s.wasPaused);s.reload.start();}
    for(auto *button:{s.add,s.remove,s.exclude,s.refresh,s.pause,s.duplicates})button->setEnabled(!busy&&!s.scanner.busy());
    s.updateSummary();
    if(auto *cache=findChild<QPushButton*>("cacheSettingsButton"))cache->setEnabled(!busy);
    s.view->setDragEnabled(!busy);s.updateProgress();
}
bool GalleryWindow::fileOperationsBusy() const {return s_->fileBusy;}
void GalleryWindow::closeEvent(QCloseEvent *event) {if(s_->fileBusy){emit fileOperationsCloseRequested();statusBar()->showMessage("请等待文件操作完成，或取消剩余操作后再退出。",5000);event->ignore();return;}QMainWindow::closeEvent(event);}
void GalleryWindow::setReadingPaused(bool paused) {
    auto &s=*s_;s.readingPaused=paused;
    {QSignalBlocker block(s.pause);s.pause->setChecked(paused);}
    s.pause->setText(paused?"继续读取":"暂停读取");s.pause->setIcon(ui::icon(paused?u"play":u"pause"));
    if(paused)s.cancelReads();else s.tick.start();
    s.updateProgress();
}
bool GalleryWindow::readingPaused() const {return s_->readingPaused;}
void GalleryWindow::resetThumbnailScheduling() {
    auto &s=*s_;s.cancelReads();s.attempted.clear();s.backgroundCursor=0;s.model.clearThumbnails();
    if(!s.readingPaused)s.tick.start();
}
bool GalleryWindow::readsIdle() const {
    return s_->refreshPending.isEmpty()&&!s_->refreshInFlight&&s_->decodersIdle()&&(!s_->preview||s_->preview->isIdle());
}
bool GalleryWindow::resetReady() const {return readsIdle()&&!s_->scanner.busy()&&!s_->sharedScanner.busy();}
QString GalleryWindow::cacheDirectory() const {return s_->decoder.cacheDirectory();}
QString GalleryWindow::sharedAssetsDirectory() const { return s_->sharedDirectory; }
QString GalleryWindow::setSharedAssetsDirectory(const QString &directory) {
    auto &s = *s_;
    auto path = QDir::fromNativeSeparators(directory.trimmed());
    if (!path.isEmpty()) path = QDir::cleanPath(path);
    if (!validSharedAssetsDirectory(path)) return "请输入共享文件夹的绝对路径。";
    if (path == s.sharedDirectory) return {};
    if (s.fileBusy) return "请等待文件操作完成后再修改目录。";
    QSettings settings;
    settings.setValue(SharedAssetsDirectoryKey, path);
    settings.sync();
    if (settings.status() != QSettings::NoError) return "无法保存公用素材目录。";
    s.sharedScanner.cancel();
    s.sharedScanPending = false;
    s.sharedDirectory = path;
    s.sharedErrors=0;s.sharedFailure.clear();
    s.sharedEntries.clear();
    s.scanShared();
    if (s.sharedView) s.replaceEntries({});
    s.updateProgress();
    return {};
}
void GalleryWindow::setCacheDirectory(const QString &directory) {
    s_->cancelReads();for(auto &slot:s_->workers)slot.service->setCacheDirectory(directory);
    s_->decoder.trimCache();
    resetThumbnailScheduling();
}
GalleryWindow::~GalleryWindow() {
    delete s_->preview;
    s_->sharedScanner.cancel();
    QObject::disconnect(&s_->sharedScanner,nullptr,this,nullptr);
    if (s_->sharedCopyCancel) s_->sharedCopyCancel->store(true);
    QObject::disconnect(&s_->sharedCopy,nullptr,this,nullptr);
    s_->sharedCopy.waitForFinished();
    s_->cancelRefresh();QObject::disconnect(&s_->refreshWorker,nullptr,this,nullptr);s_->refreshWorker.waitForFinished();QSettings().setValue("gallery/geometry",saveGeometry());for(auto &slot:s_->workers)slot.service->cancelAll();
}
bool GalleryWindow::eventFilter(QObject *watched,QEvent *event) {
    if(s_&&watched==s_->view->viewport()&&!s_->listMode&&event->type()==QEvent::MouseButtonPress){
        auto *mouse=static_cast<QMouseEvent*>(event);const auto index=s_->view->indexAt(mouse->position().toPoint());
        if(mouse->button()==Qt::LeftButton&&index.isValid()){
            const auto rect=s_->view->visualRect(index);const QRect hit(rect.left()+13,rect.top()+13,20,20);
            if(hit.contains(mouse->position().toPoint())){s_->view->selectionModel()->setCurrentIndex(index,QItemSelectionModel::NoUpdate);s_->view->selectionModel()->select(index,QItemSelectionModel::Toggle);return true;}
        }
    }
    if(s_&&watched==s_->view->viewport()&&event->type()==QEvent::Wheel){
        auto *wheel=static_cast<QWheelEvent*>(event);
        if(wheel->modifiers()&Qt::ControlModifier){
            s_->wheelRemainder+=wheel->angleDelta().y();const int steps=s_->wheelRemainder/120;s_->wheelRemainder%=120;
            if(steps)s_->thumbnailSize->setValue(s_->thumbnailSize->value()+steps*16);
            else if(wheel->angleDelta().isNull()&&wheel->pixelDelta().y()!=0)s_->thumbnailSize->setValue(s_->thumbnailSize->value()+(wheel->pixelDelta().y()>0?8:-8));
            wheel->accept();return true;
        }
        s_->wheelRemainder=0;
    }
    if(s_&&watched==s_->view->viewport()&&(event->type()==QEvent::Resize||event->type()==QEvent::Show)){if(!s_->viewLayout.isActive())s_->viewLayout.start();}return QMainWindow::eventFilter(watched,event);}
}
