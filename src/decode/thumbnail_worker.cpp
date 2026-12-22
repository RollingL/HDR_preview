#include "thumbnail_worker.h"
#include "color_signature.h"
#include "image_reader.h"
#include "parallel.h"
#include "pixel_math.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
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
        bool ok = makeThumbnail(job["path"].toString(), ThumbnailWidth, threads, &thumbnail, &info, &error);
        if (ok) {
            // Write to a temporary name first so a half-written file is never used.
            QSaveFile file(job["output"].toString());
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
