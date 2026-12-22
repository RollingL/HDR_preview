#include "decode_worker.h"
#include "image_reader.h"
#include "shared_buffer.h"
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <cstdio>

namespace hdr {

namespace {

void send(const QJsonObject &message)
{
    const QByteArray line = QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}

int sendError(const ReadError &error)
{
    send({{"type", "error"}, {"code", error.code}, {"message", error.message}});
    return 1;
}

} // namespace

int runDecodeWorker()
{
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return sendError({"internal", "解码进程无法读取指令"});
    const auto receive = [&](const char *name) {
        return QJsonDocument::fromJson(input.readLine()).object().value(QLatin1StringView(name)).toString();
    };
    const QString path = receive("path");
    if (path.isEmpty())
        return 0; // A spare worker that was not needed: the app has closed.

    ImageReader reader;
    ReadError error;
    // Damaged, or out of reach since a moment ago?
    const auto reason = [&] { return error.code == "corrupt" && !readableToTheEnd(path) ? interruptedError() : error; };
    if (!reader.open(path, QThread::idealThreadCount(), &error))
        return sendError(reason());
    const SourceInfo &info = reader.info();
    send({{"type", "header"}, {"width", info.width}, {"height", info.height}, {"channels", info.channels},
          {"format", info.format}, {"pixelType", info.pixelType}});

    const QString key = receive("key");
    if (key.isEmpty())
        return 1; // The app went away or declined; nothing to report to.

    QString attachError;
    auto buffer = SharedBuffer::attach(key, qsizetype(info.pixelBytes()), &attachError);
    if (!buffer)
        return sendError({"memory", "无法使用共享内存：" + attachError});

    QElapsedTimer sinceReport;
    sinceReport.start();
    const bool ok = reader.read(static_cast<float *>(buffer->data()), [&](int rows) {
        if (sinceReport.elapsed() >= 50 || rows == info.height) {
            send({{"type", "progress"}, {"rows", rows}});
            sinceReport.restart();
        }
        return true;
    }, &error);
    if (!ok)
        return sendError(reason());
    send({{"type", "done"}});
    return 0;
}

} // namespace hdr
