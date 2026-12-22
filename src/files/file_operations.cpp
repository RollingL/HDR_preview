#include "file_operations.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimeZone>
#include <QUuid>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace hdr {

namespace {
constexpr qint64 ChunkBytes = 8LL * 1024 * 1024;
}

bool isPlainFile(const QString &path)
{
    const QFileInfo info(path);
    return info.isFile() && !info.isSymLink() && !info.isJunction();
}

Presence presenceOf(const QString &path, const QString &root)
{
    if (QFileInfo::exists(path))
        return Presence::There;
    if (root.isEmpty())
        return Presence::OutOfReach;
    // Look into the closest folder around it that is still there, at most the
    // library folder: when that cannot be listed, nothing is known.
    QString folder = QFileInfo(path).path();
    while (folder.size() > root.size() && !QFileInfo(folder).isDir())
        folder = QFileInfo(folder).path();
    std::error_code problem;
    const std::filesystem::directory_iterator look(std::filesystem::path(folder.toStdU16String()), problem);
    return problem ? Presence::OutOfReach : Presence::Gone;
}

bool moveToTrash(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.exists()) {
        *error = "文件不存在";
        return false;
    }
    // Checked here as well as by the callers: this is the last step before the disk changes.
    if (!isPlainFile(path)) {
        *error = "这里现在不是一个普通文件（可能是文件夹或链接），没有移动";
        return false;
    }
    if (!file.moveToTrash()) {
        *error = file.errorString().isEmpty() ? QStringLiteral("无法移到回收站") : file.errorString();
        return false;
    }
    return true;
}

bool revealInFileManager(const QString &path)
{
#if defined(Q_OS_WIN)
    // explorer.exe parses its own command line: the path must stay one quoted argument.
    QProcess process;
    process.setProgram("explorer.exe");
    process.setNativeArguments("/select,\"" + QDir::toNativeSeparators(path) + "\"");
    return process.startDetached();
#elif defined(Q_OS_MACOS)
    return QProcess::startDetached("open", {"-R", path});
#else
    return QProcess::startDetached("xdg-open", {QFileInfo(path).absolutePath()});
#endif
}

bool filesIdentical(const QString &a, const QString &b, const std::atomic_bool &cancelled)
{
    QFile first(a), second(b);
    if (!first.open(QIODevice::ReadOnly) || !second.open(QIODevice::ReadOnly))
        return false;
    if (first.size() != second.size())
        return false;
    QByteArray left(ChunkBytes, Qt::Uninitialized), right(ChunkBytes, Qt::Uninitialized);
    while (true) {
        if (cancelled.load(std::memory_order_relaxed))
            return false;
        const qint64 readLeft = first.read(left.data(), ChunkBytes);
        const qint64 readRight = second.read(right.data(), ChunkBytes);
        if (readLeft < 0 || readLeft != readRight)
            return false;
        if (readLeft == 0)
            return true;
        if (std::memcmp(left.constData(), right.constData(), size_t(readLeft)) != 0)
            return false;
    }
}

SameFile sameFile(const QString &a, const QString &b)
{
    // Compares what the system says the files are (volume and file number),
    // not how their paths are spelled.
    std::error_code error;
    const bool same = std::filesystem::equivalent(std::filesystem::path(a.toStdU16String()),
                                                  std::filesystem::path(b.toStdU16String()), error);
    if (error)
        return SameFile::Unknown;
    return same ? SameFile::Yes : SameFile::No;
}

SameFile insideByIdentity(const QString &path, const QString &folder, const QString &stopAt)
{
    // A folder that is not there (share offline) cannot be compared with.
    if (!QFileInfo(folder).isDir())
        return SameFile::No;
    bool unknown = false;
    QString directory = QFileInfo(path).path();
    while (!directory.isEmpty()) {
        const SameFile same = sameFile(directory, folder);
        if (same == SameFile::Yes)
            return SameFile::Yes;
        unknown = unknown || same == SameFile::Unknown;
        const qsizetype slash = directory.lastIndexOf('/');
        if (slash <= 0 || directory.compare(stopAt, Qt::CaseInsensitive) == 0 || directory.size() <= stopAt.size())
            break;
        directory.truncate(slash);
    }
    return unknown ? SameFile::Unknown : SameFile::No;
}

CopyResult copyInto(const QString &source, const QString &directory, const std::atomic_bool &cancelled,
                    const std::function<void(qint64)> &progress)
{
    CopyResult result;
    const QFileInfo sourceInfo(source);
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        result.error = "无法读取：" + input.errorString();
        return result;
    }
    if (!QDir().mkpath(directory)) {
        result.error = "无法创建目标文件夹";
        return result;
    }

    // Find a free name, or an identical file that is already there.
    const QDir target(directory);
    QString name = sourceInfo.fileName();
    for (int number = 2; QFileInfo::exists(target.filePath(name)); ++number) {
        if (filesIdentical(source, target.filePath(name), cancelled)) {
            result.outcome = CopyOutcome::AlreadyThere;
            result.target = target.filePath(name);
            return result;
        }
        if (cancelled.load()) {
            result.outcome = CopyOutcome::Cancelled;
            return result;
        }
        name = QString("%1 (%2).%3").arg(sourceInfo.completeBaseName()).arg(number).arg(sourceInfo.suffix());
    }
    result.target = target.filePath(name);

    // A name of its own: one left behind by a crash must not be in the way for
    // ever, and a colleague may be copying the same file at this moment.
    const QString partial = result.target + '.' + QUuid::createUuid().toString(QUuid::Id128).left(8) + ".part";
    QFile output(partial);
    if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        result.error = "无法写入目标文件夹：" + output.errorString();
        return result;
    }
    QByteArray chunk(ChunkBytes, Qt::Uninitialized);
    qint64 written = 0;
    bool ok = true;
    while (ok) {
        if (cancelled.load(std::memory_order_relaxed)) {
            result.outcome = CopyOutcome::Cancelled;
            ok = false;
            break;
        }
        const qint64 count = input.read(chunk.data(), ChunkBytes);
        if (count == 0)
            break;
        ok = count > 0 && output.write(chunk.constData(), count) == count;
        written += count;
        if (ok && progress)
            progress(written);
    }
    ok = ok && output.flush() && written == sourceInfo.size();
    if (ok) // Not every drive can; the copy is good all the same.
        output.setFileTime(sourceInfo.lastModified(QTimeZone::UTC), QFileDevice::FileModificationTime);
    output.close();
    // Another program may have created the final name meanwhile: rename refuses to replace it.
    if (ok && !QFile::rename(partial, result.target))
        ok = false;
    if (!ok) {
        QFile::remove(partial);
        if (result.outcome != CopyOutcome::Cancelled)
            result.error = output.errorString().isEmpty() ? QStringLiteral("复制失败") : "复制失败：" + output.errorString();
        return result;
    }
    result.outcome = CopyOutcome::Copied;
    return result;
}

} // namespace hdr
