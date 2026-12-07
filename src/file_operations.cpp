#include "file_operations.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QProcess>
#include <QDesktopServices>
#include <QScopeGuard>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <filesystem>
#ifdef Q_OS_WIN
#include <ShlObj.h>
#elif defined(Q_OS_MACOS)
#include <stdio.h>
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

bool publishSharedCopy(const QString &temporary, const QString &destination) {
    // The final name is published in one step and competing clients cannot overwrite it.
#ifdef Q_OS_WIN
    const auto extendedPath = [](const QString &path) {
        const auto native = QDir::toNativeSeparators(path);
        return native.startsWith("\\\\") ? "\\\\?\\UNC\\" + native.mid(2) : "\\\\?\\" + native;
    };
    const auto from = extendedPath(temporary), to = extendedPath(destination);
    return MoveFileExW(reinterpret_cast<LPCWSTR>(from.utf16()), reinterpret_cast<LPCWSTR>(to.utf16()), 0);
#elif defined(Q_OS_MACOS)
    return renamex_np(QFile::encodeName(temporary).constData(), QFile::encodeName(destination).constData(), RENAME_EXCL) == 0;
#else
    std::error_code error;
    std::filesystem::create_hard_link(nativePath(temporary), nativePath(destination), error);
    return !error;
#endif
}

bool occupied(const QString &path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink() || info.isJunction();
}

FileOperationResult copySharedFile(const Entry &entry, const QDir &destination,
                                  const QString &root, QByteArray &buffer, const Cancel &cancel) {
    const auto fail = [&](const QString &code, const QString &error) {
        return FileOperationResult{entry.path, entryDisplayPath(entry), code, error, false};
    };
    const auto canceled = [&] { return cancel && cancel->load(); };
    if (canceled()) return fail("canceled", "操作已取消");
    if (root.isEmpty()) return fail("destination", "公用素材目录不可访问。请检查路径和连接。");
    if (inside(entry.path, root)) return fail("already_shared", "该文件已在公用素材目录中。");

    std::error_code error;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(nativePath(entry.path), error)) ||
        entry.version.isEmpty() || fileVersion(entry.path) != entry.version)
        return fail("changed", "源文件已变化或无法访问，请刷新后重试。");
    const QFileInfo info(displayPathForFile(entry.path));
    const auto extension = info.suffix().toLower();
    if (extension != "hdr" && extension != "exr")
        return fail("format", "公用素材支持 HDR 和 EXR 文件。");
    const auto target = destination.filePath(info.fileName());
    if (occupied(target)) return fail("exists", "公用目录中已有同名文件。");

    QFile input(entry.path);
    if (!input.open(QIODevice::ReadOnly)) return fail("read", "无法读取源文件：" + input.errorString());
    QFile staged(destination.filePath(".hdrshelf-copy-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".part"));
    if (!staged.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return fail("write", "无法写入公用素材目录：" + staged.errorString());
    auto cleanup = qScopeGuard([&staged] { staged.close(); staged.remove(); });
    const auto discard = [&] {
        cleanup.dismiss();
        staged.close();
        if (staged.remove()) return QString{};
        std::error_code statusError;
        const auto status = std::filesystem::symlink_status(nativePath(staged.fileName()), statusError);
        const bool missing = status.type() == std::filesystem::file_type::not_found &&
            (!statusError || statusError == std::errc::no_such_file_or_directory);
        return missing ? QString{} : staged.fileName();
    };
    const auto copyFailed = [&](const QString &code, const QString &message) {
        auto result = fail(code, message);
        result.remainingTemporaryPath = discard();
        return result;
    };
    qint64 remaining = input.size();
    if (remaining < 0) return copyFailed("read", "无法读取源文件大小。");
    while (remaining > 0) {
        if (canceled()) return copyFailed("canceled", "操作已取消");
        const auto n = input.read(buffer.data(), std::min(remaining, qint64(buffer.size())));
        if (n <= 0) return copyFailed("read", "复制时无法完整读取源文件。");
        if (staged.write(buffer.constData(), n) != n)
            return copyFailed("write", "写入公用素材目录失败：" + staged.errorString());
        remaining -= n;
    }
    if (!staged.flush()) return copyFailed("write", "写入公用素材目录失败：" + staged.errorString());
    staged.close();
    if (staged.error() != QFileDevice::NoError)
        return copyFailed("write", "关闭公用素材文件失败：" + staged.errorString());
    if (fileVersion(entry.path) != entry.version)
        return copyFailed("changed", "复制时源文件发生变化，请刷新后重试。");
    if (canceled()) return copyFailed("canceled", "操作已取消");
    if (!publishSharedCopy(staged.fileName(), target)) {
        if (occupied(target)) return copyFailed("exists", "公用目录中已有同名文件。");
        return copyFailed("publish", "无法完成公用素材复制。请检查共享目录的连接和重命名权限。");
    }
    FileOperationResult result{entry.path, entryDisplayPath(entry), "copied", {}, true};
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    result.remainingTemporaryPath = discard();
#else
    cleanup.dismiss();
#endif
    return result;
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
FileOperationResults copyToSharedAssets(const Entries &entries, const QString &directory, const Cancel &cancel) {
    const QDir destination(directory);
    const auto root = !directory.isEmpty() && destination.isAbsolute() && destination.exists()
        ? normalizedPath(directory) : QString();
    QByteArray buffer(4 * 1024 * 1024, Qt::Uninitialized);
    FileOperationResults results;
    results.reserve(entries.size());
    for (const auto &entry : entries)
        results << copySharedFile(entry, destination, root, buffer, cancel);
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
