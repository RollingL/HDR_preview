#include "shared_buffer.h"
#include <QUuid>
#include <cerrno>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace hdr {

#ifdef Q_OS_WIN

bool SharedBuffer::map(bool create)
{
    const auto *name = reinterpret_cast<const wchar_t *>(key_.utf16());
    if (create) {
        const auto size = quint64(bytes_);
        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, DWORD(size >> 32),
                                      DWORD(size & 0xffffffff), name);
    } else {
        mapping_ = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
    }
    if (!mapping_)
        return false;
    // Fails when the block is smaller than asked for.
    data_ = MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, SIZE_T(bytes_));
    return data_ != nullptr;
}

// The memory is gone once both processes have let go of it, however they end.
SharedBuffer::~SharedBuffer()
{
    if (data_)
        UnmapViewOfFile(data_);
    if (mapping_)
        CloseHandle(mapping_);
}

#else

bool SharedBuffer::map(bool create)
{
    const QByteArray name = key_.toLatin1();
    const int file = shm_open(name.constData(), create ? O_CREAT | O_EXCL | O_RDWR : O_RDWR, 0600);
    if (file < 0)
        return false;
    created_ = create;
    struct stat status = {};
    bool ok = create ? ftruncate(file, bytes_) == 0 : fstat(file, &status) == 0;
    if (ok && !create && status.st_size < bytes_) {
        errno = EINVAL;
        ok = false;
    }
    if (ok) {
        void *address = mmap(nullptr, size_t(bytes_), PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
        ok = address != MAP_FAILED;
        data_ = ok ? address : nullptr;
    }
    const int problem = errno;
    close(file);
    errno = problem;
    return ok;
}

SharedBuffer::~SharedBuffer()
{
    if (data_)
        munmap(data_, size_t(bytes_));
    // The name would keep the memory alive, even after the app has quit.
    if (created_)
        shm_unlink(key_.toLatin1().constData());
}

#endif

std::unique_ptr<SharedBuffer> SharedBuffer::create(qsizetype bytes, QString *error)
{
#ifdef Q_OS_WIN
    const QString prefix = "Local\\HDRShelf-";
#else
    const QString prefix = "/hs";
#endif
    // macOS limits these names to about 30 characters.
    const QString key = prefix + QUuid::createUuid().toString(QUuid::Id128).left(20);
    std::unique_ptr<SharedBuffer> buffer(new SharedBuffer(key, bytes));
    if (!buffer->map(true)) {
        if (error)
            *error = qt_error_string();
        return nullptr;
    }
    return buffer;
}

std::unique_ptr<SharedBuffer> SharedBuffer::attach(const QString &key, qsizetype bytes, QString *error)
{
    std::unique_ptr<SharedBuffer> buffer(new SharedBuffer(key, bytes));
    if (!buffer->map(false)) {
        if (error)
            *error = qt_error_string();
        return nullptr;
    }
    return buffer;
}

} // namespace hdr
