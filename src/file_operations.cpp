#include "file_operations.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QProcess>
#include <QDesktopServices>
#include <QSet>
#include <filesystem>
namespace hdr {
namespace {
std::filesystem::path nativePath(const QString &path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::path(QFile::encodeName(path).constData());
#endif
}
bool confirmedMissing(const QString &path) {
    const auto file=nativePath(path);
    std::error_code error;
    const auto status=std::filesystem::symlink_status(file,error);
    if(status.type()!=std::filesystem::file_type::not_found
       ||(error&&error!=std::errc::no_such_file_or_directory))return false;

    // A missing/offline or unreadable parent must retain the catalog entry.
    // symlink_status also prevents treating an existing dangling link as absent.
    std::filesystem::directory_iterator parent(file.parent_path(),error);
    if(error)return false;
    const auto rechecked=std::filesystem::symlink_status(file,error);
    return rechecked.type()==std::filesystem::file_type::not_found
        &&(!error||error==std::errc::no_such_file_or_directory);
}
}
FileOperationResults trashFiles(const Entries &entries,const Cancel &cancel,const TrashFunction &trash) {
    FileOperationResults results;QSet<QString> visited;
    for(const auto &e:entries) {
        if(visited.contains(e.path))continue;visited.insert(e.path);
        FileOperationResult r{e.path,entryDisplayPath(e),{}, {},false};
        if(cancel&&cancel->load()){r.code="canceled";r.error="操作已取消";}
        else if(confirmedMissing(e.path)){
            if(cancel&&cancel->load()){r.code="canceled";r.error="操作已取消";}
            else {r.code="missing";r.success=true;}
        }
        else if(e.version.isEmpty()||fileVersion(e.path)!=e.version){r.code="changed";r.error="文件已变化、丢失或无法访问，请刷新后重试";}
        else if(!QFileInfo(e.path).isFile()){r.code="not_file";r.error="目标不是普通文件";}
        else {
            QString error;
            if(trash)r.success=trash(e.path,&error);
            else {QFile file(e.path);r.success=file.moveToTrash();if(!r.success)error=file.errorString();}
            r.code=r.success?"trashed":"trash_failed";
            if(!r.success)r.error=error.isEmpty()?QString("无法移入回收站，源文件保留"):error;
        }
        results<<r;
    }
    return results;
}
QList<QUrl> fileUrls(const Entries &entries) {QList<QUrl> out;QSet<QString> seen;for(const auto &e:entries)if(!seen.contains(e.path)){seen.insert(e.path);out<<QUrl::fromLocalFile(entryDisplayPath(e));}return out;}
QString filePathsText(const Entries &entries) {QStringList out;for(const auto &url:fileUrls(entries))out<<QDir::toNativeSeparators(url.toLocalFile());return out.join('\n');}
bool revealFile(const QString &path) {
#ifdef Q_OS_WIN
    return QProcess::startDetached("explorer.exe",{QString("/select,%1").arg(QDir::toNativeSeparators(path))});
#elif defined(Q_OS_MACOS)
    return QProcess::startDetached("/usr/bin/open",{"-R",path});
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}
}
