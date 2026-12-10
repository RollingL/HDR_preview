#include "duplicates.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <limits>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <sys/stat.h>
#endif
namespace hdr {
namespace {
constexpr qint64 Chunk = 1024 * 1024;
bool stopped(const Cancel &c) { return c && c->load(); }
quint64 linkCount(const QString &path) {
#ifdef Q_OS_WIN
    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION i{}; bool ok = GetFileInformationByHandle(h, &i); CloseHandle(h);
    return ok ? i.nNumberOfLinks : 0;
#else
    struct stat s{}; return ::stat(QFile::encodeName(path).constData(), &s) == 0 ? quint64(s.st_nlink) : 0;
#endif
}
bool unchanged(const DuplicateMember &m) {
    QFileInfo info(m.entry.path);
    return !info.isSymLink() && info.isFile() && info.size() == m.entry.size &&
        !m.entry.version.isEmpty() && fileVersion(m.entry.path) == m.entry.version &&
        !m.physicalId.isEmpty() && physicalIdentity(m.entry.path) == m.physicalId;
}
QString digest(const DuplicateMember &m, const Cancel &cancel, QString &error) {
    if (!unchanged(m)) { error = QStringLiteral("文件已变化、丢失或不可访问，请重新查重。"); return {}; }
    QFile f(m.entry.path);
    if (!f.open(QIODevice::ReadOnly)) { error = f.errorString(); return {}; }
    QCryptographicHash h(QCryptographicHash::Sha256); qint64 read = 0;
    while (read < m.entry.size) {
        if (stopped(cancel)) { error = QStringLiteral("已取消"); return {}; }
        const auto data = f.read(qMin(Chunk, m.entry.size - read));
        if (data.isEmpty()) { error = QStringLiteral("读取失败：") + f.errorString(); return {}; }
        h.addData(data); read += data.size();
    }
    if (f.error() != QFileDevice::NoError || !unchanged(m) || !f.atEnd()) {
        error = QStringLiteral("读取期间文件发生变化或读取失败。"); return {};
    }
    return QString::fromLatin1(h.result().toHex());
}
bool identical(const DuplicateMember &a, const DuplicateMember &b, const Cancel &cancel, QString &error) {
    if (!unchanged(a) || !unchanged(b)) { error = QStringLiteral("核验前文件已变化。"); return false; }
    QFile x(a.entry.path), y(b.entry.path);
    if (!x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly)) { error = QStringLiteral("无法读取文件进行逐字节核验。"); return false; }
    qint64 left = a.entry.size;
    while (left > 0) {
        if (stopped(cancel)) { error = QStringLiteral("已取消"); return false; }
        const auto count = qMin(Chunk, left); const auto xx = x.read(count), yy = y.read(count);
        if (xx.size() != count || yy.size() != count || xx != yy) { error = QStringLiteral("逐字节核验失败，内容不同或文件读取失败。"); return false; }
        left -= count;
    }
    if (!unchanged(a) || !unchanged(b) || !x.atEnd() || !y.atEnd()) { error = QStringLiteral("核验期间文件发生变化。"); return false; }
    return true;
}
}
DuplicateScanResult findDuplicates(const Entries &entries, const Cancel &cancel, const DuplicateProgress &progress) {
    DuplicateScanResult result; QMap<qint64, QVector<DuplicateMember>> sizes; QSet<QString> paths;
    for (const auto &entry : entries) {
        if (stopped(cancel)) { result.cancelled = true; return result; }
        if (paths.contains(entry.path)) continue;
        paths.insert(entry.path);
        DuplicateMember m{entry, physicalIdentity(entry.path), false};
        if (!unchanged(m)) { result.issues.append({entry.path, "changed_or_unavailable", QStringLiteral("索引与文件状态不一致或位置不可用，请刷新扫描。")}); continue; }
        const auto links = linkCount(entry.path);
        if (!links) { result.issues.append({entry.path, "identity_unavailable", QStringLiteral("无法确认文件链接信息。")}); continue; }
        m.hardLink = links > 1; sizes[entry.size].append(m);
    }
    qint64 total = 0, completed = 0;
    for (const auto &members : sizes) if (members.size() > 1) total += members.size();
    for (const auto &members : sizes) {
        if (members.size() < 2) continue;
        QMap<QString, QVector<DuplicateMember>> hashes;
        for (auto m : members) {
            if (progress) progress(completed, total, m.entry.path);
            QString error; const auto hash = digest(m, cancel, error);
            if (stopped(cancel)) { result.cancelled = true; result.groups.clear(); return result; }
            if (hash.isEmpty()) result.issues.append({m.entry.path, "read_or_changed", error});
            else { m.entry.hash = hash; hashes[hash].append(m); }
            ++completed;
        }
        for (auto it = hashes.cbegin(); it != hashes.cend(); ++it) {
            if (it.value().size() < 2) continue;
            DuplicateGroup group; group.hash = it.key(); group.members.append(it.value().first());
            for (int i = 1; i < it.value().size(); ++i) {
                QString error;
                if (identical(group.members.first(), it.value()[i], cancel, error)) group.members.append(it.value()[i]);
                else result.issues.append({it.value()[i].entry.path, "verification_failed", error});
            }
            if (stopped(cancel)) { result.cancelled = true; result.groups.clear(); return result; }
            if (group.members.size() < 2) continue;
            qint64 standalone = 0; bool hasLinked = false;
            for (const auto &m : group.members) {
                if (m.hardLink) hasLinked = true; else ++standalone;
            }
            // Hard-linked allocations are never advertised as reclaimable, including links outside the library.
            const auto copies = qMax<qint64>(0, standalone - (hasLinked ? 0 : 1));
            if (copies && members.first().entry.size <= std::numeric_limits<qint64>::max() / copies)
                group.reclaimableBytes = copies * members.first().entry.size;
            result.groups.append(group);
        }
    }
    if (progress) progress(completed, total, {});
    return result;
}
DuplicateCleanupResult verifyAndTrashDuplicateGroup(const DuplicateGroup &group, const QString &keepPath,
    const QStringList &selectedPaths, const Cancel &cancel, const DuplicateTrash &trash) {
    DuplicateCleanupResult result;
    QHash<QString, DuplicateMember> members;
    for (const auto &m : group.members) members.insert(m.entry.path, m);
    auto reject = [&](const QString &message) { result.error = message; for (const auto &p : selectedPaths) result.items.append({p, false, message}); return result; };
    if (group.members.size() < 2 || members.size() != group.members.size() || !members.contains(keepPath) ||
        selectedPaths.isEmpty() || selectedPaths.contains(keepPath)) return reject(QStringLiteral("必须保留一份文件，并明确选择其他待清理文件。"));
    QSet<QString> selected;
    for (const auto &p : selectedPaths) {
        if (!members.contains(p) || selected.contains(p)) return reject(QStringLiteral("清理选择无效。"));
        selected.insert(p);
        if (members[p].hardLink || linkCount(p) != 1) return reject(QStringLiteral("硬链接或链接状态不明的文件不能在此清理。"));
    }
    const auto keep = members.value(keepPath);
    // Validate every member before the first mutation; an unrelated member changing invalidates this whole group.
    for (const auto &m : group.members) {
        if (stopped(cancel)) { result.cancelled = true; return reject(QStringLiteral("已取消，未开始清理。")); }
        QString error;
        if (digest(m, cancel, error) != group.hash || group.hash.isEmpty() || !identical(keep, m, cancel, error)) {
            result.cancelled = stopped(cancel); return reject(error.isEmpty() ? QStringLiteral("文件内容已改变，请重新查重。") : error);
        }
    }
    for (const auto &path : selectedPaths) {
        if (stopped(cancel)) { result.cancelled = true; result.items.append({path, false, QStringLiteral("已取消")}); continue; }
        const auto m = members.value(path); QString error;
        // Recheck the retained copy and this target immediately before each individual recycle operation.
        if (linkCount(path) != 1 || digest(keep, cancel, error) != group.hash || digest(m, cancel, error) != group.hash ||
            !identical(keep, m, cancel, error)) {
            result.cancelled = stopped(cancel);
            result.error = error.isEmpty() ? QStringLiteral("清理期间文件或链接状态改变，剩余操作已停止。") : error;
            for (const auto &pending : selectedPaths) {
                bool done = false; for (const auto &r : result.items) if (r.path == pending) done = true;
                if (!done) result.items.append({pending, false, result.error});
            }
            break;
        }
        bool success = false;
        if (trash) success = trash(path, &error);
        else { QFile file(path); success = file.moveToTrash(); if (!success) error = file.errorString(); }
        result.items.append({path, success, success ? QString() : (error.isEmpty() ? QStringLiteral("移入回收站失败。") : error)});
        if (!unchanged(keep)) {
            result.error = QStringLiteral("保留文件在操作期间发生变化或不可访问，剩余操作已停止。");
            for (const auto &pending : selectedPaths) {
                bool done = false; for (const auto &r : result.items) if (r.path == pending) done = true;
                if (!done) result.items.append({pending, false, result.error});
            }
            break;
        }
    }
    return result;
}
}
