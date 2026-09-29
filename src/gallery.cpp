#include "cache_settings.h"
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
#include <vector>
#include <QVBoxLayout>
#include <algorithm>

namespace hdr {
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
        if(e.status=="missing"||e.status=="offline") return {};
        const auto key=cacheKey(e.path,e.version);
        if(auto *p=images_.object(key)) return *p;
        QPixmap image(decoder_.thumbnailPath(e));
        if(!image.isNull()) {
            const int cost=std::max(1,int(image.width()*image.height()*4/1024));
            images_.insert(key,new QPixmap(image),cost); return image;
        }
    }
    return {};
}
Qt::ItemFlags GalleryModel::flags(const QModelIndex &index) const {return QAbstractListModel::flags(index)|(index.isValid()?Qt::ItemIsDragEnabled:Qt::NoItemFlags);}
QStringList GalleryModel::mimeTypes() const {return {"text/uri-list"};}
QMimeData *GalleryModel::mimeData(const QModelIndexList &indexes) const {Entries items;for(const auto &i:indexes)if(i.isValid()&&i.row()<entries_.size())items<<entries_[i.row()];auto *mime=new QMimeData;mime->setUrls(fileUrls(items));return mime;}
Qt::DropActions GalleryModel::supportedDragActions() const {return Qt::CopyAction;}
void GalleryModel::setEntries(Entries next) {
    bool same=next.size()==entries_.size();
    if(same) for(int i=0;i<next.size();++i) if(next[i].path!=entries_[i].path) {same=false;break;}
    if(same) {
        for(int i=0;i<next.size();++i) {
            const auto &a=entries_[i]; const auto &b=next[i];
            if(a.displayPath!=b.displayPath||a.version!=b.version||a.favorite!=b.favorite||a.status!=b.status||a.width!=b.width||a.height!=b.height||a.error!=b.error||a.size!=b.size||a.modified!=b.modified||a.format!=b.format||a.channels!=b.channels||a.color!=b.color) {
                entries_[i]=b; emit dataChanged(index(i),index(i));
            }
        }
    } else { beginResetModel(); entries_=std::move(next); endResetModel(); }
}
void GalleryModel::thumbnailReady(const QString &path) {
    for(int i=0;i<entries_.size();++i) if(entries_[i].path==path) {images_.remove(cacheKey(entries_[i].path,entries_[i].version));emit dataChanged(index(i),index(i),{Qt::DecorationRole});break;}
}
GalleryFilter::GalleryFilter(QObject *p):QSortFilterProxyModel(p) { setDynamicSortFilter(true); }
void GalleryFilter::setFilters(const QString &text,const QString &format,const QString &root,int resolution,bool favorite,int status) {
    beginFilterChange(); text_=text.trimmed();format_=format;root_=root;resolution_=resolution;favorite_=favorite;status_=status;endFilterChange();
}
void GalleryFilter::setSort(Sort s,Qt::SortOrder order) {sort_=s;invalidate();sort(0,order);}
void GalleryFilter::setRecent(const QStringList &paths,bool enabled) {beginFilterChange();recent_=paths;recentOnly_=enabled;endFilterChange();invalidate();sort(0,recentOnly_?Qt::AscendingOrder:sortOrder());}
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
class TileDelegate final:public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override {
        const auto *view=qobject_cast<const QListView*>(parent());
        return view?view->gridSize()-QSize(8,8):QSize(200,200);
    }
    void paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &i) const override {
        auto *proxy=static_cast<const GalleryFilter*>(i.model());auto *m=static_cast<GalleryModel*>(proxy->sourceModel());
        const auto &e=m->entry(proxy->mapToSource(i).row());
        p->save(); const bool selected=o.state&QStyle::State_Selected;
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(selected?QColor(117,159,230):QColor(52,59,70));p->setBrush(selected?QColor(43,62,86):QColor(31,36,44));p->drawRoundedRect(o.rect.adjusted(1,1,-1,-1),9,9);
        QRect imageRect=o.rect.adjusted(10,10,-10,-76);p->fillRect(imageRect,QColor(35,38,43));
        const auto image=i.data(Qt::DecorationRole).value<QPixmap>();
        if(!image.isNull()) {auto size=image.size();size.scale(imageRect.size(),Qt::KeepAspectRatio);QRect target(QPoint(),size);target.moveCenter(imageRect.center());p->drawPixmap(target,image);}
        else {p->setPen(Qt::lightGray);p->drawText(imageRect,Qt::AlignCenter|Qt::TextWordWrap,stateText(e));}
        if(e.status=="missing"||e.status=="offline") {p->fillRect(imageRect,e.status=="missing"?QColor(85,30,35):QColor(83,61,29));p->setPen(QColor(255,210,190));p->drawText(imageRect.adjusted(8,8,-8,-8),Qt::AlignCenter|Qt::TextWordWrap,stateText(e));}
        p->setPen(selected?o.palette.highlightedText().color():o.palette.text().color());
        if(e.favorite){QRect badge(imageRect.right()-27,imageRect.top()+3,25,25);p->setPen(Qt::NoPen);p->setBrush(QColor(25,29,35,220));p->drawRoundedRect(badge,6,6);p->setPen(QColor(255,208,92));QFont star=p->font();star.setPixelSize(20);p->setFont(star);p->drawText(badge,Qt::AlignCenter,QStringLiteral("★"));p->setFont(o.font);p->setPen(selected?o.palette.highlightedText().color():o.palette.text().color());}
        const QString name=i.data().toString();
        QRect text(o.rect.left()+7,imageRect.bottom()+7,o.rect.width()-14,22);
        p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,o.fontMetrics.elidedText(name,Qt::ElideMiddle,text.width()));
        text.translate(0,23);p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,e.width>0?QString("%1 × %2 · %3").arg(e.width).arg(e.height).arg(humanSize(e.size)):humanSize(e.size)+" · "+stateText(e));
        text.translate(0,22);p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,e.status=="ready"?e.format.toUpper():stateText(e));
        p->restore();
    }
};

struct GalleryWindow::State {
    GalleryWindow *window; Catalog &catalog; DecodeService &decoder; ScanService scanner;
    GalleryModel model; GalleryFilter filter;
    QListView *view; QLineEdit *search; QComboBox *format,*resolution,*sort;QToolButton *ascending,*descending;Qt::SortOrder sortOrder=Qt::AscendingOrder;QSlider *thumbnailSize;int wheelRemainder=0;QString selectedRoot;QCheckBox *favorites;
    QTreeWidget *directoryTree; QPushButton *allButton,*recentButton,*missingBanner;bool missingOnly=false;int missingCount=0; QTextEdit *details; QLabel *count,*tasks; QPushButton *refresh,*cancel,*add,*remove,*exclude,*pause;QTimer reload,tick,searchDelay;
    struct Slot { DecodeService *service; quint64 running=0; QString path; };
    std::vector<std::unique_ptr<DecodeService>> owned; std::vector<Slot> workers;
    Cancel trashCancel;bool fileBusy=false,wasPaused=false,suppressScanResults=false;QPushButton *duplicates=nullptr;
    bool editing=false,readingPaused=false; int backgroundCursor=0;QSet<QString> attempted;int processed=0; QStringList displayedDirectories; Entries manualQueue;
    State(GalleryWindow *w,Catalog &c,DecodeService &d):window(w),catalog(c),decoder(d),scanner(w),model(d,w),filter(w) {}
    Entries selected() const {Entries out;for(const auto &i:view->selectionModel()->selectedIndexes())out<<model.entry(filter.mapToSource(i).row());return out;}
    void applyFilters() {filter.setSort(static_cast<GalleryFilter::Sort>(sort->currentIndex()),sortOrder);filter.setRecent(catalog.recentPaths(),recentButton->isChecked());filter.setFilters(search->text(),format->currentData().toString(),selectedRoot,resolution->currentIndex(),favorites->isChecked(),missingOnly?4:0);updateMissingBanner();count->setText(QString("显示 %1 / %2 项").arg(filter.rowCount()).arg(model.rowCount()));tick.start();}
    void updateMissingBanner() {missingBanner->setVisible(missingCount>0||missingOnly);missingBanner->setChecked(missingOnly);missingBanner->setText(missingOnly?QString("正在查看全部丢失或离线素材 · %1 项 · 可右键从图库移除").arg(missingCount):QString("⚠ %1 个素材丢失或位置不可用 · 点击查看全部").arg(missingCount));}
    void showDetails() {
        auto rows=selected();if(rows.isEmpty()){details->setPlainText("选择素材查看完整路径与信息。\n\n先添加素材文件夹。目录仅建立索引，不搬动原文件。\n\n分辨率随后台读取逐步更新；可暂停后台读取。");return;}
        const auto &e=rows.front();details->setPlainText(QString("已选 %1 项\n\n%2\n\n格式：%3\n分辨率：%4 × %5\n大小：%6\n通道：%7\n修改：%8\n状态：%9\n\n%10\n%11").arg(rows.size()).arg(entryDisplayPath(e),e.format.toUpper()).arg(e.width).arg(e.height).arg(humanSize(e.size)).arg(e.channels).arg(QDateTime::fromMSecsSinceEpoch(e.modified).toString("yyyy-MM-dd HH:mm:ss"),stateText(e),e.color,e.error));
    }
    void reloadCatalog() {
        QSet<QString> paths;for(const auto &e:selected())paths.insert(e.path);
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
                item->setText(0,parent?QFileInfo(catalog.displayPath(p)).fileName():catalog.displayPath(p));item->setToolTip(0,catalog.displayPath(p));item->setData(0,Qt::UserRole,p);nodes.insert(p,item);
                item->setExpanded(expanded.contains(p)||roots.contains(p));
            }
            directoryTree->setCurrentItem(nodes.value(current,nullptr));if(!nodes.contains(current)){selectedRoot.clear();allButton->setChecked(!recentButton->isChecked()&&!missingOnly);}
        }
        QTreeWidgetItemIterator labels(directoryTree);while(*labels){auto *item=*labels;const auto key=item->data(0,Qt::UserRole).toString();if(!key.isEmpty()){const auto label=catalog.displayPath(key);item->setText(0,item->parent()?QFileInfo(label).fileName():label);item->setToolTip(0,label);}++labels;}
        int missing=0;for(const auto &e:entries)if(e.status=="missing"||e.status=="offline")++missing;
        missingCount=missing;updateMissingBanner();
        QSet<QString> currentKeys,currentPaths;
        for(const auto &e:entries){currentKeys.insert(cacheKey(e.path,e.version));currentPaths.insert(e.path);}
        for(auto &slot:workers)if(slot.running&&!currentPaths.contains(slot.path)){slot.running=0;slot.path.clear();slot.service->cancelAll();}
        manualQueue.erase(std::remove_if(manualQueue.begin(),manualQueue.end(),[&](const Entry &e){return !currentPaths.contains(e.path);}),manualQueue.end());
        attempted.intersect(currentKeys);
        // Pending is an index state, independent of a surviving PNG on disk.
        // Offline recovery / explicit retry must refresh metadata even when pixels are cached.
        QHash<QString,QString> previousStates;
        for(const auto &e:model.entries())previousStates.insert(cacheKey(e.path,e.version),e.status);
        for(const auto &e:entries)if(e.status=="pending"&&previousStates.value(cacheKey(e.path,e.version))!="pending")attempted.remove(cacheKey(e.path,e.version));
        model.setEntries(std::move(entries));
        // Reset only occurs when paths are added/removed. Restore multi-selection by stable path.
        QItemSelection selection;for(int i=0;i<filter.rowCount();++i)if(paths.contains(model.entry(filter.mapToSource(filter.index(i,0)).row()).path))selection.select(filter.index(i,0),filter.index(i,0));
        view->selectionModel()->select(selection,QItemSelectionModel::ClearAndSelect);applyFilters();showDetails();
    }
    void scan(const QStringList &scope={}) {if(editing||fileBusy||scanner.busy())return;suppressScanResults=false;duplicates->setEnabled(false);attempted.clear();refresh->setEnabled(false);add->setEnabled(false);remove->setEnabled(false);exclude->setEnabled(false);tasks->setText("正在扫描…");scanner.start(scope.isEmpty()?catalog.roots():scope,catalog.exclusions(),catalog.entries());}
    void cancelReads() {
        manualQueue.clear();
        for(auto &slot:workers) {
            if(slot.running)for(const auto &e:model.entries())if(e.path==slot.path)attempted.remove(cacheKey(e.path,e.version));
            slot.running=0;slot.path.clear();slot.service->cancelAll();
        }
        tick.stop();
    }
    void updateProgress() {
        if(fileBusy){tasks->setText(trashCancel?"正在移入回收站… · 可取消剩余操作":"正在执行文件操作…");return;}if(scanner.busy())return;int active=0;for(const auto &slot:workers)if(slot.running)++active;
        window->setProperty("activeDecodeTasks",active);
        tasks->setText(readingPaused?(active?QString("自动读取已暂停 · 正在刷新所选 %1 项").arg(active):QString("自动读取已暂停 · 可使用刷新所选")):active?QString("生成缩略图 · %1 个并行任务 · 本次完成 %2 项").arg(active).arg(processed):QString("就绪 · 本次已读取 %1 项").arg(processed));
    }
    void schedule() {
        if(fileBusy)return;
        if(readingPaused&&manualQueue.isEmpty()){updateProgress();return;}
        constexpr int limit=4;
        const int stepX=std::max(16,view->gridSize().width()/2),stepY=std::max(16,view->gridSize().height()/2);
        const int columns=std::max(1,view->viewport()->width()/std::max(1,view->gridSize().width()));QSet<int> visibleRows;
        for(int y=0;y<view->viewport()->height();y+=stepY)for(int x=0;x<view->viewport()->width();x+=stepX) {
            const auto i=view->indexAt(QPoint(x,y));if(!i.isValid())continue;
            for(int r=std::max(0,i.row()-columns);r<=std::min(filter.rowCount()-1,i.row()+columns);++r)visibleRows.insert(r);
        }
        auto candidates=visibleRows.values();std::sort(candidates.begin(),candidates.end());
        auto wanted=[this](const Entry &e){for(const auto &slot:workers)if(slot.running&&slot.path==e.path)return false;return (e.status=="pending"||e.status=="ready")&&!attempted.contains(cacheKey(e.path,e.version))&&(e.status=="pending"||!QFileInfo::exists(decoder.thumbnailPath(e)));};
        for(int slotIndex=0;slotIndex<limit;++slotIndex) {
            auto &slot=workers[slotIndex];if(slot.running)continue;
            if(!manualQueue.isEmpty()) {const auto e=manualQueue.takeFirst();attempted.insert(cacheKey(e.path,e.version));slot.path=e.path;slot.running=slot.service->request(e);continue;}
            if(readingPaused)continue;
            const Entry *next=nullptr;
            for(int i:candidates){const auto &e=model.entry(filter.mapToSource(filter.index(i,0)).row());if(wanted(e)){next=&e;break;}}
            if(!next)for(int n=0;n<model.rowCount();++n){backgroundCursor%=std::max(1,model.rowCount());const auto &e=model.entry(backgroundCursor++);if(wanted(e)){next=&e;break;}}
            if(!next)break;attempted.insert(cacheKey(next->path,next->version));slot.path=next->path;slot.running=slot.service->request(*next);
        }
        updateProgress();
    }

};

GalleryWindow::GalleryWindow(Catalog &catalog,DecodeService &decoder,QWidget *parent):QMainWindow(parent),s_(std::make_unique<State>(this,catalog,decoder)) {
    auto &s=*s_;setWindowTitle("HDR Shelf · 素材库");resize(1440,900);
    auto *central=new QWidget(this);setCentralWidget(central);auto *layout=new QVBoxLayout(central);
    layout->setContentsMargins(20,18,20,12);layout->setSpacing(12);
    auto *heading=new QHBoxLayout;auto *title=new QLabel("HDR Shelf",this);title->setObjectName("appTitle");heading->addWidget(title);heading->addWidget(new QLabel("光影素材库",this));heading->addStretch();
    s.search=new QLineEdit(this);s.search->setPlaceholderText("搜索文件名或路径");s.search->setObjectName("searchEdit");s.search->setMinimumWidth(320);heading->addWidget(s.search,1);layout->addLayout(heading);
    auto *tools=new QHBoxLayout;layout->addLayout(tools);
    auto button=[&](const QString &title,const char *name){auto *b=new QPushButton(title,this);b->setObjectName(name);tools->addWidget(b);return b;};
    s.add=button("添加文件夹","addFolderButton");s.remove=button("移除目录","removeFolderButton");s.exclude=button("排除子目录","excludeFolderButton");s.refresh=button("刷新扫描","refreshButton");s.pause=button("暂停读取","pauseReadingButton");s.pause->setCheckable(true);
    tools->addStretch();
    auto *filters=new QHBoxLayout;layout->addLayout(filters);auto *filterLabel=new QLabel("筛选方式",this);filterLabel->setObjectName("filterRowLabel");filters->addWidget(filterLabel);

    auto combo=[&](const char *name){auto *c=new QComboBox(this);c->setObjectName(name);filters->addWidget(c);return c;};
    s.format=combo("formatFilter");s.format->addItem("所有格式",QString());s.format->addItem("HDR","hdr");s.format->addItem("EXR","exr");

    s.resolution=combo("resolutionFilter");s.resolution->addItems({"所有分辨率","小于 4K","4K–8K","8K–16K","16K 及以上","尚未读取"});s.resolution->setToolTip("按图像长边像素数分组；4K = 4096 像素");

    s.favorites=new QCheckBox("仅收藏",this);s.favorites->setObjectName("favoriteFilter");filters->addWidget(s.favorites);filters->addStretch();
    auto *sorting=new QHBoxLayout;layout->addLayout(sorting);auto *sortLabel=new QLabel("排序方式",this);sortLabel->setObjectName("sortRowLabel");sorting->addWidget(sortLabel);s.sort=new QComboBox(this);s.sort->setObjectName("sortCombo");s.sort->addItems({"名称","分辨率","文件大小","修改时间"});sorting->addWidget(s.sort);
    auto *directions=new QButtonGroup(this);directions->setExclusive(true);
    s.ascending=new QToolButton(this);s.ascending->setObjectName("sortAscendingButton");s.ascending->setText("↑");s.ascending->setToolTip("升序");s.ascending->setAccessibleName("升序");s.ascending->setCheckable(true);s.ascending->setChecked(true);s.ascending->setMinimumSize(34,32);directions->addButton(s.ascending);sorting->addWidget(s.ascending);
    s.descending=new QToolButton(this);s.descending->setObjectName("sortDescendingButton");s.descending->setText("↓");s.descending->setToolTip("降序");s.descending->setAccessibleName("降序");s.descending->setCheckable(true);s.descending->setMinimumSize(34,32);directions->addButton(s.descending);sorting->addWidget(s.descending);
    auto *fileMenu=new QMenu(this);fileMenu->setObjectName("fileContextMenu");
    auto *favorite=fileMenu->addAction("收藏所选");favorite->setObjectName("favoriteAction");
    auto *unfavorite=fileMenu->addAction("取消收藏");unfavorite->setObjectName("unfavoriteAction");
    auto *retry=fileMenu->addAction("刷新所选");retry->setObjectName("refreshSelectedAction");fileMenu->addSeparator();
    for(const auto &pair:{std::pair<QAction*,const char*>{favorite,"favoriteButton"},{unfavorite,"unfavoriteButton"},{retry,"retryButton"}}){auto *button=new QPushButton(pair.first->text(),this);button->setObjectName(pair.second);sorting->addWidget(button);connect(button,&QPushButton::clicked,pair.first,&QAction::trigger);}
    auto *copyPaths=fileMenu->addAction("复制所选路径");copyPaths->setObjectName("copyPathsAction");
    auto *reveal=fileMenu->addAction("打开所在文件夹");reveal->setObjectName("revealFileAction");fileMenu->addSeparator();
    auto *trash=fileMenu->addAction("移入回收站…");trash->setObjectName("trashFilesAction");
    auto *forget=fileMenu->addAction("从图库移除…");forget->setObjectName("removeMissingAction");
    s.duplicates=new QPushButton("文件查重",this);s.duplicates->setObjectName("duplicatesButton");sorting->addWidget(s.duplicates);
    connect(s.duplicates,&QPushButton::clicked,this,[this,&s]{if(!s.fileBusy&&!s.scanner.busy())emit duplicatesRequested();});
    sorting->addStretch();sorting->addWidget(new QLabel("缩略图大小",this));
    auto *size=new QSlider(Qt::Horizontal,this);s.thumbnailSize=size;size->setObjectName("thumbnailSize");size->setRange(128,320);size->setMaximumWidth(180);sorting->addWidget(size);
    s.missingBanner=new QPushButton(this);s.missingBanner->setObjectName("missingBanner");s.missingBanner->setCheckable(true);layout->addWidget(s.missingBanner);
    auto *splitter=new QSplitter(this);layout->addWidget(splitter,1);auto *sidebar=new QWidget(splitter);auto *sideLayout=new QVBoxLayout(sidebar);sideLayout->setContentsMargins(0,0,12,0);
    s.allButton=new QPushButton("全部素材",sidebar);s.allButton->setObjectName("allMaterialsButton");s.allButton->setCheckable(true);s.allButton->setChecked(true);sideLayout->addWidget(s.allButton);
    s.recentButton=new QPushButton("最近预览",sidebar);s.recentButton->setObjectName("recentButton");s.recentButton->setCheckable(true);sideLayout->addWidget(s.recentButton);
    sideLayout->addWidget(new QLabel("素材目录",sidebar));s.directoryTree=new QTreeWidget(sidebar);s.directoryTree->setObjectName("directoryTree");s.directoryTree->setHeaderHidden(true);s.directoryTree->setMinimumWidth(180);s.directoryTree->setIndentation(16);sideLayout->addWidget(s.directoryTree);s.view=new QListView(splitter);s.view->setObjectName("galleryView");s.view->setViewMode(QListView::IconMode);s.view->setResizeMode(QListView::Adjust);s.view->setMovement(QListView::Static);s.view->setDragEnabled(true);s.view->setDragDropMode(QAbstractItemView::DragOnly);s.view->setDefaultDropAction(Qt::CopyAction);s.view->setSelectionMode(QAbstractItemView::ExtendedSelection);s.view->setUniformItemSizes(true);s.view->setLayoutMode(QListView::Batched);s.view->setBatchSize(128);s.view->setSpacing(4);s.view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);s.view->setItemDelegate(new TileDelegate(s.view));
    s.filter.setSourceModel(&s.model);s.view->setModel(&s.filter);s.details=new QTextEdit(splitter);s.details->setObjectName("detailsPanel");s.details->setReadOnly(true);s.details->setMinimumWidth(230);splitter->setStretchFactor(1,4);splitter->setStretchFactor(2,1);splitter->setSizes({180,820,280});
    s.count=new QLabel(this);s.tasks=new QLabel("就绪",this);statusBar()->addWidget(s.tasks,1);statusBar()->addPermanentWidget(s.count);s.cancel=new QPushButton("取消文件操作",this);s.cancel->setObjectName("cancelFileOperationButton");statusBar()->addPermanentWidget(s.cancel);s.cancel->hide();
    s.reload.setSingleShot(true);s.reload.setInterval(100);s.tick.setSingleShot(true);s.tick.setInterval(0);s.searchDelay.setSingleShot(true);s.searchDelay.setInterval(150);
    connect(&catalog,&Catalog::changed,this,[&s]{if(!s.reload.isActive())s.reload.start();});connect(&s.reload,&QTimer::timeout,this,[&s]{s.reloadCatalog();});
    connect(&catalog,&Catalog::failure,this,[this](const QString &error){QMessageBox::warning(this,"图库操作失败",error);});
    connect(&s.tick,&QTimer::timeout,this,[&s]{s.schedule();});connect(s.view->verticalScrollBar(),&QScrollBar::valueChanged,this,[&s]{s.tick.start();});s.view->viewport()->installEventFilter(this);
    connect(s.search,&QLineEdit::textChanged,this,[&s]{s.searchDelay.start();});connect(&s.searchDelay,&QTimer::timeout,this,[&s]{s.applyFilters();});
    for(auto *c:{s.format,s.resolution})connect(c,&QComboBox::currentIndexChanged,this,[&s]{s.applyFilters();});connect(s.favorites,&QCheckBox::toggled,this,[&s]{s.applyFilters();});
    auto sortingChanged=[&s]{s.filter.setSort(static_cast<GalleryFilter::Sort>(s.sort->currentIndex()),s.sortOrder);s.tick.start();};connect(s.sort,&QComboBox::currentIndexChanged,this,sortingChanged);connect(s.ascending,&QToolButton::clicked,this,[&s,sortingChanged]{s.sortOrder=Qt::AscendingOrder;sortingChanged();});connect(s.descending,&QToolButton::clicked,this,[&s,sortingChanged]{s.sortOrder=Qt::DescendingOrder;sortingChanged();});sortingChanged();
    connect(size,&QSlider::valueChanged,this,[&s](int value){s.view->setGridSize(QSize(value,value*2/3+90));s.view->setIconSize(QSize(value-14,value*2/3));QSettings().setValue("gallery/thumbnailSize",value);s.tick.start();});size->setValue(QSettings().value("gallery/thumbnailSize",208).toInt());s.view->setGridSize(QSize(size->value(),size->value()*2/3+90));s.view->setIconSize(QSize(size->value()-14,size->value()*2/3));
    connect(s.directoryTree,&QTreeWidget::currentItemChanged,this,[&s](QTreeWidgetItem *item){if(!item)return;s.missingOnly=false;s.selectedRoot=item->data(0,Qt::UserRole).toString();s.allButton->setChecked(false);s.recentButton->setChecked(false);s.applyFilters();});
    connect(s.recentButton,&QPushButton::toggled,this,[&s](bool active){if(active){s.missingOnly=false;s.selectedRoot.clear();QSignalBlocker block(s.directoryTree);s.directoryTree->clearSelection();s.directoryTree->setCurrentItem(nullptr);s.allButton->setChecked(false);}else if(s.selectedRoot.isEmpty()&&!s.missingOnly)s.allButton->setChecked(true);s.applyFilters();s.sort->setEnabled(!active);s.ascending->setEnabled(!active);s.descending->setEnabled(!active);});
    connect(s.allButton,&QPushButton::clicked,this,[&s]{s.missingOnly=false;s.allButton->setChecked(true);s.recentButton->setChecked(false);s.selectedRoot.clear();{QSignalBlocker block(s.directoryTree);s.directoryTree->clearSelection();s.directoryTree->setCurrentItem(nullptr);}s.search->clear();s.format->setCurrentIndex(0);s.resolution->setCurrentIndex(0);s.favorites->setChecked(false);s.applyFilters();});
    connect(s.missingBanner,&QPushButton::clicked,this,[&s]{s.missingOnly=true;s.recentButton->setChecked(false);s.allButton->setChecked(false);s.selectedRoot.clear();{QSignalBlocker block(s.directoryTree);s.directoryTree->clearSelection();s.directoryTree->setCurrentItem(nullptr);}s.search->clear();s.format->setCurrentIndex(0);s.resolution->setCurrentIndex(0);s.favorites->setChecked(false);s.applyFilters();});
    connect(s.view->selectionModel(),&QItemSelectionModel::selectionChanged,this,[&s]{s.showDetails();});connect(s.view,&QListView::doubleClicked,this,[this,&s](const QModelIndex &i){
        if(s.fileBusy)return;
        const auto e=s.model.entry(s.filter.mapToSource(i).row());
        if(fileVersion(e.path).isEmpty()){bool offline=e.status=="offline";for(const auto &root:s.catalog.roots())if(inside(e.path,root)&&!QFileInfo(root).isDir())offline=true;s.catalog.setStatus(e.path,offline?"offline":"missing","预览前检查失败：文件已移除或位置不可用。请重新连接磁盘或刷新目录。");QMessageBox::warning(this,"无法打开素材","文件已丢失或无法访问：\n"+entryDisplayPath(e));return;}
        auto *preview=new PreviewDialog({e},0,s.decoder.cacheDirectory(),this);
        connect(preview,&PreviewDialog::imageDisplayed,this,[&s,path=e.path,fromRecent=s.recentButton->isChecked(),recorded=false](int) mutable {if(!recorded&&!fromRecent){recorded=true;s.catalog.recordPreview(path);}});
        preview->setAttribute(Qt::WA_DeleteOnClose);preview->show();});
    connect(favorite,&QAction::triggered,this,[&s]{s.catalog.setFavorites(s.selected(),true);});connect(unfavorite,&QAction::triggered,this,[&s]{s.catalog.setFavorites(s.selected(),false);});
    connect(retry,&QAction::triggered,this,[&s]{
        if(s.fileBusy)return;
        const auto selected=s.selected();
        for(auto e:selected) {
            for(auto &slot:s.workers)if(slot.running&&slot.path==e.path){slot.running=0;slot.path.clear();slot.service->cancelAll();}
            s.manualQueue.erase(std::remove_if(s.manualQueue.begin(),s.manualQueue.end(),[&](const Entry &queued){return queued.path==e.path;}),s.manualQueue.end());
            s.attempted.remove(cacheKey(e.path,e.version));QFile::remove(s.decoder.thumbnailPath(e));
            QFileInfo info(e.path);e.version=fileVersion(e.path);
            if(e.version.isEmpty()){bool offline=e.status=="offline";for(const auto &root:s.catalog.roots())if(inside(e.path,root)&&!QFileInfo(root).isDir())offline=true;s.catalog.setStatus(e.path,offline?"offline":"missing","刷新失败：文件丢失或位置不可用。");continue;}
            e.displayPath=displayPathForFile(e.path);
            e.size=info.size();e.modified=info.lastModified().toMSecsSinceEpoch();e.format=info.suffix().toLower();
            QFile::remove(s.decoder.thumbnailPath(e));s.catalog.upsert({e});s.catalog.setStatus(e.path,"pending",{});s.manualQueue.push_back(e);
        }
        s.model.clearThumbnails();s.tick.start();
    });
    connect(copyPaths,&QAction::triggered,this,[&s]{QApplication::clipboard()->setText(filePathsText(s.selected()));});
    connect(reveal,&QAction::triggered,this,[this,&s]{const auto entries=s.selected();if(entries.isEmpty())return;if(!QFileInfo::exists(entries.front().path)||!revealFile(entryDisplayPath(entries.front())))QMessageBox::warning(this,"无法打开文件夹","文件已丢失、位置不可用，或系统未能打开所在文件夹。");});
    connect(trash,&QAction::triggered,this,[this,&s]{
        const auto entries=s.selected();if(entries.isEmpty()||s.fileBusy)return;
        setFileOperationsBusy(true);
        QDialog confirm(this);confirm.setWindowTitle("移入回收站");confirm.setObjectName("trashConfirmation");confirm.resize(660,440);
        QVBoxLayout confirmLayout(&confirm);QLabel question(QString("将以下 %1 个文件移入回收站？").arg(entries.size()),&confirm);confirmLayout.addWidget(&question);
        QTextEdit paths(&confirm);paths.setObjectName("trashConfirmationPaths");paths.setReadOnly(true);paths.setPlainText(filePathsText(entries));confirmLayout.addWidget(&paths);
        QDialogButtonBox buttons(QDialogButtonBox::Yes|QDialogButtonBox::No,&confirm);buttons.button(QDialogButtonBox::Yes)->setText("移入回收站");buttons.button(QDialogButtonBox::Yes)->setDefault(false);buttons.button(QDialogButtonBox::Yes)->setAutoDefault(false);buttons.button(QDialogButtonBox::No)->setText("取消");buttons.button(QDialogButtonBox::No)->setDefault(true);buttons.button(QDialogButtonBox::No)->setFocus();confirmLayout.addWidget(&buttons);
        connect(buttons.button(QDialogButtonBox::Yes),&QPushButton::clicked,&confirm,&QDialog::accept);connect(buttons.button(QDialogButtonBox::No),&QPushButton::clicked,&confirm,&QDialog::reject);
        if(confirm.exec()!=QDialog::Accepted){setFileOperationsBusy(false);return;}
        s.trashCancel=std::make_shared<std::atomic_bool>(false);s.cancel->show();s.cancel->setEnabled(true);s.updateProgress();
        auto *watcher=new QFutureWatcher<FileOperationResults>(this);
        connect(watcher,&QFutureWatcher<FileOperationResults>::finished,this,[this,&s,watcher]{
            const auto results=watcher->result();int success=0;QStringList lines,removed;
            for(const auto &r:results){if(r.success){++success;removed<<r.path;}lines<<QString("%1 · %2%3").arg(r.success?"成功":"失败",r.displayPath,r.success?QString():"\n"+r.error);}
            const bool indexUpdated=s.catalog.removeFiles(removed);watcher->deleteLater();setFileOperationsBusy(false);
            QMessageBox report(QMessageBox::Information,"文件操作结果",QString("已移入回收站 %1 项，失败 %2 项。").arg(success).arg(results.size()-success),QMessageBox::Ok,this);if(!indexUpdated)report.setInformativeText("图库记录清理失败，请刷新图库后重试。已成功移入回收站的文件可从系统回收站恢复。");report.setDetailedText(lines.join("\n"));report.exec();
        });
        watcher->setFuture(QtConcurrent::run([entries,cancel=s.trashCancel]{return trashFiles(entries,cancel);}));
    });
    connect(fileMenu,&QMenu::aboutToShow,this,[&s,forget]{const auto entries=s.selected();forget->setEnabled(!entries.isEmpty()&&std::all_of(entries.begin(),entries.end(),[](const Entry &e){return e.status=="missing"||e.status=="offline";}));});
    connect(forget,&QAction::triggered,this,[this,&s]{
        const auto entries=s.selected();if(s.fileBusy||entries.isEmpty()||!std::all_of(entries.begin(),entries.end(),[](const Entry &e){return e.status=="missing"||e.status=="offline";}))return;
        setFileOperationsBusy(true);QDialog confirm(this);confirm.setWindowTitle("从图库移除");confirm.setObjectName("removeMissingConfirmation");confirm.resize(660,440);QVBoxLayout layout(&confirm);
        QLabel message(QString("从图库移除以下 %1 个丢失或离线素材的记录？\n不操作磁盘文件；以后刷新扫描可以重新发现。收藏备份保留。").arg(entries.size()),&confirm);message.setWordWrap(true);layout.addWidget(&message);
        QTextEdit paths(&confirm);paths.setReadOnly(true);paths.setPlainText(filePathsText(entries));layout.addWidget(&paths);
        QDialogButtonBox buttons(QDialogButtonBox::Yes|QDialogButtonBox::No,&confirm);buttons.button(QDialogButtonBox::Yes)->setText("移除记录");buttons.button(QDialogButtonBox::Yes)->setAutoDefault(false);buttons.button(QDialogButtonBox::No)->setText("取消");buttons.button(QDialogButtonBox::No)->setDefault(true);buttons.button(QDialogButtonBox::No)->setFocus();layout.addWidget(&buttons);connect(buttons.button(QDialogButtonBox::Yes),&QPushButton::clicked,&confirm,&QDialog::accept);connect(buttons.button(QDialogButtonBox::No),&QPushButton::clicked,&confirm,&QDialog::reject);
        if(confirm.exec()!=QDialog::Accepted){setFileOperationsBusy(false);return;}
        auto *watcher=new QFutureWatcher<QStringList>(this);connect(watcher,&QFutureWatcher<QStringList>::finished,this,[this,&s,watcher,total=entries.size()]{const auto paths=watcher->result();const bool removed=s.catalog.removeFiles(paths);watcher->deleteLater();setFileOperationsBusy(false);statusBar()->showMessage(removed?QString("已移除 %1 条记录；%2 个已恢复或仍存在的文件保留。").arg(paths.size()).arg(total-paths.size()):QString("图库记录清理失败，记录未移除。请检查数据库后重试。"),8000);});
        watcher->setFuture(QtConcurrent::run([entries]{QStringList paths;for(const auto &e:entries)if(!QFileInfo::exists(e.path))paths<<e.path;return paths;}));
    });
    s.view->setContextMenuPolicy(Qt::CustomContextMenu);connect(s.view,&QWidget::customContextMenuRequested,this,[&s,fileMenu](const QPoint &point){
        if(s.fileBusy)return;const auto clicked=s.view->indexAt(point);if(!clicked.isValid())return;
        if(!s.view->selectionModel()->isSelected(clicked))s.view->selectionModel()->setCurrentIndex(clicked,QItemSelectionModel::ClearAndSelect);
        if(!s.selected().isEmpty())fileMenu->exec(s.view->viewport()->mapToGlobal(point));
    });
    connect(s.refresh,&QPushButton::clicked,this,[&s]{s.scan();});connect(s.cancel,&QPushButton::clicked,this,[&s]{if(s.trashCancel){s.trashCancel->store(true);s.cancel->setEnabled(false);s.tasks->setText("正在完成当前项目；其余操作将取消…");}});
    connect(s.add,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);const auto p=QFileDialog::getExistingDirectory(this,"添加素材文件夹");if(p.isEmpty())return;auto excluded=s.catalog.exclusions();if(excluded.removeAll(normalizedPath(p)))s.catalog.setExclusions(excluded);s.catalog.addRoot(p);QTimer::singleShot(0,this,[&s]{s.scan();});});
    auto removeDirectory=[this,&s](const QString &p){
        if(p.isEmpty()||s.fileBusy||s.scanner.busy())return;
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
        auto *action=menu.addAction(s.catalog.roots().contains(path)?"移除目录":"移除子目录（加入排除）");action->setObjectName("removeDirectoryAction");action->setEnabled(!s.scanner.busy()&&!s.fileBusy);
        auto *refresh=menu.addAction("刷新扫描选定目录");refresh->setObjectName("refreshDirectoryAction");refresh->setEnabled(!s.scanner.busy()&&!s.fileBusy);
        const auto chosen=menu.exec(s.directoryTree->viewport()->mapToGlobal(position));if(chosen==action)removeDirectory(path);else if(chosen==refresh)s.scan({path});
    });
    connect(s.exclude,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);QDialog dialog(this);dialog.setWindowTitle("排除子目录");dialog.resize(620,340);QVBoxLayout box(&dialog);QLabel hint("排除目录及所有子目录；不会删除磁盘文件。",&dialog);box.addWidget(&hint);QListWidget paths(&dialog);for(const auto &p:s.catalog.exclusions()){auto *item=new QListWidgetItem(s.catalog.displayPath(p),&paths);item->setData(Qt::UserRole,p);}box.addWidget(&paths);QHBoxLayout row;QPushButton add("添加排除目录",&dialog),remove("移除所选排除项",&dialog);row.addWidget(&add);row.addWidget(&remove);box.addLayout(&row);QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);box.addWidget(&buttons);connect(&add,&QPushButton::clicked,&dialog,[&]{auto p=QFileDialog::getExistingDirectory(&dialog,"选择排除目录");if(p.isEmpty())return;const auto key=normalizedPath(p);for(int i=0;i<paths.count();++i)if(paths.item(i)->data(Qt::UserRole).toString()==key)return;auto *item=new QListWidgetItem(p,&paths);item->setData(Qt::UserRole,key);});connect(&remove,&QPushButton::clicked,&dialog,[&]{delete paths.takeItem(paths.currentRow());});connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()==QDialog::Accepted){QStringList values;for(int i=0;i<paths.count();++i)values<<paths.item(i)->data(Qt::UserRole).toString();s.catalog.setExclusions(values);QTimer::singleShot(0,this,[&s]{s.scan();});}});
    connect(&s.scanner,&ScanService::batch,this,[&s](const Entries &entries){if(!s.fileBusy&&!s.suppressScanResults)s.catalog.upsert(entries);});connect(&s.scanner,&ScanService::unavailableBatch,this,[&s](const QStringList &paths,const QString &status,const QString &error){if(!s.fileBusy&&!s.suppressScanResults)s.catalog.setStatuses(paths,status,error);});
    connect(&s.scanner,&ScanService::progress,this,[&s](int files,int errors){if(s.fileBusy||s.suppressScanResults)return;s.tasks->setText(QString("扫描：%1 个素材 · %2 个目录错误").arg(files).arg(errors));});
    connect(&s.scanner,&ScanService::finished,this,[&s](bool canceled){s.suppressScanResults=false;if(s.fileBusy)return;s.refresh->setEnabled(true);s.cancel->setEnabled(false);s.add->setEnabled(true);s.remove->setEnabled(true);s.exclude->setEnabled(true);s.pause->setEnabled(true);s.duplicates->setEnabled(true);s.tasks->setText(canceled?"扫描已取消，保留已完成结果":"扫描完成；缩略图和信息继续逐项读取");s.reload.start();});
    s.workers.push_back({&decoder});for(int i=1;i<4;++i){s.owned.push_back(std::make_unique<DecodeService>(QFileInfo(decoder.thumbnailPath(Entry{})).absolutePath()));s.workers.push_back({s.owned.back().get()});}
    for(int i=0;i<4;++i)connect(s.workers[i].service,&DecodeService::ready,this,[&s,i](const DecodeResult &r){auto &slot=s.workers[i];if(r.id!=slot.running)return;slot.running=0;s.catalog.decoded(r);s.model.thumbnailReady(r.path);++s.processed;s.tick.start();});
    connect(s.pause,&QPushButton::toggled,this,[this](bool paused){setReadingPaused(paused);});

    auto *diagnostics=new QPushButton("导出诊断…",this);diagnostics->setObjectName("diagnosticsButton");diagnostics->setToolTip("导出版本和错误日志，可能包含本地路径；分享前请检查内容。");statusBar()->addPermanentWidget(diagnostics);connect(diagnostics,&QPushButton::clicked,this,&GalleryWindow::diagnosticsRequested);
    auto *cacheSettings=new QPushButton("缓存设置…",this);cacheSettings->setObjectName("cacheSettingsButton");
    statusBar()->addPermanentWidget(cacheSettings);
    connect(cacheSettings,&QPushButton::clicked,this,[this]{CacheSettingsDialog dialog(*this);dialog.exec();});
    restoreGeometry(QSettings().value("gallery/geometry").toByteArray());
    s.reloadCatalog();
}
void GalleryWindow::setFileOperationsBusy(bool busy) {
    auto &s=*s_;if(s.fileBusy==busy)return;
    if(busy){s.wasPaused=s.readingPaused;s.fileBusy=true;s.suppressScanResults=true;s.scanner.cancel();setReadingPaused(true);}
    else {s.trashCancel.reset();s.cancel->hide();s.fileBusy=false;setReadingPaused(s.wasPaused);s.reload.start();}
    for(auto *button:{s.add,s.remove,s.exclude,s.refresh,s.pause,s.duplicates})button->setEnabled(!busy&&!s.scanner.busy());
    if(auto *retry=findChild<QPushButton*>("retryButton"))retry->setEnabled(!busy);
    if(auto *cache=findChild<QPushButton*>("cacheSettingsButton"))cache->setEnabled(!busy);
    s.view->setDragEnabled(!busy);s.updateProgress();
}
bool GalleryWindow::fileOperationsBusy() const {return s_->fileBusy;}
void GalleryWindow::closeEvent(QCloseEvent *event) {if(s_->fileBusy){emit fileOperationsCloseRequested();statusBar()->showMessage("请等待文件操作完成，或取消剩余操作后再退出。",5000);event->ignore();return;}QMainWindow::closeEvent(event);}
void GalleryWindow::setReadingPaused(bool paused) {
    auto &s=*s_;s.readingPaused=paused;
    {QSignalBlocker block(s.pause);s.pause->setChecked(paused);}
    s.pause->setText(paused?"继续读取":"暂停读取");
    if(paused)s.cancelReads();else s.tick.start();
    s.updateProgress();
}
bool GalleryWindow::readingPaused() const {return s_->readingPaused;}
void GalleryWindow::resetThumbnailScheduling() {
    auto &s=*s_;s.cancelReads();s.attempted.clear();s.backgroundCursor=0;s.model.clearThumbnails();
    if(!s.readingPaused)s.tick.start();
}
bool GalleryWindow::readsIdle() const {
    return std::all_of(s_->workers.begin(),s_->workers.end(),[](const State::Slot &slot){return slot.service->isIdle();});
}
QString GalleryWindow::cacheDirectory() const {return s_->decoder.cacheDirectory();}
void GalleryWindow::setCacheDirectory(const QString &directory) {
    s_->cancelReads();for(auto &slot:s_->workers)slot.service->setCacheDirectory(directory);
    resetThumbnailScheduling();
}
GalleryWindow::~GalleryWindow() {QSettings().setValue("gallery/geometry",saveGeometry());for(auto &slot:s_->workers)slot.service->cancelAll();}
bool GalleryWindow::eventFilter(QObject *watched,QEvent *event) {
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
    if(s_&&watched==s_->view->viewport()&&(event->type()==QEvent::Resize||event->type()==QEvent::Show))s_->tick.start();return QMainWindow::eventFilter(watched,event);}
}
