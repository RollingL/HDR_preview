#pragma once
#include <QSharedMemory>
#include <QString>
#include <memory>

namespace hdr {

// A block of memory two processes can see. The app creates it, the decode
// worker fills it in, so decoded pixels never pass through a temporary file.
class SharedBuffer {
public:
    static std::unique_ptr<SharedBuffer> create(qsizetype bytes, QString *error);
    static std::unique_ptr<SharedBuffer> attach(const QString &key, qsizetype bytes, QString *error);

    QString key() const;
    void *data() { return memory_.data(); }
    const void *data() const { return memory_.constData(); }
    qsizetype size() const { return bytes_; }

private:
    explicit SharedBuffer(const QNativeIpcKey &key) : memory_(key) {}
    QSharedMemory memory_;
    qsizetype bytes_ = 0;
};

} // namespace hdr
