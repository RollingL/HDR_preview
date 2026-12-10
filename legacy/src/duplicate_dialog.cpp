#include "duplicate_dialog.h"
#include "ui_tokens.h"
#include "catalog.h"
#include "cache_store.h"
#include "decode.h"
#include "duplicates.h"
#include "ui_icons.h"
#include <QCache>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QStyledItemDelegate>
#include <QTextEdit>
#include <QTextCursor>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <array>
#include <algorithm>

namespace hdr {
namespace {
constexpr int GroupRole=Qt::UserRole, MemberRole=Qt::UserRole+1;
struct CleanupTask {DuplicateGroup group;QStringList selected;int number=0;};
struct CleanupReport {QVector<DuplicateCleanupResult> groups;QVector<int> numbers;bool cancelled=false;};
class DuplicateDelegate final:public QStyledItemDelegate {
public:
    std::function<QPixmap(const QModelIndex &)> thumbnail;
    explicit DuplicateDelegate(QObject *parent):QStyledItemDelegate(parent){}
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &index)const override{return QSize(300,index.parent().isValid()?128:44);}
    void paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &index)const override {
        if(!index.parent().isValid()||index.column()!=1){QStyledItemDelegate::paint(p,o,index);return;}
        p->save();p->fillRect(o.rect,(o.state&QStyle::State_Selected)?o.palette.highlight():o.palette.base());
        QRect imageRect(o.rect.left()+10,o.rect.top()+12,176,104);p->fillRect(imageRect,QColor(ui::RaisedBackground));const auto image=thumbnail(index);
        if(!image.isNull()){QSize size=image.size();size.scale(imageRect.size(),Qt::KeepAspectRatio);QRect target(QPoint(),size);target.moveCenter(imageRect.center());p->drawPixmap(target,image);}
        else {p->setPen(o.palette.mid().color());p->drawText(imageRect,Qt::AlignCenter,index.data(Qt::UserRole+2).toString().isEmpty()?QStringLiteral("缩略图待读取"):index.data(Qt::UserRole+2).toString());}
        const int left=imageRect.right()+18,width=std::max(0,o.rect.right()-left-12);p->setPen(o.palette.text().color());auto font=o.font;font.setBold(true);p->setFont(font);QFontMetrics fm(font);
        p->drawText(QRect(left,o.rect.top()+23,width,25),Qt::AlignVCenter,fm.elidedText(index.data(Qt::DisplayRole).toString(),Qt::ElideMiddle,width));
        p->setFont(o.font);p->setPen((o.state&QStyle::State_Selected)?o.palette.highlightedText().color():QColor(ui::TextSecondary));p->drawText(QRect(left,o.rect.top()+58,width,24),Qt::AlignVCenter,o.fontMetrics.elidedText(index.data(Qt::ToolTipRole).toString(),Qt::ElideMiddle,width));
        p->restore();
    }
};
}
struct DuplicateDialog::State {
    DuplicateDialog *dialog;Catalog &catalog;QTreeWidget *tree;QPushButton *scan,*cancel,*clean,*detailsButton;QLabel *status,*selectionHint;QProgressBar *progress;QStringList detailRecords;int omittedDetails=0;
    QFutureWatcher<DuplicateScanResult> scanJob;QFutureWatcher<CleanupReport> cleanupJob;
    QVector<DuplicateGroup> results;Cancel stop;bool working=false,closing=false,updating=false,cleanupPending=false;quint64 generation=0;
    std::array<std::unique_ptr<DecodeService>,4> decoders;std::array<quint64,4> running{};std::array<QString,4> activePaths;
    QCache<QString,QPixmap> images{32*1024};QSet<QString> attempted,invalidImages;QTimer thumbnails,drain;QVector<CleanupTask> pending;DuplicateTrash trash;
    State(DuplicateDialog *d,Catalog &c,const QString &cache,DuplicateTrash callback):dialog(d),catalog(c),trash(std::move(callback)){for(auto &decoder:decoders)decoder=std::make_unique<DecodeService>(cache);}
    void appendLog(const QString &text){if(detailRecords.size()>=1000){detailRecords.removeFirst();++omittedDetails;}detailRecords<<text.left(8192);detailsButton->setText(QString("查看详情 (%1)").arg(detailRecords.size()));detailsButton->setVisible(true);}
    void showDetails(){QDialog details(dialog);details.setWindowTitle("查重详情");details.setObjectName("duplicateDetailsDialog");details.resize(800,520);QVBoxLayout layout(&details);QTextEdit text(&details);text.setObjectName("duplicateDetailsText");text.setReadOnly(true);text.setPlainText((omittedDetails?QString("仅保留最近 1000 条记录；更早的 %1 条已省略。\n\n").arg(omittedDetails):QString())+detailRecords.join("\n\n"));layout.addWidget(&text);QDialogButtonBox buttons(QDialogButtonBox::Close,&details);QObject::connect(&buttons,&QDialogButtonBox::rejected,&details,&QDialog::reject);layout.addWidget(&buttons);details.exec();}
    void contextMenu(const QPoint &position){
        if(working)return;auto *clicked=tree->itemAt(position);if(!clicked||!clicked->parent())return;
        if(!clicked->isSelected()){tree->clearSelection();tree->setCurrentItem(clicked);clicked->setSelected(true);}
        QList<QTreeWidgetItem*> targets;for(auto *item:tree->selectedItems())if(item->parent()&&(item->flags()&Qt::ItemIsUserCheckable))targets<<item;
        QMenu menu(tree);menu.setObjectName("duplicateContextMenu");auto *check=menu.addAction("勾选");check->setObjectName("duplicateCheckAction");auto *uncheck=menu.addAction("取消勾选");uncheck->setObjectName("duplicateUncheckAction");check->setEnabled(!targets.isEmpty());uncheck->setEnabled(std::any_of(targets.begin(),targets.end(),[](const auto *item){return item->checkState(0)==Qt::Checked;}));
        const auto *chosen=menu.exec(tree->viewport()->mapToGlobal(position));if(chosen!=check&&chosen!=uncheck)return;updating=true;for(auto *item:targets)item->setCheckState(0,chosen==check?Qt::Checked:Qt::Unchecked);updating=false;buttons();
    }
    const Entry *entry(const QModelIndex &index)const{const int g=index.data(GroupRole).toInt(),m=index.data(MemberRole).toInt();if(!index.parent().isValid()||g<0||g>=results.size()||m<0||m>=results[g].members.size())return nullptr;return &results[g].members[m].entry;}
    QPixmap thumbnail(const QModelIndex &index){const auto *e=entry(index);if(!e)return {};const auto key=cacheKey(e->path,e->version);if(auto *image=images.object(key))return *image;QPixmap image(decoders[0]->thumbnailPath(*e));if(!image.isNull()){images.insert(key,new QPixmap(image),std::max(1,int(image.width()*image.height()*4/1024)));dialog->setProperty("thumbnailCacheEntries",images.size());return image;}invalidImages.insert(key);if(!working&&!closing&&!attempted.contains(key))thumbnails.start();return {};}
    QVector<CleanupTask> selection(bool *valid=nullptr)const{
        QVector<CleanupTask> tasks;bool safe=true;
        for(int g=0;g<tree->topLevelItemCount();++g){auto *group=tree->topLevelItem(g);CleanupTask task{results[g],{},g+1};for(int m=0;m<group->childCount();++m)if(group->child(m)->checkState(0)==Qt::Checked)task.selected<<results[g].members[m].entry.path;
            if(!task.selected.isEmpty()){if(task.selected.size()>=results[g].members.size())safe=false;tasks<<task;}}
        if(valid)*valid=safe;return tasks;
    }
    void buttons(){bool safe=true;const auto selected=selection(&safe);int count=0;for(const auto &task:selected)count+=task.selected.size();scan->setEnabled(!working);cancel->setEnabled(working);tree->setEnabled(!working);clean->setEnabled(!working&&safe&&count>0);selectionHint->setText(safe?QString("已选择 %1 份副本 · 每组保留未选中的文件").arg(count):QString("不能清理整组文件：请在每个选中分组内至少保留一份。"));}
    void setBusy(bool value){working=value;dialog->setProperty("duplicateBusy",value);buttons();}
    void stopThumbnails(){thumbnails.stop();for(int i=0;i<4;++i){running[i]=0;activePaths[i].clear();decoders[i]->cancelAll();}}
    bool thumbnailsIdle()const{for(const auto &decoder:decoders)if(!decoder->isIdle())return false;return true;}
    void scheduleThumbnails(){
        if(working||closing)return;QVector<const Entry*> visible;
        const auto area=tree->viewport()->rect();auto *item=tree->itemAt(QPoint(5,1));if(!item&&tree->topLevelItemCount())item=tree->topLevelItem(0);
        while(item){const auto rect=tree->visualItemRect(item);if(rect.top()>area.bottom())break;if(item->parent()&&rect.intersects(area)){const int g=item->data(1,GroupRole).toInt(),m=item->data(1,MemberRole).toInt();const auto &e=results[g].members[m].entry;const auto key=cacheKey(e.path,e.version);if(!attempted.contains(key)&&(invalidImages.contains(key)||!QFileInfo::exists(decoders[0]->thumbnailPath(e))))visible<<&e;}item=tree->itemBelow(item);}
        for(int i=0;i<4;++i){if(running[i])continue;while(!visible.isEmpty()){const auto *e=visible.takeFirst();const auto key=cacheKey(e->path,e->version);if(attempted.contains(key))continue;attempted.insert(key);activePaths[i]=e->path;running[i]=decoders[i]->request(*e);break;}}
    }
    void startScan(){
        if(working||closing)return;scan->setText("重新查重");stopThumbnails();results.clear();tree->clear();attempted.clear();invalidImages.clear();images.clear();detailRecords.clear();omittedDetails=0;detailsButton->setVisible(false);progress->setRange(0,0);status->setText("正在核验完整文件内容…");stop=std::make_shared<std::atomic_bool>(false);setBusy(true);
        const auto snapshot=catalog.entries();const auto token=stop;const auto epoch=++generation;QPointer<DuplicateDialog> guarded(dialog);
        scanJob.setFuture(QtConcurrent::run([snapshot,token,guarded,epoch]{return findDuplicates(snapshot,token,[guarded,epoch](qint64 done,qint64 total,const QString &path){QMetaObject::invokeMethod(QCoreApplication::instance(),[guarded,epoch,done,total,path]{if(!guarded)return;auto &s=*guarded->s_;if(!s.working||s.closing||s.generation!=epoch)return;s.progress->setRange(0,1000);s.progress->setValue(total>0?int(double(done)/double(total)*1000):0);s.status->setText(QString("正在核验 %1 / %2 · %3").arg(done).arg(total).arg(s.catalog.displayPath(path)));},Qt::QueuedConnection);});}));
    }
    void finishScan(){
        const auto result=scanJob.result();results=result.groups;updating=true;
        for(int g=0;g<results.size();++g){const auto &group=results[g];auto *header=new QTreeWidgetItem(tree);header->setText(0,QString("第 %1 组 · %2 份文件 · 可清理容量上限 %3").arg(g+1).arg(group.members.size()).arg(humanSize(group.reclaimableBytes)));header->setFirstColumnSpanned(true);header->setFlags(header->flags()&~Qt::ItemIsSelectable);
            for(int m=0;m<group.members.size();++m){const auto &member=group.members[m];const auto &e=member.entry;auto *item=new QTreeWidgetItem(header);for(int c=0;c<4;++c){item->setData(c,GroupRole,g);item->setData(c,MemberRole,m);}item->setText(1,QFileInfo(entryDisplayPath(e)).fileName());item->setToolTip(1,entryDisplayPath(e));item->setText(2,humanSize(e.size));item->setText(3,member.hardLink?"硬链接\n保留":"独立文件");item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(0,Qt::Unchecked);if(member.hardLink)item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);}
            header->setExpanded(true);
        }
        updating=false;for(const auto &issue:result.issues)appendLog(catalog.displayPath(issue.path)+"\n"+issue.code+"："+issue.message);progress->setRange(0,1000);progress->setValue(result.cancelled?0:1000);status->setText(QString("%1 · %2 组 · %3 项提示").arg(result.cancelled?"查重已取消":"查重完成").arg(results.size()).arg(result.issues.size()));setBusy(false);if(closing)drain.start();else thumbnails.start();
    }
    void startCleanup(){
        bool safe=true;auto tasks=selection(&safe);if(working||!safe||tasks.isEmpty())return;int count=0;QStringList details;
        for(const auto &task:tasks){count+=task.selected.size();details<<QString("第 %1 组").arg(task.number)<<"保留未选中的文件：";for(const auto &m:task.group.members)if(!task.selected.contains(m.entry.path))details<<entryDisplayPath(m.entry);details<<"移入回收站：";for(const auto &m:task.group.members)if(task.selected.contains(m.entry.path))details<<entryDisplayPath(m.entry);details<<"";}
        QDialog confirm(dialog);confirm.setWindowTitle("确认删除所选副本");confirm.setObjectName("duplicateCleanupConfirmation");confirm.resize(760,520);QVBoxLayout box(&confirm);QLabel hint(QString("将 %1 组中的 %2 份所选副本移入回收站。每组清理前重新核验内容及保留文件；失败时不会永久删除。").arg(tasks.size()).arg(count),&confirm);hint.setWordWrap(true);box.addWidget(&hint);QTextEdit paths(&confirm);paths.setObjectName("duplicateConfirmationPaths");paths.setReadOnly(true);paths.setPlainText(details.join('\n'));box.addWidget(&paths,1);QDialogButtonBox choices(QDialogButtonBox::Yes|QDialogButtonBox::No,&confirm);choices.button(QDialogButtonBox::Yes)->setText("移入回收站");choices.button(QDialogButtonBox::Yes)->setAutoDefault(false);choices.button(QDialogButtonBox::No)->setText("取消");choices.button(QDialogButtonBox::No)->setDefault(true);choices.button(QDialogButtonBox::No)->setFocus();box.addWidget(&choices);QObject::connect(&choices,&QDialogButtonBox::accepted,&confirm,&QDialog::accept);QObject::connect(&choices,&QDialogButtonBox::rejected,&confirm,&QDialog::reject);if(confirm.exec()!=QDialog::Accepted)return;
        ++generation;stopThumbnails();pending=std::move(tasks);cleanupPending=true;stop=std::make_shared<std::atomic_bool>(false);setBusy(true);progress->setRange(0,0);status->setText("正在停止缩略图读取，准备重新核验…");drain.start();
    }
    void drained(){
        if(!thumbnailsIdle()){drain.start();return;}
        if(cleanupPending){cleanupPending=false;if(closing||stop->load()){pending.clear();setBusy(false);status->setText("清理已取消，未删除文件。");if(closing)dialog->QDialog::reject();else {attempted.clear();thumbnails.start();}return;}
            const auto tasks=std::move(pending);const auto token=stop;const auto trashCallback=trash;const auto cacheRoot=QDir::cleanPath(QDir(decoders[0]->cacheDirectory()).absoluteFilePath(".."));status->setText("正在逐组核验并移入回收站…");cleanupJob.setFuture(QtConcurrent::run([tasks,token,trashCallback,cacheRoot]{CleanupReport report;for(const auto &task:tasks){if(token->load()){report.cancelled=true;break;}QString retained;for(const auto &member:task.group.members)if(!task.selected.contains(member.entry.path)&&QFileInfo(member.entry.path).isReadable()&&fileVersion(member.entry.path)==member.entry.version){retained=member.entry.path;break;}DuplicateCleanupResult result;if(retained.isEmpty())result.error="没有已确认可访问的保留文件，该组未清理。";else result=verifyAndTrashDuplicateGroup(task.group,retained,task.selected,token,trashCallback);
                for(auto &item:result.items)if(item.success){
                    const auto member=std::find_if(task.group.members.cbegin(),task.group.members.cend(),[&item](const auto &candidate){return candidate.entry.path==item.path;});
                    QString error;
                    if(member==task.group.members.cend()||!CacheStore::removeThumbnail(cacheRoot,cacheKey(member->entry.path,member->entry.version),&error)){
                        item.success=false;item.error="文件已移入回收站，但缓存清理失败；索引已保留，请刷新图库后重试。\n"+error;
                    }
                }
                report.numbers<<task.number;report.groups<<result;if(result.cancelled){report.cancelled=true;break;}}return report;}));
        }else if(closing&&!working)dialog->QDialog::reject();
    }
    void finishCleanup(){const auto report=cleanupJob.result();QStringList removed;int failedGroups=0;for(int g=0;g<report.groups.size();++g){const auto &result=report.groups[g];if(!result.error.isEmpty()||std::any_of(result.items.begin(),result.items.end(),[](const auto &item){return !item.success;}))++failedGroups;appendLog(QString("第 %1 组").arg(report.numbers[g]));if(!result.error.isEmpty())appendLog(result.error);for(const auto &item:result.items){appendLog((item.success?QString("已移入回收站："):QString("未移除："))+catalog.displayPath(item.path)+(item.error.isEmpty()?QString():"\n"+item.error));if(item.success)removed<<item.path;}}
        if(!removed.isEmpty()&&!catalog.removeFiles(removed))appendLog("文件已移入回收站，但索引更新失败，请刷新图库。");results.clear();tree->clear();images.clear();progress->setRange(0,1000);progress->setValue(0);status->setText(QString("%1 · 已移入回收站 %2 项 · 失败 %3 组。请重新查重后继续。").arg(report.cancelled?"清理已取消":"本次清理结束").arg(removed.size()).arg(failedGroups));setBusy(false);if(closing)drain.start();}
    void requestCancel(){if(stop)*stop=true;cancel->setEnabled(false);status->setText("正在取消，请稍候…");}
};
DuplicateDialog::DuplicateDialog(Catalog &catalog,const QString &cacheDirectory,QWidget *parent,DuplicateTrash trash):QDialog(parent),s_(std::make_unique<State>(this,catalog,cacheDirectory,std::move(trash))){
    setWindowTitle("文件查重");resize(1280,820);setMinimumSize(800,560);auto &s=*s_;auto *layout=new QVBoxLayout(this);layout->setContentsMargins(16,16,16,12);layout->setSpacing(10);auto *actions=new QHBoxLayout;auto *back=new QPushButton("关闭",this);back->setObjectName("duplicatesBackButton");back->setIcon(ui::icon(u"x"));auto *title=new QLabel("文件查重",this);title->setObjectName("appTitle");title->setProperty("role","heading");actions->addWidget(title);actions->addStretch();s.scan=new QPushButton("开始查重",this);s.scan->setObjectName("duplicatesScanButton");s.scan->setIcon(ui::icon(u"refresh-cw"));s.scan->setProperty("role","primary");s.cancel=new QPushButton("取消任务",this);s.cancel->setObjectName("duplicatesCancelButton");s.cancel->setIcon(ui::icon(u"x"));actions->addWidget(s.scan);actions->addWidget(s.cancel);s.detailsButton=new QPushButton("查看详情",this);s.detailsButton->setObjectName("duplicateDetailsButton");s.detailsButton->setIcon(ui::icon(u"file-text"));s.detailsButton->setVisible(false);actions->addWidget(s.detailsButton);actions->addWidget(back);actions->setSpacing(8);layout->addLayout(actions);
    auto *hint=new QLabel("开始查重后，将按完整 SHA-256 和逐字节核验显示重复文件。勾选要删除的副本，每组至少保留一份；硬链接保留。",this);hint->setWordWrap(true);hint->setProperty("role","secondary");layout->addWidget(hint);s.status=new QLabel(this);s.status->setObjectName("duplicateStatus");s.status->setWordWrap(true);s.status->setTextFormat(Qt::PlainText);layout->addWidget(s.status);s.progress=new QProgressBar(this);s.progress->setTextVisible(false);layout->addWidget(s.progress);
    s.tree=new QTreeWidget(this);s.tree->setObjectName("duplicateGroups");s.tree->setContextMenuPolicy(Qt::CustomContextMenu);s.tree->setHeaderLabels({"删除","预览 / 文件名 / 完整路径","大小","存储关系"});s.tree->setColumnWidth(0,70);s.tree->setColumnWidth(2,110);s.tree->setColumnWidth(3,130);s.tree->header()->setStretchLastSection(false);s.tree->header()->setSectionResizeMode(1,QHeaderView::Stretch);s.tree->setIndentation(16);s.tree->setSelectionMode(QAbstractItemView::ExtendedSelection);s.tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);auto *delegate=new DuplicateDelegate(s.tree);delegate->thumbnail=[&s](const QModelIndex &index){return s.thumbnail(index);};s.tree->setItemDelegate(delegate);layout->addWidget(s.tree,1);
    s.selectionHint=new QLabel(this);s.selectionHint->setObjectName("duplicateSelectionHint");s.selectionHint->setWordWrap(true);layout->addWidget(s.selectionHint);auto *bottom=new QHBoxLayout;auto *note=new QLabel("移入回收站后文件仍占磁盘空间，最终释放量以系统为准。",this);note->setWordWrap(true);note->setProperty("role","secondary");bottom->addWidget(note,1);s.clean=new QPushButton("删除所选副本…",this);s.clean->setObjectName("duplicatesCleanButton");s.clean->setIcon(ui::icon(u"trash-2"));s.clean->setAutoDefault(false);bottom->addWidget(s.clean);layout->addLayout(bottom);
    s.thumbnails.setSingleShot(true);s.thumbnails.setInterval(0);s.drain.setSingleShot(true);s.drain.setInterval(20);connect(&s.thumbnails,&QTimer::timeout,this,[&s]{s.scheduleThumbnails();});connect(&s.drain,&QTimer::timeout,this,[&s]{s.drained();});connect(s.tree->verticalScrollBar(),&QScrollBar::valueChanged,this,[&s]{s.thumbnails.start();});
    for(int i=0;i<4;++i)connect(s.decoders[i].get(),&DecodeService::ready,this,[&s,i](const DecodeResult &r){if(r.id!=s.running[i])return;s.running[i]=0;s.activePaths[i].clear();s.catalog.decoded(r);s.images.remove(cacheKey(r.path,r.version));if(!r.error.isEmpty()){for(int g=0;g<s.tree->topLevelItemCount();++g)for(int m=0;m<s.tree->topLevelItem(g)->childCount();++m)if(s.results[g].members[m].entry.path==r.path)s.tree->topLevelItem(g)->child(m)->setData(1,Qt::UserRole+2,"缩略图读取异常");if(!s.status->text().contains("缩略图异常"))s.status->setText(s.status->text()+" · 缩略图异常，查看详情");s.appendLog("缩略图读取失败："+s.catalog.displayPath(r.path)+"\n"+r.error);}s.tree->viewport()->update();s.thumbnails.start();});
    connect(s.detailsButton,&QPushButton::clicked,this,[&s]{s.showDetails();});connect(s.tree,&QWidget::customContextMenuRequested,this,[&s](const QPoint &p){s.contextMenu(p);});
    connect(s.scan,&QPushButton::clicked,this,[&s]{s.startScan();});connect(s.cancel,&QPushButton::clicked,this,[&s]{s.requestCancel();});connect(s.clean,&QPushButton::clicked,this,[&s]{s.startCleanup();});connect(back,&QPushButton::clicked,this,&DuplicateDialog::reject);connect(s.tree,&QTreeWidget::itemChanged,this,[&s]{if(!s.updating)s.buttons();});connect(&s.scanJob,&QFutureWatcher<DuplicateScanResult>::finished,this,[&s]{s.finishScan();});connect(&s.cleanupJob,&QFutureWatcher<CleanupReport>::finished,this,[&s]{s.finishCleanup();});s.progress->setRange(0,1000);s.progress->setValue(0);s.status->setText("尚未开始查重。点击“开始查重”核验图库中的文件内容。");s.setBusy(false);
}
DuplicateDialog::~DuplicateDialog(){if(s_->stop)*s_->stop=true;s_->stopThumbnails();}
bool DuplicateDialog::busy()const{return s_->working;}
void DuplicateDialog::reject(){s_->closing=true;s_->stopThumbnails();if(s_->working)s_->requestCancel();s_->drain.start();}
void DuplicateDialog::closeEvent(QCloseEvent *event){event->ignore();reject();}
}
