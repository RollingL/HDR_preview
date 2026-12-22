#include "tree_watch_win.h"
#include <QDir>
#include <QStringView>
#include <QWinEventNotifier>
#include <array>
#include <functional>
#include <windows.h>

namespace hdr {

// One running ReadDirectoryChangesW call, started again after every answer.
class TreeWatch::Request {
public:
    Request(const QString &folder, DWORD filter, bool imagesOnly, std::function<void()> changed)
        : filter_(filter), imagesOnly_(imagesOnly), changed_(std::move(changed))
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
        const bool matters = !ok || bytes == 0 || !imagesOnly_ || mentionsImage();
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

    bool mentionsImage() const
    {
        const char *at = buffer_.data();
        while (true) {
            const auto *entry = reinterpret_cast<const FILE_NOTIFY_INFORMATION *>(at);
            const QStringView name(entry->FileName, qsizetype(entry->FileNameLength / sizeof(wchar_t)));
            if (name.endsWith(u".hdr", Qt::CaseInsensitive) || name.endsWith(u".exr", Qt::CaseInsensitive))
                return true;
            if (entry->NextEntryOffset == 0)
                return false;
            at += entry->NextEntryOffset;
        }
    }

    DWORD filter_;
    bool imagesOnly_;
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
    const auto tell = [this] { emit changed(); };
    files_ = std::make_unique<Request>(
        folder, DWORD(FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE), true, tell);
    folders_ = std::make_unique<Request>(folder, DWORD(FILE_NOTIFY_CHANGE_DIR_NAME), false, tell);
}

TreeWatch::~TreeWatch() = default;

bool TreeWatch::alive() const
{
    return files_->alive() && folders_->alive();
}

} // namespace hdr
