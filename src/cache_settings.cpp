#include "cache_settings.h"
#include "cache_store.h"
#include "gallery.h"
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QtConcurrent>
namespace hdr {
CacheSettingsDialog::CacheSettingsDialog(GalleryWindow &gallery):QDialog(&gallery),gallery_(gallery) {
    setWindowTitle("缓存设置");setObjectName("cacheSettingsDialog");resize(700,300);
    auto *layout=new QVBoxLayout(this);
    current_=new QLabel(this);current_->setWordWrap(true);current_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    current_->setText("当前缓存目录：\n"+QFileInfo(gallery_.cacheDirectory()).absolutePath());layout->addWidget(current_);
    auto *hint=new QLabel("选择缓存存放位置。程序会建立 HDRShelf-cache-v1 专用子目录，保存缩略图和原图解码临时数据。\n切换位置后按需重新生成缩略图，旧位置的缓存保留。图库索引、收藏和最近预览仍保留在应用数据目录。",this);hint->setWordWrap(true);layout->addWidget(hint);
    auto *row=new QHBoxLayout;parent_=new QLineEdit(QFileInfo(QFileInfo(gallery_.cacheDirectory()).absolutePath()).absolutePath(),this);parent_->setObjectName("cacheParentEdit");row->addWidget(parent_,1);
    browse_=new QPushButton("选择位置…",this);row->addWidget(browse_);layout->addLayout(row);
    auto *buttons=new QHBoxLayout;apply_=new QPushButton("应用位置",this);apply_->setObjectName("applyCacheButton");clear_=new QPushButton("清空当前缓存",this);clear_->setObjectName("clearCacheButton");close_=new QPushButton("关闭",this);buttons->addWidget(apply_);buttons->addWidget(clear_);buttons->addStretch();buttons->addWidget(close_);layout->addLayout(buttons);
    status_=new QLabel("清空缓存会暂停读取；完成后保留暂停状态，点击图库“继续读取”再生成。不会删除源素材。",this);status_->setWordWrap(true);layout->addWidget(status_);
    connect(browse_,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getExistingDirectory(this,"选择缓存存放位置",parent_->text());if(!path.isEmpty())parent_->setText(path);});
    connect(apply_,&QPushButton::clicked,this,[this]{if(parent_->text().trimmed().isEmpty()){status_->setText("请选择缓存存放位置。");return;}run(QDir(parent_->text().trimmed()).absoluteFilePath("HDRShelf-cache-v1"),false);});
    connect(clear_,&QPushButton::clicked,this,[this]{run(QFileInfo(gallery_.cacheDirectory()).absolutePath(),true);});
    connect(close_,&QPushButton::clicked,this,&QDialog::reject);
    wait_.setInterval(25);connect(&wait_,&QTimer::timeout,this,[this]{if(gallery_.readsIdle()){wait_.stop();auto action=std::move(pending_);action();}});
}
void CacheSettingsDialog::run(const QString &root,bool clear) {
    if(busy_)return;busy_=true;wasPaused_=gallery_.readingPaused();gallery_.setReadingPaused(true);
    for(auto *button:{browse_,apply_,clear_,close_})button->setEnabled(false);parent_->setEnabled(false);status_->setText("正在停止读取并等待工作进程退出…");
    pending_=[this,root,clear]{
        status_->setText(clear?"正在清理程序缓存…":"正在检查缓存位置…");
        disconnect(&task_,nullptr,this,nullptr);
        connect(&task_,&QFutureWatcher<QString>::finished,this,[this,root,clear]{
            const auto error=task_.result();
            if(error.isEmpty()&&!clear){gallery_.setCacheDirectory(CacheStore::thumbnails(root));QSettings().setValue("cache/parent",QFileInfo(root).absolutePath());}
            gallery_.resetThumbnailScheduling();
            gallery_.setReadingPaused(clear?true:wasPaused_);
            current_->setText("当前缓存目录：\n"+QFileInfo(gallery_.cacheDirectory()).absolutePath());
            status_->setText(error.isEmpty()?(clear?"缓存已清空。读取保持暂停；返回图库点击“继续读取”即可重新生成。":"缓存位置已应用。旧缓存保留，当前缩略图按需重新生成。"):"操作未完成："+error);
            busy_=false;for(auto *button:{browse_,apply_,clear_,close_})button->setEnabled(true);parent_->setEnabled(true);
        });
        task_.setFuture(QtConcurrent::run([root,clear]{QString error;const bool ok=clear?CacheStore::clear(root,&error):CacheStore::prepare(root,&error);return ok?QString():error;}));
    };
    wait_.start();
}
void CacheSettingsDialog::reject(){if(!busy_)QDialog::reject();}
void CacheSettingsDialog::closeEvent(QCloseEvent *event){if(busy_)event->ignore();else QDialog::closeEvent(event);}
}
