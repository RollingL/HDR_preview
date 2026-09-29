#include "duplicate_dialog.h"
#include "catalog.h"
#include "duplicates.h"
#include <QCloseEvent>
#include <QCoreApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QTextCursor>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace hdr {
struct DuplicateDialog::State {
    DuplicateDialog *dialog; Catalog &catalog;
    QListWidget *groups; QTreeWidget *members; QComboBox *keep;
    QPushButton *scan,*cancel,*clean; QLabel *status; QProgressBar *progress; QTextEdit *log;
    QFutureWatcher<DuplicateScanResult> scanJob;
    QFutureWatcher<DuplicateCleanupResult> cleanupJob;
    QVector<DuplicateGroup> results; Cancel stop; bool working=false,closing=false,updating=false; quint64 generation=0;
    State(DuplicateDialog *d,Catalog &c):dialog(d),catalog(c) {}
    int groupIndex() const {return groups->currentRow();}
    QStringList selectedPaths() const {
        QStringList paths;
        for(int i=0;i<members->topLevelItemCount();++i){const auto *item=members->topLevelItem(i);if(item->checkState(0)==Qt::Checked)paths<<item->data(0,Qt::UserRole).toString();}
        return paths;
    }
    void appendLog(const QString &text) {log->moveCursor(QTextCursor::End);log->insertPlainText(text+"\n");}
    void buttons() {
        scan->setEnabled(!working);cancel->setEnabled(working);groups->setEnabled(!working);members->setEnabled(!working);keep->setEnabled(!working);
        clean->setEnabled(!working&&groupIndex()>=0&&!keep->currentData().toString().isEmpty()&&!selectedPaths().isEmpty());
    }
    void setBusy(bool value) {working=value;dialog->setProperty("duplicateBusy",value);buttons();}
    void chooseGroup() {
        updating=true;members->clear();keep->clear();keep->addItem("请选择一份保留文件",QString());
        const int index=groupIndex();
        if(index>=0&&index<results.size()) {
            const auto &group=results[index];
            for(const auto &member:group.members){const auto &entry=member.entry;auto *item=new QTreeWidgetItem(members);
                item->setText(1,entryDisplayPath(entry));item->setToolTip(1,entryDisplayPath(entry));item->setText(2,humanSize(entry.size));
                item->setText(3,member.hardLink?"硬链接 · 不参与清理":"独立文件");item->setData(0,Qt::UserRole,entry.path);item->setData(0,Qt::UserRole+1,member.hardLink);
                item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(0,Qt::Unchecked);
                if(member.hardLink){item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);item->setData(0,Qt::CheckStateRole,QVariant());}
                keep->addItem(entryDisplayPath(entry),entry.path);
            }
        }
        updating=false;buttons();
    }
    void chooseKeep() {
        if(updating)return;updating=true;const auto retained=keep->currentData().toString();keep->setToolTip(keep->currentText());
        for(int i=0;i<members->topLevelItemCount();++i){auto *item=members->topLevelItem(i);const bool available=!item->data(0,Qt::UserRole+1).toBool()&&item->data(0,Qt::UserRole).toString()!=retained;
            if(!available)item->setData(0,Qt::CheckStateRole,QVariant());
            else if(!item->data(0,Qt::CheckStateRole).isValid())item->setCheckState(0,Qt::Unchecked);
            item->setFlags(available?item->flags()|Qt::ItemIsUserCheckable:item->flags()&~Qt::ItemIsUserCheckable);
            item->setText(0,item->data(0,Qt::UserRole).toString()==retained?"保留":"");
        }
        updating=false;buttons();
    }
    void startScan() {
        if(working)return;results.clear();groups->clear();chooseGroup();log->clear();progress->setRange(0,0);status->setText("正在筛选大小并核验完整内容…");
        stop=std::make_shared<std::atomic_bool>(false);setBusy(true);const auto snapshot=catalog.entries();const auto token=stop;const auto epoch=++generation;QPointer<DuplicateDialog> guarded(dialog);
        scanJob.setFuture(QtConcurrent::run([snapshot,token,guarded,epoch]{
            return findDuplicates(snapshot,token,[guarded,epoch](qint64 done,qint64 total,const QString &path){
                if(!guarded)return;
                QMetaObject::invokeMethod(QCoreApplication::instance(),[guarded,epoch,done,total,path]{if(!guarded)return;auto &s=*guarded->s_;if(!s.working||s.closing||s.generation!=epoch)return;
                    s.progress->setRange(0,1000);s.progress->setValue(total>0?int(double(done)/double(total)*1000):0);
                    s.status->setText(QString("正在核验 %1 / %2\n%3").arg(done).arg(total).arg(s.catalog.displayPath(path)));
                },Qt::QueuedConnection);
            });
        }));
    }
    void finishScan() {
        const auto result=scanJob.result();results=result.groups;
        for(int i=0;i<results.size();++i){const auto &group=results[i];groups->addItem(QString("第 %1 组 · %2 份文件\n可清理容量上限 %3").arg(i+1).arg(group.members.size()).arg(humanSize(group.reclaimableBytes)));}
        for(const auto &issue:result.issues)appendLog(catalog.displayPath(issue.path)+"\n"+issue.code+"："+issue.message);
        progress->setRange(0,1000);progress->setValue(result.cancelled?0:1000);status->setText(QString("%1 · 找到 %2 组 · %3 项提示").arg(result.cancelled?"查重已取消":"查重完成").arg(results.size()).arg(result.issues.size()));
        setBusy(false);if(!results.isEmpty())groups->setCurrentRow(0);if(closing)dialog->reject();
    }
    void startCleanup() {
        const int index=groupIndex();const auto selected=selectedPaths();const auto retained=keep->currentData().toString();
        if(working||index<0||index>=results.size()||selected.isEmpty()||retained.isEmpty())return;
        const auto group=results[index];QStringList labels;QString keepLabel=retained;
        for(const auto &member:group.members){if(selected.contains(member.entry.path))labels<<entryDisplayPath(member.entry);if(member.entry.path==retained)keepLabel=entryDisplayPath(member.entry);}
        QDialog confirm(dialog);confirm.setWindowTitle("确认清理完全重复文件");confirm.setObjectName("duplicateCleanupConfirmation");confirm.resize(760,520);
        QVBoxLayout confirmationLayout(&confirm);QLabel explanation(QString("将 %1 个所选文件移入回收站。清理前会重新核验内容；失败时不会永久删除。").arg(selected.size()),&confirm);explanation.setWordWrap(true);confirmationLayout.addWidget(&explanation);
        QTextEdit paths(&confirm);paths.setObjectName("duplicateConfirmationPaths");paths.setReadOnly(true);paths.setPlainText("保留：\n"+keepLabel+"\n\n移入回收站：\n"+labels.join('\n'));confirmationLayout.addWidget(&paths,1);
        QDialogButtonBox choices(QDialogButtonBox::Yes|QDialogButtonBox::No,&confirm);choices.button(QDialogButtonBox::Yes)->setText("移入回收站");choices.button(QDialogButtonBox::Yes)->setAutoDefault(false);choices.button(QDialogButtonBox::No)->setText("取消");choices.button(QDialogButtonBox::No)->setDefault(true);choices.button(QDialogButtonBox::No)->setFocus();confirmationLayout.addWidget(&choices);
        QObject::connect(&choices,&QDialogButtonBox::accepted,&confirm,&QDialog::accept);QObject::connect(&choices,&QDialogButtonBox::rejected,&confirm,&QDialog::reject);
        if(confirm.exec()!=QDialog::Accepted)return;
        ++generation;
        stop=std::make_shared<std::atomic_bool>(false);const auto token=stop;setBusy(true);progress->setRange(0,0);status->setText("正在重新核验并移入回收站…");
        cleanupJob.setFuture(QtConcurrent::run([group,retained,selected,token]{return verifyAndTrashDuplicateGroup(group,retained,selected,token);}));
    }
    void finishCleanup() {
        const auto result=cleanupJob.result();int succeeded=0;
        if(!result.error.isEmpty())appendLog("清理未完成："+result.error);
        for(const auto &item:result.items){appendLog((item.success?QString("已移入回收站："):QString("未移除："))+catalog.displayPath(item.path)+(item.error.isEmpty()?QString():"\n"+item.error));if(item.success){++succeeded;catalog.setStatus(item.path,"missing","已由重复清理移入回收站");}}
        // Every destructive attempt invalidates the scan snapshot, including partial failures.
        results.clear();groups->clear();chooseGroup();progress->setRange(0,1000);progress->setValue(0);
        status->setText(QString("%1 · 已移入回收站 %2 项。请重新查重后继续。").arg(result.cancelled?"清理已取消":"本次清理结束").arg(succeeded));setBusy(false);if(closing)dialog->reject();
    }
    void requestCancel() {if(stop)*stop=true;cancel->setEnabled(false);status->setText("正在取消，请稍候…");}
};
DuplicateDialog::DuplicateDialog(Catalog &catalog,QWidget *parent):QDialog(parent),s_(std::make_unique<State>(this,catalog)) {
    setWindowTitle("完全重复文件");resize(1120,760);setMinimumSize(800,560);auto &s=*s_;auto *layout=new QVBoxLayout(this);layout->setContentsMargins(20,20,20,16);layout->setSpacing(12);
    auto *hint=new QLabel("按文件大小、SHA-256 和逐字节比较核验完全重复。先选择保留文件，再勾选要移入回收站的副本。",this);hint->setWordWrap(true);layout->addWidget(hint);
    auto *actions=new QHBoxLayout;s.scan=new QPushButton("重新查重",this);s.scan->setObjectName("duplicatesScanButton");s.cancel=new QPushButton("取消查重 / 清理",this);s.cancel->setObjectName("duplicatesCancelButton");actions->addWidget(s.scan);actions->addWidget(s.cancel);actions->addStretch();layout->addLayout(actions);
    s.status=new QLabel(this);s.status->setObjectName("duplicateStatus");s.status->setWordWrap(true);s.status->setTextFormat(Qt::PlainText);layout->addWidget(s.status);s.progress=new QProgressBar(this);s.progress->setTextVisible(false);layout->addWidget(s.progress);
    auto *splitter=new QSplitter(this);s.groups=new QListWidget(splitter);s.groups->setObjectName("duplicateGroups");s.groups->setMinimumWidth(220);s.groups->setWordWrap(true);
    auto *pane=new QWidget(splitter);auto *paneLayout=new QVBoxLayout(pane);paneLayout->setContentsMargins(8,0,0,0);paneLayout->addWidget(new QLabel("保留文件",pane));s.keep=new QComboBox(pane);s.keep->setObjectName("duplicateKeepCombo");s.keep->setMinimumContentsLength(20);s.keep->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);paneLayout->addWidget(s.keep);
    s.members=new QTreeWidget(pane);s.members->setObjectName("duplicateMembers");s.members->setRootIsDecorated(false);s.members->setHeaderLabels({"清理","完整路径","大小","存储关系"});s.members->setColumnWidth(0,100);s.members->setTextElideMode(Qt::ElideMiddle);s.members->setColumnWidth(1,380);s.members->setColumnWidth(2,90);s.members->setColumnWidth(3,170);s.members->header()->setStretchLastSection(false);s.members->header()->setSectionResizeMode(1,QHeaderView::Stretch);paneLayout->addWidget(s.members);splitter->setStretchFactor(1,1);splitter->setSizes({250,830});layout->addWidget(splitter,1);
    auto *note=new QLabel("硬链接不会计入可清理容量，也不会在此删除。回收站中的文件仍占磁盘空间，最终释放量以系统为准。",this);note->setWordWrap(true);layout->addWidget(note);
    s.log=new QTextEdit(this);s.log->setObjectName("duplicateLog");s.log->setReadOnly(true);s.log->setAcceptRichText(false);s.log->setMaximumHeight(115);s.log->setPlaceholderText("读取异常及逐项清理结果会显示在这里。");layout->addWidget(s.log);
    auto *bottom=new QHBoxLayout;bottom->addStretch();s.clean=new QPushButton("清理所选副本…",this);s.clean->setObjectName("duplicatesCleanButton");s.clean->setAutoDefault(false);bottom->addWidget(s.clean);auto *close=new QPushButton("关闭",this);close->setAutoDefault(false);bottom->addWidget(close);layout->addLayout(bottom);
    connect(s.scan,&QPushButton::clicked,this,[&s]{s.startScan();});connect(s.cancel,&QPushButton::clicked,this,[&s]{s.requestCancel();});connect(s.clean,&QPushButton::clicked,this,[&s]{s.startCleanup();});connect(close,&QPushButton::clicked,this,&DuplicateDialog::reject);
    connect(s.groups,&QListWidget::currentRowChanged,this,[&s]{s.chooseGroup();});connect(s.keep,&QComboBox::currentIndexChanged,this,[&s]{s.chooseKeep();});connect(s.members,&QTreeWidget::itemChanged,this,[&s]{if(!s.updating)s.buttons();});
    connect(&s.scanJob,&QFutureWatcher<DuplicateScanResult>::finished,this,[&s]{s.finishScan();});connect(&s.cleanupJob,&QFutureWatcher<DuplicateCleanupResult>::finished,this,[&s]{s.finishCleanup();});
    s.chooseGroup();QTimer::singleShot(0,this,[&s]{if(!s.closing)s.startScan();});
}
DuplicateDialog::~DuplicateDialog(){if(s_->stop)*s_->stop=true;}
bool DuplicateDialog::busy() const{return s_->working;}
void DuplicateDialog::reject(){s_->closing=true;if(s_->working){s_->requestCancel();return;}QDialog::reject();}
void DuplicateDialog::closeEvent(QCloseEvent *event){if(s_->working){s_->closing=true;s_->requestCancel();event->ignore();return;}QDialog::closeEvent(event);}
}
