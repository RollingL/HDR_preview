#include "cache_settings.h"
#include "cache_store.h"
#include "theme.h"
#include <QComboBox>
#include "gallery.h"
#include "ui_icons.h"
#include <QFrame>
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
#include <QMessageBox>
#include <QtConcurrent>
namespace hdr {
CacheSettingsDialog::CacheSettingsDialog(GalleryWindow &gallery):QDialog(&gallery),gallery_(gallery) {
    setWindowTitle("设置");setObjectName("cacheSettingsDialog");resize(700,440);
    auto *layout=new QVBoxLayout(this);layout->setContentsMargins(20,20,20,16);layout->setSpacing(12);
    auto *appearanceTitle=new QLabel("外观",this);appearanceTitle->setProperty("role","heading");layout->addWidget(appearanceTitle);
    auto *appearance=new QHBoxLayout;auto *themeLabel=new QLabel("主题模式",this);appearance->addWidget(themeLabel);
    auto *theme=new QComboBox(this);theme->setObjectName("themeModeCombo");theme->setAccessibleName("主题模式");
    theme->addItem("深色",int(ThemeMode::Dark));theme->addItem("浅色",int(ThemeMode::Light));theme->addItem("随系统",int(ThemeMode::System));
    theme->setCurrentIndex(theme->findData(int(themeMode())));theme->setMinimumWidth(180);themeLabel->setBuddy(theme);appearance->addWidget(theme);appearance->addStretch();layout->addLayout(appearance);
    connect(theme,&QComboBox::currentIndexChanged,this,[theme]{setThemeMode(static_cast<ThemeMode>(theme->currentData().toInt()));});
    auto *appearanceHint=new QLabel("主题立即生效并自动保存。",this);appearanceHint->setProperty("role","secondary");layout->addWidget(appearanceHint);
    auto *title=new QLabel("缓存与存储",this);title->setProperty("role","heading");layout->addWidget(title);

    sharedLocation_ = new QWidget(this);
    auto *sharedLayout = new QVBoxLayout(sharedLocation_);
    sharedLayout->setContentsMargins(0, 0, 0, 0);
    sharedLayout->setSpacing(6);
    auto *sharedRow = new QHBoxLayout;
    auto *sharedLabel = new QLabel("公用素材目录", this);
    auto *sharedPath = new QLineEdit(QDir::toNativeSeparators(gallery_.sharedAssetsDirectory()), this);
    sharedPath->setObjectName("sharedAssetsPathEdit");
#ifdef Q_OS_WIN
    sharedPath->setPlaceholderText("\\\\服务器\\共享文件夹");
#else
    sharedPath->setPlaceholderText("/Volumes/公用素材");
#endif
    sharedLabel->setBuddy(sharedPath);
    auto *browseShared = new QPushButton("浏览…", this);
    browseShared->setAutoDefault(false);
    auto *saveShared = new QPushButton("保存", this);
    saveShared->setObjectName("saveSharedAssetsPathButton");
    saveShared->setAutoDefault(false);
    saveShared->setEnabled(false);
    sharedRow->addWidget(sharedLabel);
    sharedRow->addWidget(sharedPath, 1);
    sharedRow->addWidget(browseShared);
    sharedRow->addWidget(saveShared);
    sharedLayout->addLayout(sharedRow);
    auto *sharedError = new QLabel(this);
    sharedError->setObjectName("sharedAssetsPathError");
    sharedError->setWordWrap(true);
    sharedError->hide();
    sharedLayout->addWidget(sharedError);
    layout->addWidget(sharedLocation_);
    connect(browseShared, &QPushButton::clicked, this, [this, sharedPath] {
        const auto directory = QFileDialog::getExistingDirectory(this, "选择公用素材目录", sharedPath->text());
        if (!directory.isEmpty()) sharedPath->setText(QDir::toNativeSeparators(directory));
    });
    connect(sharedPath, &QLineEdit::textChanged, this, [this, sharedError, saveShared](const QString &text) {
        sharedError->hide();
        saveShared->setEnabled(QDir::fromNativeSeparators(text.trimmed()) != gallery_.sharedAssetsDirectory());
    });
    connect(sharedPath, &QLineEdit::returnPressed, saveShared, &QPushButton::click);
    connect(saveShared, &QPushButton::clicked, this, [this, sharedPath, sharedError, saveShared] {
        const auto error = gallery_.setSharedAssetsDirectory(sharedPath->text());
        if (!error.isEmpty()) {
            sharedError->setText(error);
            sharedError->show();
            return;
        }
        sharedPath->setText(QDir::toNativeSeparators(gallery_.sharedAssetsDirectory()));
        saveShared->setEnabled(false);
    });

    auto *location=new QFrame(this);location->setProperty("role","panel");
    auto *locationLayout=new QVBoxLayout(location);locationLayout->setContentsMargins(12,12,12,12);locationLayout->setSpacing(10);
    current_=new QLabel(this);current_->setWordWrap(true);current_->setTextInteractionFlags(Qt::TextSelectableByMouse);current_->setTextFormat(Qt::PlainText);
    current_->setText("当前缓存目录：\n"+QFileInfo(gallery_.cacheDirectory()).absolutePath());locationLayout->addWidget(current_);
    auto *row=new QHBoxLayout;row->setSpacing(8);parent_=new QLineEdit(QFileInfo(QFileInfo(gallery_.cacheDirectory()).absolutePath()).absolutePath(),this);parent_->setObjectName("cacheParentEdit");parent_->setAccessibleName("缓存存放位置");row->addWidget(parent_,1);
    browse_=new QPushButton("选择位置…",this);browse_->setIcon(ui::icon(u"folder-open"));row->addWidget(browse_);locationLayout->addLayout(row);layout->addWidget(location);
    auto *hint=new QLabel("程序会在所选位置建立 HDRShelf-cache-v1 专用子目录，保存缩略图和原图解码临时数据。\n切换后按需重新生成缩略图，旧缓存保留。图库索引、收藏和最近预览仍保存在应用数据目录。",this);hint->setWordWrap(true);hint->setProperty("role","secondary");layout->addWidget(hint);
    status_=new QLabel("清空缓存会暂停读取；完成后保留暂停状态，点击图库“继续读取”再生成。不会删除源素材。",this);status_->setWordWrap(true);layout->addWidget(status_);layout->addStretch();
    auto *buttons=new QHBoxLayout;buttons->setSpacing(8);
    clear_=new QPushButton("清空当前缓存",this);clear_->setObjectName("clearCacheButton");clear_->setIcon(ui::icon(u"trash-2"));buttons->addWidget(clear_);buttons->addStretch();
    reset_=new QPushButton("完全重置软件",this);reset_->setObjectName("resetApplicationButton");reset_->setProperty("role","danger");buttons->addWidget(reset_);
    close_=new QPushButton("关闭",this);buttons->addWidget(close_);
    apply_=new QPushButton("应用位置",this);apply_->setObjectName("applyCacheButton");apply_->setProperty("role","primary");apply_->setIcon(ui::icon(u"check"));buttons->addWidget(apply_);layout->addLayout(buttons);
    connect(browse_,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getExistingDirectory(this,"选择缓存存放位置",parent_->text());if(!path.isEmpty())parent_->setText(path);});
    connect(apply_,&QPushButton::clicked,this,[this]{if(parent_->text().trimmed().isEmpty()){status_->setText("请选择缓存存放位置。");return;}run(QDir(parent_->text().trimmed()).absoluteFilePath("HDRShelf-cache-v1"),false);});
    connect(clear_,&QPushButton::clicked,this,[this]{run(QFileInfo(gallery_.cacheDirectory()).absolutePath(),true);});
    connect(reset_,&QPushButton::clicked,this,&CacheSettingsDialog::resetApplication);
    connect(close_,&QPushButton::clicked,this,&QDialog::reject);
    wait_.setInterval(25);connect(&wait_,&QTimer::timeout,this,[this]{if(resetting_?gallery_.resetReady():gallery_.readsIdle()){wait_.stop();auto action=std::move(pending_);action();}});
}
void CacheSettingsDialog::resetApplication() {
    if(busy_||gallery_.fileOperationsBusy())return;
    QMessageBox confirm(QMessageBox::Warning,"完全重置软件",
        "将清除所有库目录、排除规则、索引、收藏、最近预览、设置和诊断日志，以及默认、当前和已记录位置的缓存。\n\n不会删除源素材。历史版本未记录的旧缓存位置无法自动查找。\n\n重置后软件退出，下次启动为初始状态。此操作不能撤销。",QMessageBox::NoButton,this);
    confirm.setObjectName("resetApplicationConfirmation");
    auto *yes=confirm.addButton("完全重置",QMessageBox::DestructiveRole);auto *cancel=confirm.addButton("取消",QMessageBox::RejectRole);confirm.setDefaultButton(cancel);confirm.setEscapeButton(cancel);
    confirm.exec();if(confirm.clickedButton()!=yes)return;
    resetting_=busy_=true;gallery_.setFileOperationsBusy(true);
    for(auto *button:{browse_,apply_,clear_,close_,reset_})button->setEnabled(false);parent_->setEnabled(false);sharedLocation_->setEnabled(false);
    status_->setText("正在停止扫描和读取。工作进程退出后将清理应用数据…");
    pending_=[this]{busy_=false;QDialog::accept();emit gallery_.resetRequested();};wait_.start();
}
void CacheSettingsDialog::run(const QString &root,bool clear) {
    if(busy_)return;busy_=true;wasPaused_=gallery_.readingPaused();gallery_.setReadingPaused(true);
    for(auto *button:{browse_,apply_,clear_,close_,reset_})button->setEnabled(false);parent_->setEnabled(false);sharedLocation_->setEnabled(false);status_->setText("正在停止读取并等待工作进程退出…");
    pending_=[this,root,clear]{
        status_->setText(clear?"正在清理程序缓存…":"正在检查缓存位置…");
        disconnect(&task_,nullptr,this,nullptr);
        connect(&task_,&QFutureWatcher<QString>::finished,this,[this,root,clear]{
            const auto error=task_.result();
            if(error.isEmpty()&&!clear){
                QSettings settings;auto roots=settings.value("cache/knownRoots").toStringList();roots<<QFileInfo(gallery_.cacheDirectory()).absolutePath()<<root;roots.removeDuplicates();settings.setValue("cache/knownRoots",roots);
                gallery_.setCacheDirectory(CacheStore::thumbnails(root));settings.setValue("cache/parent",QFileInfo(root).absolutePath());
            }
            gallery_.resetThumbnailScheduling();
            gallery_.setReadingPaused(clear?true:wasPaused_);
            current_->setText("当前缓存目录：\n"+QFileInfo(gallery_.cacheDirectory()).absolutePath());
            status_->setText(error.isEmpty()?(clear?"缓存已清空。读取保持暂停；返回图库点击“继续读取”即可重新生成。":"缓存位置已应用。旧缓存保留，当前缩略图按需重新生成。"):"操作未完成："+error);
            busy_=false;for(auto *button:{browse_,apply_,clear_,close_,reset_})button->setEnabled(true);parent_->setEnabled(true);sharedLocation_->setEnabled(true);
        });
        task_.setFuture(QtConcurrent::run([root,clear]{QString error;const bool ok=clear?CacheStore::clear(root,&error):CacheStore::prepare(root,&error);return ok?QString():error;}));
    };
    wait_.start();
}
void CacheSettingsDialog::reject(){if(!busy_)QDialog::reject();}
void CacheSettingsDialog::closeEvent(QCloseEvent *event){if(busy_)event->ignore();else QDialog::closeEvent(event);}
}
