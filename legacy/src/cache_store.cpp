#include "cache_store.h"
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>

namespace hdr {
namespace {
const QString folderName=QStringLiteral("HDRShelf-cache-v1");
const QString markerName=QStringLiteral(".hdrshelf-cache");
const QByteArray markerContents="HDRShelf cache version 1\n";
const QString thumbnailMetadataKey=QStringLiteral("HDRShelf-metadata-v1");
bool fail(QString *error,const QString &message) { if(error)*error=message;return false; }
bool isCacheLink(const QFileInfo &info) { return info.isSymLink() || info.isJunction(); }
bool validateRoot(const QString &root,QString *error) {
    const QFileInfo info(root);
    if(root.isEmpty() || !QDir::isAbsolutePath(root) || QDir::cleanPath(root)!=root || info.fileName()!=folderName)
        return fail(error,QStringLiteral("缓存必须位于专用 HDRShelf-cache-v1 子目录。"));
    if(isCacheLink(info) || (info.exists()&&!info.isDir()))
        return fail(error,QStringLiteral("缓存目录不能是链接或普通文件：%1").arg(root));
    for(const auto &name: {QStringLiteral("thumbnails"),QStringLiteral("work"),markerName}) {
        QFileInfo child(root+"/"+name);
        if(isCacheLink(child) || (child.exists() && (name==markerName ? !child.isFile() : !child.isDir())))
            return fail(error,QStringLiteral("缓存结构不安全：%1").arg(child.filePath()));
    }
    return true;
}
bool hasMarker(const QString &root) {
    QFile file(root+"/"+markerName);
    return file.open(QIODevice::ReadOnly) && file.size()==markerContents.size() && file.readAll()==markerContents;
}
// Never traverse links, including links embedded in an interrupted job.
bool removeJob(const QString &path,QString *error) {
    QFileInfo info(path);
    // QFile::remove is not a portable way to unlink a Windows junction.
    // Reject it in place, before enumerating anything in its target.
    if(info.isJunction())return fail(error,QStringLiteral("临时目录包含目录联接，未遍历：%1").arg(path));
    if(info.isSymLink() || !info.isDir()) {
        if(!QFile::remove(path))return fail(error,QStringLiteral("无法清理临时文件：%1").arg(path));
        return true;
    }
    QDir dir(path);
    const auto children=dir.entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    for(const auto &child:children)if(!removeJob(child.filePath(),error))return false;
    if(!QDir().rmdir(path))return fail(error,QStringLiteral("无法清理临时目录：%1").arg(path));
    return true;
}
bool removeAbandonedJobs(const QString &root,QString *error) {
    const QRegularExpression job(QStringLiteral("\\Ajob-[A-Za-z0-9]{6}\\z"));
    const auto jobs=QDir(CacheStore::work(root)).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
    for(const auto &directory:jobs) {
        // NoSymLinks does not exclude Windows junctions; maintenance must skip both without entering them.
        if(!job.match(directory.fileName()).hasMatch()||isCacheLink(directory))continue;
        const auto path=directory.filePath();const QFileInfo request(path+"/request.json");
        if(isCacheLink(request)||!request.isFile()||request.size()>1024*1024)continue;
        QFile file(request.filePath());if(!file.open(QIODevice::ReadOnly))continue;
        const auto managed=QJsonDocument::fromJson(file.read(1024*1024+1)).object().value("managedJob").toBool();file.close();
        // shortcut: legacy jobs have no ownership protocol; leave them for explicit cache clearing.
        if(!managed)continue;
        for(const auto &suffix:{QString(".owner.lock"),QString(".worker.lock")}) {
            const QFileInfo lock(path+suffix);
            if(isCacheLink(lock)||(lock.exists()&&!lock.isFile()))return fail(error,QStringLiteral("临时任务锁不安全：%1").arg(lock.filePath()));
        }
        // Locks stay outside the directory so Windows can remove it while both owners are excluded.
        QLockFile owner(path+".owner.lock"),worker(path+".worker.lock");
        owner.setStaleLockTime(0);worker.setStaleLockTime(0);
        if(!owner.tryLock(0)||!worker.tryLock(0))continue;
        if(!removeJob(path,error))return false;
    }
    return true;
}
}
QString CacheStore::rootFor(const QString &dataDirectory) {
    QString parent=QSettings().value(QStringLiteral("cache/parent"),dataDirectory).toString();
    if(parent.trimmed().isEmpty())parent=dataDirectory;
    return QDir::cleanPath(QDir(parent).absoluteFilePath(folderName));
}
QString CacheStore::thumbnails(const QString &root) {return root+"/thumbnails";}
QString CacheStore::work(const QString &root) {return root+"/work";}
bool CacheStore::prepare(const QString &root,QString *error) {
    if(error)error->clear();
    if(!validateRoot(root,error))return false;
    const auto contents=QDir(root).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    if(QFileInfo::exists(root) && !contents.isEmpty() && !hasMarker(root))
        return fail(error,QStringLiteral("此目录包含非 HDRShelf 缓存内容，未修改：%1").arg(root));
    if(!QDir().mkpath(root))return fail(error,QStringLiteral("无法创建缓存目录：%1").arg(root));
    if(!hasMarker(root)) {
        QSaveFile marker(root+"/"+markerName);
        if(!marker.open(QIODevice::WriteOnly)||marker.write(markerContents)!=markerContents.size()||!marker.commit())
            return fail(error,QStringLiteral("无法写入缓存目录标识：%1").arg(root));
    }
    for(const auto &directory:{thumbnails(root),work(root)}) {
        if(!QDir().mkpath(directory))return fail(error,QStringLiteral("无法创建缓存子目录：%1").arg(directory));
        QTemporaryFile probe(directory+"/.write-test-XXXXXX");
        if(!probe.open()||probe.write("test")!=4||!probe.flush())
            return fail(error,QStringLiteral("缓存目录不可写：%1").arg(directory));
    }
    return true;
}
bool CacheStore::migrateLegacy(const QString &dataDirectory,const QString &root,QString *error) {
    if(error)error->clear();
    const auto defaultRoot=QDir::cleanPath(QDir(dataDirectory).absoluteFilePath(folderName));
    // A custom destination may be on another volume; leave legacy data in place.
    if(root!=defaultRoot)return true;
    if(!validateRoot(root,error))return false;
    if(!hasMarker(root))return fail(error,QStringLiteral("没有有效的 HDRShelf 缓存标识，拒绝迁移。"));
    const auto oldPath=QDir(dataDirectory).absoluteFilePath("thumbnails");
    const QFileInfo oldInfo(oldPath);
    if(isCacheLink(oldInfo) || (oldInfo.exists()&&!oldInfo.isDir()))
        return fail(error,QStringLiteral("旧缓存目录不能是链接或普通文件：%1").arg(oldPath));
    if(!oldInfo.exists())return true;
    const auto destination=thumbnails(root);
    const auto contents=QDir(destination).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    if(!contents.isEmpty())return true;
    if(QFileInfo::exists(destination)&&!QDir().rmdir(destination))
        return fail(error,QStringLiteral("无法准备旧缓存迁移目标：%1").arg(destination));
    // QDir rename keeps this same-volume move atomic and avoids copying large caches.
    if(QDir().rename(oldPath,destination))return true;
    QDir().mkpath(destination);
    return fail(error,QStringLiteral("无法迁移旧缓存；原缓存仍保留：%1").arg(oldPath));
}
bool CacheStore::trim(const QString &root,qint64 limit,QString *error) {
    if(error)error->clear();
    if(limit<0)return fail(error,QStringLiteral("缓存容量不能为负数。"));
    if(!validateRoot(root,error))return false;
    if(!hasMarker(root))return fail(error,QStringLiteral("没有有效的 HDRShelf 缓存标识，拒绝清理：%1").arg(root));
    if(!removeAbandonedJobs(root,error))return false;
    const QRegularExpression png(QStringLiteral("^[0-9a-fA-F]{64}\\.png$"));
    QList<QFileInfo> owned; qint64 total=0;
    const auto files=QDir(thumbnails(root)).entryInfoList({"*.png"},QDir::Files|QDir::NoSymLinks,QDir::Time|QDir::Reversed);
    for(const auto &file:files)if(!isCacheLink(file)&&png.match(file.fileName()).hasMatch()){owned.append(file);total+=file.size();}
    for(const auto &file:owned) {
        if(total<=limit)break;
        // Another writer may have replaced a thumbnail while enumeration ran.
        const QFileInfo current(file.filePath());
        if(!current.exists()){total-=file.size();continue;}
        if(isCacheLink(current)||!current.isFile()||current.size()!=file.size()||current.lastModified()!=file.lastModified())continue;
        if(!QFile::remove(file.filePath()))return fail(error,QStringLiteral("无法删除缩略图：%1").arg(file.filePath()));
        total-=file.size();
    }
    return true;
}
bool CacheStore::removeThumbnail(const QString &root,const QString &key,QString *error) {
    if(error)error->clear();
    const QRegularExpression hash(QStringLiteral("\\A[0-9a-fA-F]{64}\\z"));
    if(!hash.match(key).hasMatch())return fail(error,QStringLiteral("缩略图缓存键无效。"));
    if(!validateRoot(root,error))return false;
    if(!hasMarker(root))return fail(error,QStringLiteral("没有有效的 HDRShelf 缓存标识，拒绝删除缩略图：%1").arg(root));
    const auto path=thumbnails(root)+"/"+key+".png";
    const QFileInfo file(path);
    if(file.isJunction())return fail(error,QStringLiteral("缩略图是目录联接，未修改：%1").arg(path));
    // A dangling symbolic link still needs unlinking; QFile::remove does not
    // remove its target. Missing regular files require no further work.
    if(!file.isSymLink()&&!file.exists())return true;
    if(!file.isSymLink()&&!file.isFile())return fail(error,QStringLiteral("缩略图不是普通文件，未修改：%1").arg(path));
    if(!QFile::remove(path))return fail(error,QStringLiteral("无法删除缩略图：%1").arg(path));
    return true;
}
bool CacheStore::clear(const QString &root,QString *error) {
    if(error)error->clear();
    if(!validateRoot(root,error))return false;
    if(!hasMarker(root))return fail(error,QStringLiteral("没有有效的 HDRShelf 缓存标识，拒绝清理：%1").arg(root));
    const QRegularExpression png(QStringLiteral("^[0-9a-fA-F]{64}\\.png$"));
    const QRegularExpression job(QStringLiteral("^job-[A-Za-z0-9]{6}$"));
    const auto files=QDir(thumbnails(root)).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    for(const auto &file:files) {
        if(png.match(file.fileName()).hasMatch() && QFileInfo(file.filePath()).isJunction())
            return fail(error,QStringLiteral("缩略图包含目录联接，未遍历：%1").arg(file.filePath()));
        if(png.match(file.fileName()).hasMatch() && (file.isFile()||file.isSymLink())) {
            if(!QFile::remove(file.filePath()))return fail(error,QStringLiteral("无法删除缩略图：%1").arg(file.filePath()));
        }
    }
    const auto jobs=QDir(work(root)).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    for(const auto &file:jobs)if(job.match(file.fileName()).hasMatch() && !removeJob(file.filePath(),error))return false;
    return true;
}

bool readCachedThumbnailMetadata(const QString &directory,Entry &entry) {
    if(directory.isEmpty()||entry.version.isEmpty())return false;
    const QFileInfo file(QDir(directory).filePath(cacheKey(entry.path,entry.version)+".png"));
    if(isCacheLink(file)||!file.isFile())return false;
    QImageReader reader(file.filePath(),"png");
    const auto size=reader.size();
    if(!size.isValid()||size.width()>384||size.height()>384)return false;
    const auto metadata=QJsonDocument::fromJson(reader.text(thumbnailMetadataKey).toUtf8()).object();
    const int width=metadata["width"].toInt(),height=metadata["height"].toInt(),channels=metadata["channels"].toInt();
    const auto color=metadata["color"].toString();
    if(width<=0||height<=0||width>131072||height>131072||qint64(width)*height>1073741824LL||channels<1||channels>4||color.isEmpty())return false;
    entry.width=width;entry.height=height;entry.channels=channels;entry.color=color;entry.status="ready";entry.error.clear();
    return true;
}

bool writeCachedThumbnail(const QString &path,QImage image,const QJsonObject &metadata,QString *error) {
    if(image.isNull())return fail(error,"无法生成缩略图像素");
    image.setText(thumbnailMetadataKey,QString::fromUtf8(QJsonDocument(metadata).toJson(QJsonDocument::Compact)));
    QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly)||!image.save(&out,"PNG")||!out.commit())return fail(error,out.errorString());
    return true;
}
}
