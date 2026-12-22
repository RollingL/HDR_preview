#include "tree_watch_win.h"
#include "eject_notice_win.h"
#include "library.h"
#include <QDir>
#include <QMetaObject>
#include <QStringView>
#include <QWinEventNotifier>
#include <algorithm>
#include <array>
#include <functional>
#include <windows.h>

namespace hdr {

// One running ReadDirectoryChangesW call, started again after every answer.
class TreeWatch::Request {
public:
    // `matters` decides by the name, relative to the folder, whether a change
    // is worth a call of `changed`.
    Request(const QString &folder, DWORD filter, std::function<bool(QStringView)> matters, std::function<void()> changed)
        : filter_(filter), matters_(std::move(matters)), changed_(std::move(changed))
    {
        const QString native = QDir::toNativeSeparators(folder);
        directory_ = CreateFileW(reinterpret_cast<const wchar_t *>(native.utf16()), FILE_LIST_DIRECTORY,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (directory_ == INVALID_HANDLE_VALUE)
            return;
        overlapped_.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!overlapped_.hEvent)
            return;
        notifier_.setHandle(overlapped_.hEvent);
        QObject::connect(&notifier_, &QWinEventNotifier::activated, &notifier_, [this] { answered(); });
        ask();
    }

    ~Request()
    {
        notifier_.setEnabled(false);
        if (waiting_) {
            // The system may write into buffer_ until the call has really ended.
            CancelIoEx(directory_, &overlapped_);
            DWORD bytes = 0;
            GetOverlappedResult(directory_, &overlapped_, &bytes, TRUE);
        }
        if (overlapped_.hEvent)
            CloseHandle(overlapped_.hEvent);
        if (directory_ != INVALID_HANDLE_VALUE)
            CloseHandle(directory_);
    }

    Request(const Request &) = delete;
    Request &operator=(const Request &) = delete;

    bool alive() const { return waiting_; }
    HANDLE handle() const { return directory_; }

private:
    void ask()
    {
        waiting_ = ReadDirectoryChangesW(directory_, buffer_.data(), DWORD(buffer_.size()), TRUE, filter_, nullptr,
                                         &overlapped_, nullptr);
        notifier_.setEnabled(waiting_);
    }

    void answered()
    {
        DWORD bytes = 0;
        const bool ok = GetOverlappedResult(directory_, &overlapped_, &bytes, FALSE);
        if (!ok && GetLastError() == ERROR_IO_INCOMPLETE)
            return;
        waiting_ = false;
        notifier_.setEnabled(false);
        // No details: too much happened at once, or the folder went away.
        const bool matters = !ok || bytes == 0 || anyMatters();
        if (ok) {
            ask();
        } else {
            // Holding on to a folder that was deleted would keep its name taken.
            CloseHandle(directory_);
            directory_ = INVALID_HANDLE_VALUE;
        }
        if (matters)
            changed_();
    }

    bool anyMatters() const
    {
        const char *at = buffer_.data();
        while (true) {
            const auto *entry = reinterpret_cast<const FILE_NOTIFY_INFORMATION *>(at);
            if (matters_(QStringView(entry->FileName, qsizetype(entry->FileNameLength / sizeof(wchar_t)))))
                return true;
            if (entry->NextEntryOffset == 0)
                return false;
            at += entry->NextEntryOffset;
        }
    }

    DWORD filter_;
    std::function<bool(QStringView)> matters_;
    std::function<void()> changed_;
    HANDLE directory_ = INVALID_HANDLE_VALUE;
    OVERLAPPED overlapped_ = {};
    bool waiting_ = false;
    QWinEventNotifier notifier_;
    // Network drives answer nothing when this is larger than 64 KB.
    alignas(DWORD) std::array<char, 32 * 1024> buffer_;
};

TreeWatch::TreeWatch(const QString &folder, QObject *parent) : QObject(parent), folder_(folder)
{
    open();
}

TreeWatch::~TreeWatch() = default;

void TreeWatch::open()
{
    const auto tell = [this] { emit changed(); };
    files_ = std::make_unique<Request>(
        folder_, DWORD(FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE),
        [this](QStringView name) {
            const bool image = name.endsWith(u".hdr", Qt::CaseInsensitive) || name.endsWith(u".exr", Qt::CaseInsensitive);
            return image && !isIgnored(name);
        },
        tell);
    folders_ = std::make_unique<Request>(
        folder_, DWORD(FILE_NOTIFY_CHANGE_DIR_NAME), [this](QStringView name) { return !isIgnored(name); }, tell);
    if (!alive())
        return;
    notice_ = std::make_unique<EjectNotice>(
        files_->handle(), [this] { close(); },
        [this] {
            // Later, because opening replaces the notice that is calling. Whatever
            // happened in between went unnoticed, so have a look.
            QMetaObject::invokeMethod(this, [this] {
                open();
                emit changed();
            }, Qt::QueuedConnection);
        });
}

void TreeWatch::close()
{
    files_.reset();
    folders_.reset();
}

bool TreeWatch::alive() const
{
    return files_ && folders_ && files_->alive() && folders_->alive();
}

bool TreeWatch::isIgnored(QStringView name) const
{
    if (ignored_.isEmpty())
        return false;
    const QString path = normalizedPath(QString(folder_ + '/').append(name));
    return std::any_of(ignored_.begin(), ignored_.end(), [&](const QString &folder) { return isInside(path, folder); });
}

} // namespace hdr
