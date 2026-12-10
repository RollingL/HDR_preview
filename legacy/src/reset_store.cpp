#include "reset_store.h"
#include "cache_store.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
namespace hdr {
namespace {
bool fail(QString *error,const QString &message){if(error)*error=message;return false;}
bool link(const QFileInfo &info){return info.isSymLink()||info.isJunction();}
bool inspect(const QString &path,bool directory,QString *error){
    const QFileInfo info(path);
    if(link(info)||(info.exists()&&(directory?!info.isDir():!info.isFile())))return fail(error,"重置目标不是安全的普通"+QString(directory?"目录：":"文件：")+path);
    if(info.exists()&&directory&&!info.isReadable())return fail(error,"重置目录无法读取："+path);
    return true;
}
const QRegularExpression png(QStringLiteral("\\A[0-9a-fA-F]{64}\\.png\\z"));
const QRegularExpression job(QStringLiteral("\\Ajob-[A-Za-z0-9]{6}\\z"));
const QRegularExpression backup(QStringLiteral("\\Acatalog-before-v2-[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\\.sqlite\\z"));
QFileInfoList children(const QString &directory){return QDir(directory).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);}
bool inspectJob(const QString &path,QString *error){
    const QFileInfo info(path);
    if(link(info)||(!info.isDir()&&!info.isFile()))return fail(error,"临时任务含链接或特殊文件，未清理："+path);
    if(info.isDir()){if(!inspect(path,true,error))return false;for(const auto &child:children(path))if(!inspectJob(child.filePath(),error))return false;}
    return true;
}
bool inspectCache(const QString &root,bool *exists,QString *error){
    *exists=false;
    const QFileInfo info(root);
    if(root.isEmpty()||!QDir::isAbsolutePath(root)||QDir::cleanPath(root)!=root||info.fileName()!="HDRShelf-cache-v1")return fail(error,"缓存路径不是专用缓存目录："+root);
    if(!inspect(root,true,error))return false;
    if(!info.exists()){
        const QFileInfo parent(info.absolutePath());
        if(link(parent)||!parent.isDir()||!parent.isReadable())return fail(error,"缓存父目录离线、不可读或不安全："+parent.filePath());
        return true;
    }
    *exists=true;
    for(const auto &name:{QString("thumbnails"),QString("work"),QString(".hdrshelf-cache")})if(!inspect(root+"/"+name,name!=".hdrshelf-cache",error))return false;
    QFile marker(root+"/.hdrshelf-cache");
    if(!marker.open(QIODevice::ReadOnly)||marker.size()!=QByteArray("HDRShelf cache version 1\n").size()||marker.readAll()!=QByteArray("HDRShelf cache version 1\n"))return fail(error,"缓存目录缺少有效标识，未清理："+root);
    for(const auto &file:children(CacheStore::thumbnails(root)))if(png.match(file.fileName()).hasMatch()&&!inspect(file.filePath(),false,error))return false;
    for(const auto &file:children(CacheStore::work(root)))if(job.match(file.fileName()).hasMatch()&&!inspectJob(file.filePath(),error))return false;
    return true;
}
}
bool ResetStore::clear(const QString &dataDirectory,const QStringList &cacheRoots,QString *error){
    if(error)error->clear();
    const QFileInfo data(dataDirectory);
    if(dataDirectory.isEmpty()||!QDir::isAbsolutePath(dataDirectory)||QDir::cleanPath(dataDirectory)!=dataDirectory||QDir(dataDirectory).isRoot()||dataDirectory==QDir::homePath())return fail(error,"应用数据目录不安全，未重置。");
    if(!inspect(dataDirectory,true,error))return false;
    if(!data.isDir())return fail(error,"应用数据目录离线或不存在："+dataDirectory);
    const QString logs=dataDirectory+"/logs",legacy=dataDirectory+"/thumbnails";
    if(!inspect(logs,true,error)||!inspect(legacy,true,error))return false;
    QStringList files;
    for(const auto *name:{"catalog.sqlite","catalog.sqlite-wal","catalog.sqlite-shm","catalog.sqlite-journal","favorites.json","recent-previews.json","logs/session.log","logs/session.log.1"})files<<dataDirectory+"/"+name;
    for(const auto &file:children(dataDirectory))if(backup.match(file.fileName()).hasMatch())files<<file.filePath();
    for(const auto &file:children(legacy))if(png.match(file.fileName()).hasMatch())files<<file.filePath();
    for(const auto &file:files)if(!inspect(file,false,error))return false;
    QStringList roots=cacheRoots;roots<<dataDirectory+"/HDRShelf-cache-v1";roots.removeDuplicates();QStringList present;
    for(const auto &root:roots){bool exists=false;if(!inspectCache(root,&exists,error))return false;if(exists)present<<root;}
    // Validate every known target before the first removal. Do not recursively
    // delete the application data directory, migrate unknown legacy files, or touch locks.
    for(const auto &root:present){QString reason;if(!CacheStore::clear(root,&reason))return fail(error,"重置未完成；可能已有部分缓存清除。"+reason);}
    for(const auto &file:files){if(!inspect(file,false,error))return fail(error,"重置未完成；删除前目标发生变化："+file);const QFileInfo current(file);if(current.exists()&&!QFile::remove(file))return fail(error,"重置未完成；部分数据可能已清除，无法删除："+file);}
    return true;
}
}
