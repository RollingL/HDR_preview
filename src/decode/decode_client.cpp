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
}

void DecodeClient::setWorkerProgram(const QString &program)
{
    workerProgram = program;
}

void DecodeClient::start(const QString &path)
{
    cancel();
    done_ = false;
    image_ = std::make_shared<DecodedImage>();
    process_ = new QProcess(this);
    process_->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(process_, &QProcess::readyReadStandardOutput, this, &DecodeClient::readMessages);
    connect(process_, &QProcess::finished, this, &DecodeClient::processExited);
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail("internal", "无法启动解码进程");
    });
    const QString program = workerProgram.isEmpty() ? QCoreApplication::applicationFilePath() : workerProgram;
    process_->start(program, {DecodeWorkerSwitch, path});
    stall_.start(stallTimeout_);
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
            process_->write(QJsonDocument(QJsonObject{{"key", image_->buffer->key()}}).toJson(QJsonDocument::Compact) + '\n');
    } else if (type == "progress") {
        if (image_->info.height > 0)
            emit progressChanged(double(message["rows"].toInt()) / image_->info.height);
    } else if (type == "done") {
        done_ = true;
    } else if (type == "error") {
        fail(message["code"].toString(), message["message"].toString());
    }
}

void DecodeClient::processExited(int exitCode, QProcess::ExitStatus status)
{
    readMessages();
    if (!process_)
        return; // A message handled above already ended this job.
    const bool success = done_ && status == QProcess::NormalExit && exitCode == 0 && image_ && image_->buffer;
    if (!success) {
        fail("crashed", "解码进程意外退出，文件可能已损坏");
        return;
    }
    auto image = std::move(image_);
    stopProcess();
    emit finished(std::move(image));
}

} // namespace hdr
