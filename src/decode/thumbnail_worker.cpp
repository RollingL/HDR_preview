#include "thumbnail_worker.h"
#include "color_signature.h"
#include "image_reader.h"
#include "parallel.h"
#include "pixel_math.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>
#include <algorithm>
#include <cstdio>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace hdr {

namespace {

// Up to sixteen workers fill the machine for minutes after a big folder was
// added. The window, and an image being opened, go first.
void yieldToTheApp()
{
#ifdef Q_OS_WIN
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#else
    [[maybe_unused]] const int niceness = nice(5);
#endif
}

} // namespace

bool makeThumbnail(const QString &path, int maximumWidth, int threads, QImage *thumbnail, SourceInfo *info,
                   ReadError *error)
{
    ImageReader reader;
    if (!reader.open(path, threads, error))
        return false;
    *info = reader.info();
    std::vector<float> pixels;
    int width = 0, height = 0;
    if (!reader.readReduced(maximumWidth, &pixels, &width, &height, error))
        return false;
    const double exposure = autoExposure(pixels.data(), width, height);
    *thumbnail = toneMapImage(pixels.data(), width, height, exposure, ToneMapping::Reinhard);
    if (thumbnail->isNull()) {
        *error = {"internal", "无法生成缩略图"};
        return false;
    }
    return true;
}

namespace {

// "Damaged" is remembered for good, so it has to be true: a drive that went
// away for a moment while the file was read looks the same at first.
bool makeThumbnailForSure(const QString &path, int threads, QImage *thumbnail, SourceInfo *info, ReadError *error)
{
    if (makeThumbnail(path, ThumbnailWidth, threads, thumbnail, info, error))
        return true;
    if (error->code != "corrupt")
        return false;
    if (!readableToTheEnd(path)) {
        *error = interruptedError();
        return false;
    }
    return makeThumbnail(path, ThumbnailWidth, threads, thumbnail, info, error);
}

// Asked before an image is decoded: on a full disk that work would be done
// for nothing, for every image and again with every scan.
bool roomFor(const QString &output)
{
    constexpr qint64 Enough = 4 * 1024 * 1024;
    const QStorageInfo disk(QFileInfo(output).absolutePath());
    return !disk.isValid() || disk.bytesAvailable() < 0 || disk.bytesAvailable() >= Enough;
}

} // namespace

int runThumbnailWorker()
{
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    yieldToTheApp();
    // Several workers run side by side, so each one stays modest.
    const int threads = std::clamp(QThread::idealThreadCount() / 8, 2, 8);
    setParallelThreads(threads);
    while (true) {
        const QByteArray line = input.readLine();
        if (line.isEmpty())
            return 0; // stdin closed: the app is done with this worker.
        const QJsonObject job = QJsonDocument::fromJson(line).object();
        QJsonObject reply{{"id", job["id"]}};
        QImage thumbnail;
        SourceInfo info;
        ReadError error;
        const QString output = job["output"].toString();
        bool ok = roomFor(output);
        if (!ok)
            error = {"cache", "无法保存缩略图：磁盘空间不足"};
        ok = ok && makeThumbnailForSure(job["path"].toString(), threads, &thumbnail, &info, &error);
        if (ok) {
            // Write to a temporary name first so a half-written file is never used.
            QSaveFile file(output);
            // The strongest compression, which is the default, takes as long as
            // reading a 4K image and makes the file only a fifth smaller.
            constexpr int LightCompression = 80;
            ok = file.open(QIODevice::WriteOnly) && thumbnail.save(&file, "PNG", LightCompression) && file.commit();
            if (!ok)
                error = {"cache", "无法保存缩略图：" + file.errorString()};
        }
        reply["ok"] = ok;
        if (ok) {
            reply["width"] = info.width;
            reply["height"] = info.height;
            reply["format"] = info.format;
            // The colours come from the picture just made, at no extra decoding cost.
            reply["colors"] = encodeSignature(colorSignature(thumbnail));
        } else {
            reply["code"] = error.code;
            reply["message"] = error.message;
        }
        const QByteArray out = QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n';
        std::fwrite(out.constData(), 1, size_t(out.size()), stdout);
        std::fflush(stdout);
    }
}

} // namespace hdr
