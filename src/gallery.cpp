#include "gallery.h"
#include "scan.h"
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
#include <QVBoxLayout>
#include <algorithm>

namespace hdr {
static QString stateText(const Entry &e) {
    if(e.status=="ready") return "就绪";
    if(e.status=="pending") return "等待读取";
    if(e.status=="offline") return "位置不可用";
    if(e.status=="missing") return "文件已消失";
    return "读取异常";
}
GalleryModel::GalleryModel(DecodeService &decoder,QObject *p):QAbstractListModel(p),decoder_(decoder) {}
int GalleryModel::rowCount(const QModelIndex &p) const { return p.isValid()?0:int(entries_.size()); }
QVariant GalleryModel::data(const QModelIndex &i,int role) const {
    if(!i.isValid()||i.row()<0||i.row()>=entries_.size()) return {};
    const auto &e=entries_[i.row()];
    if(role==Qt::DisplayRole) return QFileInfo(e.path).fileName();
    if(role==Qt::ToolTipRole) return e.path+"\n"+stateText(e)+(e.error.isEmpty()?"":"\n"+e.error);
    if(role==Qt::DecorationRole) {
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
void GalleryModel::setEntries(Entries next) {
    bool same=next.size()==entries_.size();
    if(same) for(int i=0;i<next.size();++i) if(next[i].path!=entries_[i].path) {same=false;break;}
    if(same) {
        for(int i=0;i<next.size();++i) {
            const auto &a=entries_[i]; const auto &b=next[i];
            if(a.version!=b.version||a.favorite!=b.favorite||a.status!=b.status||a.width!=b.width||a.height!=b.height||a.error!=b.error||a.size!=b.size||a.modified!=b.modified||a.format!=b.format||a.channels!=b.channels||a.color!=b.color) {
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
bool GalleryFilter::filterAcceptsRow(int row,const QModelIndex &) const {
    const auto &e=static_cast<GalleryModel*>(sourceModel())->entry(row);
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
        p->fillRect(o.rect,selected?o.palette.highlight():o.palette.base());
        QRect imageRect=o.rect.adjusted(7,7,-7,-62);p->fillRect(imageRect,QColor(35,38,43));
        const auto image=i.data(Qt::DecorationRole).value<QPixmap>();
        if(!image.isNull()) {auto size=image.size();size.scale(imageRect.size(),Qt::KeepAspectRatio);QRect target(QPoint(),size);target.moveCenter(imageRect.center());p->drawPixmap(target,image);}
        else {p->setPen(Qt::lightGray);p->drawText(imageRect,Qt::AlignCenter,stateText(e));}
        p->setPen(selected?o.palette.highlightedText().color():o.palette.text().color());
        const QString name=(e.favorite?QStringLiteral("★ "):QString())+i.data().toString();
        QRect text(o.rect.left()+7,imageRect.bottom()+5,o.rect.width()-14,20);
        p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,o.fontMetrics.elidedText(name,Qt::ElideMiddle,text.width()));
        text.translate(0,19);p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,e.width>0?QString("%1 × %2 · %3").arg(e.width).arg(e.height).arg(humanSize(e.size)):humanSize(e.size)+" · "+stateText(e));
        text.translate(0,18);p->drawText(text,Qt::AlignLeft|Qt::AlignVCenter,e.status=="ready"?e.format.toUpper():stateText(e));
        p->restore();
    }
};

// Phase 2 reuses the bounded Phase 1 preview. Zoom, ROI and fast exposure rendering belong to Phase 3.
static void openPreview(const Entry &entry,const QString &cache,QWidget *parent) {
    auto *dialog=new QDialog(parent);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowModality(Qt::WindowModal);dialog->setWindowTitle(QFileInfo(entry.path).fileName()+" · 预览");dialog->resize(1000,680);
    auto *layout=new QVBoxLayout(dialog);auto *info=new QLabel("正在读取浮点预览…",dialog);info->setWordWrap(true);layout->addWidget(info);
    auto *scroll=new QScrollArea(dialog);auto *image=new QLabel("正在解码",scroll);image->setAlignment(Qt::AlignCenter);scroll->setWidget(image);scroll->setWidgetResizable(true);layout->addWidget(scroll,1);
    auto *exposure=new QSlider(Qt::Horizontal,dialog);exposure->setRange(-100,100);layout->addWidget(exposure);
    auto *value=new QLabel("曝光 0.0 EV",dialog);layout->addWidget(value);
    auto *decoder=new DecodeService(cache,dialog);auto current=std::make_shared<std::shared_ptr<FloatImage>>();
    auto render=[current,image,exposure,value] {value->setText(QString("曝光 %1 EV").arg(exposure->value()/10.0,0,'f',1));if(*current) image->setPixmap(QPixmap::fromImage(toneMap(**current,exposure->value()/10.0,true)));};
    auto *debounce=new QTimer(dialog);debounce->setSingleShot(true);debounce->setInterval(70);QObject::connect(debounce,&QTimer::timeout,dialog,render);
    QObject::connect(exposure,&QSlider::valueChanged,dialog,[debounce]{debounce->start();});
    QObject::connect(decoder,&DecodeService::ready,dialog,[current,info,image,render,entry](const DecodeResult &r){if(r.path!=entry.path||r.version!=entry.version)return;if(!r.error.isEmpty()){info->setText(r.error);image->setText("预览失败");return;}*current=r.image;info->setText(r.metadata["color"].toString()+"\n"+entry.path);render();});
    decoder->request(entry,true);dialog->show();
}

struct GalleryWindow::State {
    GalleryWindow *window; Catalog &catalog; DecodeService &decoder; ScanService scanner;
    GalleryModel model; GalleryFilter filter;
    QListView *view; QLineEdit *search; QComboBox *format,*root,*resolution,*status,*sort,*order;QCheckBox *favorites,*background;
    QListWidget *directoryList; QCheckBox *automaticScan; QTextEdit *details; QLabel *count,*tasks; QPushButton *refresh,*cancel,*add,*remove,*exclude;QTimer reload,tick,searchDelay,automatic;
    bool editing=false; quint64 running=0;QString runningPath;int backgroundCursor=0;QSet<QString> attempted;int processed=0;
    State(GalleryWindow *w,Catalog &c,DecodeService &d):window(w),catalog(c),decoder(d),scanner(w),model(d,w),filter(w) {}
    Entries selected() const {Entries out;for(const auto &i:view->selectionModel()->selectedIndexes())out<<model.entry(filter.mapToSource(i).row());return out;}
    void applyFilters() {filter.setFilters(search->text(),format->currentData().toString(),root->currentData().toString(),resolution->currentIndex(),favorites->isChecked(),status->currentIndex());count->setText(QString("显示 %1 / %2 项").arg(filter.rowCount()).arg(model.rowCount()));tick.start();}
    void showDetails() {
        auto rows=selected();if(rows.isEmpty()){details->setPlainText("选择素材查看完整路径与信息。\n\n先添加素材文件夹。目录仅建立索引，不搬动原文件。\n\n分辨率随后台读取逐步更新；可暂停后台读取。");return;}
        const auto &e=rows.front();details->setPlainText(QString("已选 %1 项\n\n%2\n\n格式：%3\n分辨率：%4 × %5\n大小：%6\n通道：%7\n修改：%8\n状态：%9\n\n%10\n%11").arg(rows.size()).arg(e.path,e.format.toUpper()).arg(e.width).arg(e.height).arg(humanSize(e.size)).arg(e.channels).arg(QDateTime::fromMSecsSinceEpoch(e.modified).toString("yyyy-MM-dd HH:mm:ss"),stateText(e),e.color,e.error));
    }
    void reloadCatalog() {
        QSet<QString> paths;for(const auto &e:selected())paths.insert(e.path);
        const QString current=root->currentData().toString();const QStringList roots=catalog.roots();QStringList shown;for(int i=1;i<root->count();++i)shown<<root->itemData(i).toString();
        if(shown!=roots) {QSignalBlocker block(root);QSignalBlocker blockList(directoryList);root->clear();directoryList->clear();root->addItem("全部目录",QString());directoryList->addItem("全部素材");for(const auto &p:roots){root->addItem(p,p);directoryList->addItem(p);}root->setCurrentIndex(std::max(0,root->findData(current)));directoryList->setCurrentRow(root->currentIndex());}
        model.setEntries(catalog.entries());
        // Reset only occurs when paths are added/removed. Restore multi-selection by stable path.
        QItemSelection selection;for(int i=0;i<filter.rowCount();++i)if(paths.contains(model.entry(filter.mapToSource(filter.index(i,0)).row()).path))selection.select(filter.index(i,0),filter.index(i,0));
        view->selectionModel()->select(selection,QItemSelectionModel::ClearAndSelect);applyFilters();showDetails();
    }
    void scan() {if(editing||scanner.busy())return;attempted.clear();refresh->setEnabled(false);cancel->setEnabled(true);add->setEnabled(false);remove->setEnabled(false);exclude->setEnabled(false);tasks->setText("正在扫描…");scanner.start(catalog.roots(),catalog.exclusions(),catalog.entries());}
    void schedule() {
        if(running)return;
        // Never enqueue the whole library. At most one worker job exists; visible tiles win each dispatch.
        const int stepX=std::max(16,view->gridSize().width()/2),stepY=std::max(16,view->gridSize().height()/2);
        const int columns=std::max(1,view->viewport()->width()/std::max(1,view->gridSize().width()));
        QSet<int> visibleRows;
        // Probe viewport cells instead of asking visualRect() for every library row.
        for(int y=0;y<view->viewport()->height();y+=stepY)for(int x=0;x<view->viewport()->width();x+=stepX) {
            const auto i=view->indexAt(QPoint(x,y));if(!i.isValid())continue;
            for(int r=std::max(0,i.row()-columns);r<=std::min(filter.rowCount()-1,i.row()+columns);++r)visibleRows.insert(r);
        }
        auto candidates=visibleRows.values();std::sort(candidates.begin(),candidates.end());
        auto wanted=[this](const Entry &e){return (e.status=="pending"||e.status=="ready")&&!attempted.contains(cacheKey(e.path,e.version))&&!QFileInfo::exists(decoder.thumbnailPath(e));};
        auto dispatch=[this](const Entry &e){attempted.insert(cacheKey(e.path,e.version));runningPath=e.path;running=decoder.request(e);};
        for(int i:candidates) {auto index=filter.index(i,0);const auto &e=model.entry(filter.mapToSource(index).row());if(wanted(e)){dispatch(e);return;}}
        if(!background->isChecked())return;
        // Serial background reads discover metadata even for images hidden by a resolution filter.
        for(int n=0;n<model.rowCount();++n) {backgroundCursor=backgroundCursor%std::max(1,model.rowCount());const auto &e=model.entry(backgroundCursor++);if(e.status=="pending"&&!attempted.contains(cacheKey(e.path,e.version))){dispatch(e);return;}}
    }
};

GalleryWindow::GalleryWindow(Catalog &catalog,DecodeService &decoder,QWidget *parent):QMainWindow(parent),s_(std::make_unique<State>(this,catalog,decoder)) {
    auto &s=*s_;setWindowTitle("HDR Shelf · 素材库");resize(1280,800);
    auto *central=new QWidget(this);setCentralWidget(central);auto *layout=new QVBoxLayout(central);
    auto *tools=new QHBoxLayout;layout->addLayout(tools);
    auto button=[&](const QString &title,const char *name){auto *b=new QPushButton(title,this);b->setObjectName(name);tools->addWidget(b);return b;};
    s.add=button("添加文件夹","addFolderButton");s.remove=button("移除目录","removeFolderButton");s.exclude=button("排除子目录","excludeFolderButton");s.refresh=button("刷新扫描","refreshButton");s.cancel=button("取消扫描","cancelScanButton");s.cancel->setEnabled(false);
    s.background=new QCheckBox("后台读取信息",this);s.background->setChecked(true);s.background->setObjectName("backgroundDecode");tools->addWidget(s.background);s.automaticScan=new QCheckBox("每 5 分钟刷新",this);s.automaticScan->setObjectName("automaticScan");s.automaticScan->setChecked(QSettings().value("gallery/automaticScan",true).toBool());tools->addWidget(s.automaticScan);tools->addStretch();
    auto *filters=new QHBoxLayout;layout->addLayout(filters);
    s.search=new QLineEdit(this);s.search->setPlaceholderText("搜索文件名或路径");s.search->setObjectName("searchEdit");filters->addWidget(s.search,2);
    auto combo=[&](const char *name){auto *c=new QComboBox(this);c->setObjectName(name);filters->addWidget(c);return c;};
    s.format=combo("formatFilter");s.format->addItem("所有格式",QString());s.format->addItem("HDR","hdr");s.format->addItem("EXR","exr");
    s.root=combo("rootFilter");s.root->setMaximumWidth(180);s.root->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);s.root->setMinimumContentsLength(8);s.root->addItem("全部目录",QString());
    s.resolution=combo("resolutionFilter");s.resolution->addItems({"所有分辨率","小于 4K","4K–8K","8K–16K","16K 及以上","尚未读取"});s.resolution->setToolTip("按图像长边像素数分组；4K = 4096 像素");
    s.status=combo("statusFilter");s.status->addItems({"所有状态","就绪","异常","等待读取","离线或消失"});
    s.favorites=new QCheckBox("仅收藏",this);s.favorites->setObjectName("favoriteFilter");filters->addWidget(s.favorites);
    auto *sorting=new QHBoxLayout;layout->addLayout(sorting);s.sort=new QComboBox(this);s.sort->setObjectName("sortCombo");s.sort->addItems({"名称","分辨率","文件大小","修改时间"});sorting->addWidget(s.sort);
    s.order=new QComboBox(this);s.order->setObjectName("sortOrder");s.order->addItems({"升序","降序"});sorting->addWidget(s.order);
    auto *favorite=new QPushButton("收藏所选",this);favorite->setObjectName("favoriteButton");sorting->addWidget(favorite);auto *unfavorite=new QPushButton("取消收藏",this);unfavorite->setObjectName("unfavoriteButton");sorting->addWidget(unfavorite);
    auto *retry=new QPushButton("重试所选",this);retry->setObjectName("retryButton");sorting->addWidget(retry);sorting->addStretch();sorting->addWidget(new QLabel("缩略图大小",this));
    auto *size=new QSlider(Qt::Horizontal,this);size->setObjectName("thumbnailSize");size->setRange(128,320);size->setMaximumWidth(180);sorting->addWidget(size);
    auto *splitter=new QSplitter(this);layout->addWidget(splitter,1);s.directoryList=new QListWidget(splitter);s.directoryList->setObjectName("directoryList");s.directoryList->setMaximumWidth(240);s.directoryList->setMinimumWidth(140);s.directoryList->addItem("全部素材");s.directoryList->setWordWrap(true);s.view=new QListView(splitter);s.view->setObjectName("galleryView");s.view->setViewMode(QListView::IconMode);s.view->setResizeMode(QListView::Adjust);s.view->setMovement(QListView::Static);s.view->setSelectionMode(QAbstractItemView::ExtendedSelection);s.view->setUniformItemSizes(true);s.view->setLayoutMode(QListView::Batched);s.view->setBatchSize(128);s.view->setSpacing(4);s.view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);s.view->setItemDelegate(new TileDelegate(s.view));
    s.filter.setSourceModel(&s.model);s.view->setModel(&s.filter);s.details=new QTextEdit(splitter);s.details->setObjectName("detailsPanel");s.details->setReadOnly(true);s.details->setMinimumWidth(230);splitter->setStretchFactor(1,4);splitter->setStretchFactor(2,1);splitter->setSizes({180,820,280});
    s.count=new QLabel(this);s.tasks=new QLabel("就绪",this);statusBar()->addWidget(s.tasks,1);statusBar()->addPermanentWidget(s.count);
    s.reload.setSingleShot(true);s.reload.setInterval(100);s.tick.setSingleShot(true);s.tick.setInterval(80);s.searchDelay.setSingleShot(true);s.searchDelay.setInterval(150);
    connect(&catalog,&Catalog::changed,this,[&s]{if(!s.reload.isActive())s.reload.start();});connect(&s.reload,&QTimer::timeout,this,[&s]{s.reloadCatalog();});
    connect(&catalog,&Catalog::failure,this,[this](const QString &error){QMessageBox::warning(this,"图库操作失败",error);});
    connect(&s.tick,&QTimer::timeout,this,[&s]{s.schedule();});connect(s.view->verticalScrollBar(),&QScrollBar::valueChanged,this,[&s]{s.tick.start();});s.view->viewport()->installEventFilter(this);
    connect(s.search,&QLineEdit::textChanged,this,[&s]{s.searchDelay.start();});connect(&s.searchDelay,&QTimer::timeout,this,[&s]{s.applyFilters();});
    for(auto *c:{s.format,s.root,s.resolution,s.status})connect(c,&QComboBox::currentIndexChanged,this,[&s]{s.applyFilters();});connect(s.favorites,&QCheckBox::toggled,this,[&s]{s.applyFilters();});
    auto sortingChanged=[&s]{s.filter.setSort(static_cast<GalleryFilter::Sort>(s.sort->currentIndex()),s.order->currentIndex()?Qt::DescendingOrder:Qt::AscendingOrder);s.tick.start();};connect(s.sort,&QComboBox::currentIndexChanged,this,sortingChanged);connect(s.order,&QComboBox::currentIndexChanged,this,sortingChanged);sortingChanged();
    connect(size,&QSlider::valueChanged,this,[&s](int value){s.view->setGridSize(QSize(value,value*2/3+70));s.view->setIconSize(QSize(value-14,value*2/3));QSettings().setValue("gallery/thumbnailSize",value);s.tick.start();});size->setValue(QSettings().value("gallery/thumbnailSize",208).toInt());s.view->setGridSize(QSize(size->value(),size->value()*2/3+70));s.view->setIconSize(QSize(size->value()-14,size->value()*2/3));
    connect(s.directoryList,&QListWidget::currentRowChanged,this,[&s](int row){if(row>=0)s.root->setCurrentIndex(row);});connect(s.root,&QComboBox::currentIndexChanged,this,[&s](int row){QSignalBlocker blocker(s.directoryList);s.directoryList->setCurrentRow(row);});
    connect(s.view->selectionModel(),&QItemSelectionModel::selectionChanged,this,[&s]{s.showDetails();});connect(s.view,&QListView::doubleClicked,this,[this,&s](const QModelIndex &i){openPreview(s.model.entry(s.filter.mapToSource(i).row()),s.catalog.directory()+"/cache",this);});
    connect(favorite,&QPushButton::clicked,this,[&s]{s.catalog.setFavorites(s.selected(),true);});connect(unfavorite,&QPushButton::clicked,this,[&s]{s.catalog.setFavorites(s.selected(),false);});
    connect(retry,&QPushButton::clicked,this,[&s]{for(const auto &e:s.selected()){s.attempted.remove(cacheKey(e.path,e.version));s.catalog.setStatus(e.path,"pending",{});}s.tick.start();});
    connect(s.refresh,&QPushButton::clicked,this,[&s]{s.scan();});connect(s.cancel,&QPushButton::clicked,this,[&s]{s.scanner.cancel();});
    connect(s.add,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);const auto p=QFileDialog::getExistingDirectory(this,"添加素材文件夹");if(p.isEmpty())return;s.catalog.addRoot(p);QTimer::singleShot(0,this,[&s]{s.scan();});});
    connect(s.remove,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);const auto p=s.root->currentData().toString();if(p.isEmpty()){QMessageBox::information(this,"移除目录","先在目录筛选中选择需要移除的目录。原文件不会删除。");return;}if(QMessageBox::question(this,"取消管理目录","取消管理以下目录及其索引？原文件不会删除。\n"+p)==QMessageBox::Yes)s.catalog.removeRoot(p);});
    connect(s.exclude,&QPushButton::clicked,this,[this,&s]{QScopedValueRollback guard(s.editing,true);QDialog dialog(this);dialog.setWindowTitle("排除子目录");dialog.resize(620,340);QVBoxLayout box(&dialog);QLabel hint("排除目录及所有子目录；不会删除磁盘文件。",&dialog);box.addWidget(&hint);QListWidget paths(&dialog);paths.addItems(s.catalog.exclusions());box.addWidget(&paths);QHBoxLayout row;QPushButton add("添加排除目录",&dialog),remove("移除所选排除项",&dialog);row.addWidget(&add);row.addWidget(&remove);box.addLayout(&row);QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);box.addWidget(&buttons);connect(&add,&QPushButton::clicked,&dialog,[&]{auto p=QFileDialog::getExistingDirectory(&dialog,"选择排除目录");if(!p.isEmpty()&&paths.findItems(normalizedPath(p),Qt::MatchExactly).isEmpty())paths.addItem(normalizedPath(p));});connect(&remove,&QPushButton::clicked,&dialog,[&]{delete paths.takeItem(paths.currentRow());});connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()==QDialog::Accepted){QStringList values;for(int i=0;i<paths.count();++i)values<<paths.item(i)->text();s.catalog.setExclusions(values);QTimer::singleShot(0,this,[&s]{s.scan();});}});
    connect(&s.scanner,&ScanService::batch,&catalog,&Catalog::upsert);connect(&s.scanner,&ScanService::unavailableBatch,&catalog,&Catalog::setStatuses);
    connect(&s.scanner,&ScanService::progress,this,[&s](int files,int errors){s.tasks->setText(QString("扫描：%1 个素材 · %2 个目录错误").arg(files).arg(errors));});
    connect(&s.scanner,&ScanService::finished,this,[&s](bool canceled){s.refresh->setEnabled(true);s.cancel->setEnabled(false);s.add->setEnabled(true);s.remove->setEnabled(true);s.exclude->setEnabled(true);s.tasks->setText(canceled?"扫描已取消，保留已完成结果":"扫描完成；缩略图和信息继续逐项读取");s.reload.start();});
    connect(&decoder,&DecodeService::ready,this,[&s](const DecodeResult &r){if(r.id!=s.running)return;s.running=0;s.catalog.decoded(r);s.model.thumbnailReady(r.path);++s.processed;s.tick.start(150);});
    connect(s.background,&QCheckBox::toggled,this,[&s](bool enabled){QSettings().setValue("gallery/backgroundDecode",enabled);if(!enabled&&s.running){s.decoder.cancelAll();s.running=0;s.attempted.clear();}if(enabled)s.tick.start();});s.background->setChecked(QSettings().value("gallery/backgroundDecode",true).toBool());
    s.automatic.setInterval(5*60*1000);connect(&s.automatic,&QTimer::timeout,this,[&s]{if(s.automaticScan->isChecked()&&!s.scanner.busy())s.scan();});s.automatic.start();connect(s.automaticScan,&QCheckBox::toggled,this,[](bool enabled){QSettings().setValue("gallery/automaticScan",enabled);});
    restoreGeometry(QSettings().value("gallery/geometry").toByteArray());
    s.reloadCatalog();QTimer::singleShot(500,this,[&s]{if(!s.catalog.roots().isEmpty())s.scan();});
}
GalleryWindow::~GalleryWindow() {QSettings().setValue("gallery/geometry",saveGeometry());s_->decoder.cancelAll();}
bool GalleryWindow::eventFilter(QObject *watched,QEvent *event) {if(s_&&watched==s_->view->viewport()&&(event->type()==QEvent::Resize||event->type()==QEvent::Show))s_->tick.start();return QMainWindow::eventFilter(watched,event);}
}
