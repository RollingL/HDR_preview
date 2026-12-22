#pragma once
#include <QString>
#include <memory>

namespace hdr {

// A block of memory two processes can see. The app creates it, the decode
// worker fills it in, so decoded pixels never pass through a temporary file.
//
// This talks to the system directly instead of using QSharedMemory, which
// guards attaching and detaching with a system-wide lock. A worker that is
// killed at that moment (the user moved on to another image) would leave the
// lock taken, and the app would wait for it forever. No lock is needed here:
// the two processes take turns through their messages.
class SharedBuffer {
public:
    static std::unique_ptr<SharedBuffer> create(qsizetype bytes, QString *error);
    static std::unique_ptr<SharedBuffer> attach(const QString &key, qsizetype bytes, QString *error);
    ~SharedBuffer();

    SharedBuffer(const SharedBuffer &) = delete;
    SharedBuffer &operator=(const SharedBuffer &) = delete;

    QString key() const { return key_; }
    void *data() { return data_; }
    const void *data() const { return data_; }
    qsizetype size() const { return bytes_; }

private:
    SharedBuffer(const QString &key, qsizetype bytes) : key_(key), bytes_(bytes) {}
    bool map(bool create);

    QString key_;
    qsizetype bytes_ = 0;
    void *data_ = nullptr;
#ifdef Q_OS_WIN
    void *mapping_ = nullptr; // keeps the name alive until the worker has attached
#else
    bool created_ = false;
#endif
};

} // namespace hdr
