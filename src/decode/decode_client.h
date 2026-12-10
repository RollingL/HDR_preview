#pragma once
#include "image_reader.h"
#include "shared_buffer.h"
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <memory>

namespace hdr {

// A fully decoded image living in shared memory.
struct DecodedImage {
    SourceInfo info;
    std::unique_ptr<SharedBuffer> buffer;
    const float *pixels() const { return static_cast<const float *>(buffer->data()); }
};

// Decodes one image at a time in a separate process, so a broken file can
// crash or hang the worker without taking the app down.
class DecodeClient : public QObject {
    Q_OBJECT
public:
    explicit DecodeClient(QObject *parent = nullptr);
    ~DecodeClient() override;

    // The executable that understands DecodeWorkerSwitch. Defaults to this one.
    static void setWorkerProgram(const QString &program);

    // Kills the worker when it reports nothing for this long.
    void setStallTimeout(int milliseconds) { stallTimeout_ = milliseconds; }

    // Starts decoding `path`, cancelling whatever was running.
    void start(const QString &path);
    void cancel();
    bool busy() const { return process_ != nullptr; }

signals:
    void headerReceived(const hdr::SourceInfo &info);
    void progressChanged(double fraction);
    void finished(std::shared_ptr<hdr::DecodedImage> image);
    void failed(const QString &code, const QString &message);

private:
    void readMessages();
    void handleMessage(const QJsonObject &message);
    void processExited(int exitCode, QProcess::ExitStatus status);
    void fail(const QString &code, const QString &message);
    void stopProcess();

    QPointer<QProcess> process_;
    QTimer stall_;
    int stallTimeout_ = 60000;
    std::shared_ptr<DecodedImage> image_;
    bool done_ = false;
};

} // namespace hdr

Q_DECLARE_METATYPE(std::shared_ptr<hdr::DecodedImage>)
