#include "decode_client.h"
#include "decode_worker.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

namespace hdr {

namespace {
QString workerProgram;
}

DecodeClient::DecodeClient(QObject *parent) : QObject(parent)
{
    stall_.setSingleShot(true);
    connect(&stall_, &QTimer::timeout, this, [this] { fail("timeout", "读取超时，文件可能已损坏或位置不可用"); });
}

DecodeClient::~DecodeClient()
{
    stopProcess();
    if (spare_) {
        spare_->disconnect(this);
        spare_->kill();
        spare_->waitForFinished(1000);
    }
}

void DecodeClient::setWorkerProgram(const QString &program)
{
    workerProgram = program;
}

QProcess *DecodeClient::startWorker()
{
    auto *worker = new QProcess(this);
    worker->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    const QString program = workerProgram.isEmpty() ? QCoreApplication::applicationFilePath() : workerProgram;
    worker->start(program, {DecodeWorkerSwitch});
    return worker;
}

void DecodeClient::keepWorkerReady()
{
    keepsSpare_ = true;
    refillSpare();
}

void DecodeClient::refillSpare()
{
    if (!keepsSpare_ || spare_ || process_)
        return;
    spare_ = startWorker();
    // One that cannot start or ends early is not replaced: start() then begins
    // from nothing and reports what is wrong.
    if (spare_->state() == QProcess::NotRunning) {
        spare_->deleteLater();
        spare_ = nullptr;
        return;
    }
    connect(spare_, &QProcess::stateChanged, this, [this, worker = spare_.get()](QProcess::ProcessState state) {
        if (state != QProcess::NotRunning)
            return;
        worker->deleteLater();
        if (spare_ == worker)
            spare_ = nullptr;
    });
}

void DecodeClient::start(const QString &path)
{
    cancel();
    image_ = std::make_shared<DecodedImage>();
    if (spare_) {
        process_ = spare_;
        spare_ = nullptr;
        process_->disconnect(this);
    } else {
        process_ = startWorker();
    }
    connect(process_, &QProcess::readyReadStandardOutput, this, &DecodeClient::readMessages);
    connect(process_, &QProcess::finished, this, &DecodeClient::processExited);
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail("internal", "无法启动解码进程");
    });
    stall_.start(stallTimeout_);
    if (process_->state() == QProcess::NotRunning) {
        // Windows knows at once that a program cannot be started. The caller
        // hears of it the same way as elsewhere: after this returns.
        QMetaObject::invokeMethod(this, [this, worker = process_] {
            if (worker && process_ == worker)
                fail("internal", "无法启动解码进程");
        }, Qt::QueuedConnection);
        return;
    }
    send({{"path", path}});
}

void DecodeClient::send(const QJsonObject &message)
{
    process_->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

void DecodeClient::cancel()
{
    stopProcess();
    image_.reset();
}

void DecodeClient::stopProcess()
{
    stall_.stop();
    if (!process_)
        return;
    QProcess *process = process_;
    process_ = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        // Let the process object go once the operating system confirms the exit.
        // Nobody waits for that, not even when this client is being destroyed.
        process->setParent(nullptr);
        connect(process, &QProcess::finished, process, &QObject::deleteLater);
        connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    } else {
        process->deleteLater();
    }
}

void DecodeClient::fail(const QString &code, const QString &message)
{
    stopProcess();
    image_.reset();
    refillSpare();
    emit failed(code, message);
}

void DecodeClient::readMessages()
{
    QProcess *process = process_;
    while (process_ == process && process && process->canReadLine()) {
        const QJsonObject message = QJsonDocument::fromJson(process->readLine()).object();
        stall_.start(stallTimeout_);
        handleMessage(message);
    }
}

void DecodeClient::handleMessage(const QJsonObject &message)
{
    const QString type = message["type"].toString();
    if (type == "header") {
        SourceInfo &info = image_->info;
        info.width = message["width"].toInt();
        info.height = message["height"].toInt();
        info.channels = message["channels"].toInt();
        info.format = message["format"].toString();
        info.pixelType = message["pixelType"].toString();
        if (info.width <= 0 || info.height <= 0 || info.width > MaxImageEdge || info.height > MaxImageEdge
            || info.pixelBytes() > MaxPixelBytes) {
            fail("unsupported", "图像尺寸超出支持范围");
            return;
        }
        QString error;
        image_->buffer = SharedBuffer::create(qsizetype(info.pixelBytes()), &error);
        if (!image_->buffer) {
            fail("memory", "内存不足，无法打开这张图：" + error);
            return;
        }
        emit headerReceived(info);
        if (process_)
            send({{"key", image_->buffer->key()}});
    } else if (type == "progress") {
        if (image_->info.height > 0)
            emit progressChanged(double(message["rows"].toInt()) / image_->info.height);
    } else if (type == "done") {
        if (!image_->buffer) {
            fail("crashed", "解码进程意外退出，文件可能已损坏");
            return;
        }
        // All pixels are in the shared memory; the process is of no more use,
        // and seeing it off would only take time. Showing the image comes
        // first; the worker for the next one is started after that.
        auto image = std::move(image_);
        stopProcess();
        QMetaObject::invokeMethod(this, &DecodeClient::refillSpare, Qt::QueuedConnection);
        emit finished(std::move(image));
    } else if (type == "error") {
        fail(message["code"].toString(), message["message"].toString());
    }
}

void DecodeClient::processExited()
{
    readMessages();
    // Unless a message handled above ended this job, the worker is gone
    // without having said how it went.
    if (process_)
        fail("crashed", "解码进程意外退出，文件可能已损坏");
}

} // namespace hdr
