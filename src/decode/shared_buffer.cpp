#include "shared_buffer.h"
#include <QUuid>

namespace hdr {

namespace {

QNativeIpcKey::Type keyType()
{
#ifdef Q_OS_WIN
    return QNativeIpcKey::Type::Windows;
#else
    // System V segments are limited to a few megabytes on macOS.
    return QNativeIpcKey::Type::PosixRealtime;
#endif
}

} // namespace

std::unique_ptr<SharedBuffer> SharedBuffer::create(qsizetype bytes, QString *error)
{
    // macOS limits POSIX shared memory names to about 30 characters.
    const QString name = "hs" + QUuid::createUuid().toString(QUuid::Id128).left(20);
    std::unique_ptr<SharedBuffer> buffer(new SharedBuffer(QSharedMemory::platformSafeKey(name, keyType())));
    if (!buffer->memory_.create(bytes)) {
        if (error)
            *error = buffer->memory_.errorString();
        return nullptr;
    }
    buffer->bytes_ = bytes;
    return buffer;
}

std::unique_ptr<SharedBuffer> SharedBuffer::attach(const QString &key, qsizetype bytes, QString *error)
{
    std::unique_ptr<SharedBuffer> buffer(new SharedBuffer(QNativeIpcKey::fromString(key)));
    if (!buffer->memory_.attach() || buffer->memory_.size() < bytes) {
        if (error)
            *error = buffer->memory_.errorString();
        return nullptr;
    }
    buffer->bytes_ = bytes;
    return buffer;
}

QString SharedBuffer::key() const
{
    return memory_.nativeIpcKey().toString();
}

} // namespace hdr
