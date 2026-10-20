#include "file_operations.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QProcess>
#include <QDesktopServices>
#include <QSet>
#include <filesystem>
#ifdef Q_OS_WIN
#include <ShlObj.h>
#endif
namespace hdr {
namespace {
std::filesystem::path nativePath(const QString &path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::path(QFile::encodeName(path).constData());
#endif
}
bool unavailableForDeletion(const QString &path) {
    std::error_code error;
    const auto status=std::filesystem::symlink_status(nativePath(path),error);
    // The user explicitly authorizes removing application records even when the
    // source or its parent cannot be reached. This never deletes the source.
    if(error||status.type()==std::filesystem::file_type::not_found)return true;
    // Keep the existing handling of links and non-files: never open a device or
    // FIFO merely to probe access, and do not mistake a dangling link for absence.
    if(status.type()!=std::filesystem::file_type::regular)return false;
    QFile file(path);
    return !file.open(QIODevice::ReadOnly);
}
}
FileOperationResults trashFiles(const Entries &entries,const Cancel &cancel,const TrashFunction &trash) {
    FileOperationResults results;QSet<QString> visited;
    for(const auto &e:entries) {
        if(visited.contains(e.path))continue;visited.insert(e.path);
        FileOperationResult r{e.path,entryDisplayPath(e),{}, {},false};
        if(cancel&&cancel->load()){r.code="canceled";r.error="操作已取消";}
        else if(unavailableForDeletion(e.path)){
            if(cancel&&cancel->load()){r.code="canceled";r.error="操作已取消";}
            else {r.code="unavailable";r.success=true;}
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
    if(path.isEmpty())return false;
#ifdef Q_OS_WIN
    const HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(initialized)&&initialized!=RPC_E_CHANGED_MODE)return false;
    const auto native=QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    PIDLIST_ABSOLUTE item=nullptr;
    HRESULT result=SHParseDisplayName(reinterpret_cast<LPCWSTR>(native.utf16()),nullptr,&item,0,nullptr);
    if(SUCCEEDED(result))result=SHOpenFolderAndSelectItems(item,0,nullptr,0);
    CoTaskMemFree(item);
    if(SUCCEEDED(initialized))CoUninitialize();
    return SUCCEEDED(result);
#elif defined(Q_OS_MACOS)
    return QProcess::startDetached("/usr/bin/open",{"-R",path});
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}
}
