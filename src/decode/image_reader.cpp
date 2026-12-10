#include "image_reader.h"
#include "parallel.h"
#include <OpenImageIO/imageio.h>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <vector>

namespace hdr {

struct ImageReader::Private {
    std::unique_ptr<OIIO::ImageInput> input;
    OIIO::ImageSpec spec;
    int red = -1, green = -1, blue = -1, alpha = -1;
};

ImageReader::ImageReader() : d(std::make_unique<Private>()) {}
ImageReader::~ImageReader() = default;

namespace {

bool fail(ReadError *error, const QString &code, const QString &message)
{
    if (error)
        *error = {code, message};
    return false;
}

} // namespace

bool ImageReader::open(const QString &path, int threads, ReadError *error)
{
    const QFileInfo file(path);
    if (!file.exists() || !file.isFile())
        return fail(error, "missing", "文件已丢失或无法访问");
    QFile probe(path);
    if (!probe.open(QIODevice::ReadOnly))
        return fail(error, "permission", "无法读取文件：" + probe.errorString());
    const QByteArray magic = probe.read(16);
    probe.close();
    const bool exr = magic.startsWith(QByteArray::fromHex("762f3101"));
    const bool hdr = magic.startsWith("#?RADIANCE") || magic.startsWith("#?RGBE");
    if (!exr && !hdr)
        return fail(error, "corrupt", "文件头不是受支持的 Radiance HDR 或 OpenEXR");

    OIIO::attribute("threads", std::max(1, threads));
    OIIO::attribute("exr_threads", std::max(1, threads));
    d->input = OIIO::ImageInput::open(path.toUtf8().toStdString());
    if (!d->input)
        return fail(error, "corrupt", QString::fromStdString(OIIO::geterror()));
    d->spec = d->input->spec();
    const auto &spec = d->spec;
    if (spec.deep || spec.depth != 1)
        return fail(error, "unsupported", "暂不支持 Deep 或体积 EXR");
    if (d->input->seek_subimage(1, 0))
        return fail(error, "unsupported", "暂不支持多 part EXR");
    if (!d->input->seek_subimage(0, 0))
        return fail(error, "corrupt", "无法读取图像数据");
    if (spec.width <= 0 || spec.height <= 0 || spec.width > MaxImageEdge || spec.height > MaxImageEdge)
        return fail(error, "unsupported", "图像尺寸超出支持范围");
    if (spec.nchannels < 1 || spec.nchannels > 4)
        return fail(error, "unsupported", "暂不支持这种通道布局");

    if (spec.nchannels == 1) {
        d->red = d->green = d->blue = 0;
    } else {
        for (int c = 0; c < spec.nchannels; ++c) {
            const std::string &name = spec.channelnames[size_t(c)];
            if (name == "R")
                d->red = c;
            else if (name == "G")
                d->green = c;
            else if (name == "B")
                d->blue = c;
            else if (name == "A")
                d->alpha = c;
        }
        if (d->red < 0 || d->green < 0 || d->blue < 0 || (spec.nchannels == 4 && d->alpha < 0))
            return fail(error, "unsupported", "暂不支持多层或非 RGB 通道布局");
    }

    info_.width = spec.width;
    info_.height = spec.height;
    info_.channels = spec.nchannels;
    info_.format = exr ? "exr" : "hdr";
    info_.pixelType = exr ? QString::fromStdString(std::string(spec.format.c_str())) : QStringLiteral("rgbe");
    if (info_.pixelBytes() > MaxPixelBytes)
        return fail(error, "unsupported", "图像解码后超过 16 GiB 上限");
    return true;
}

bool ImageReader::read(float *rgba, const std::function<bool(int)> &progress, ReadError *error)
{
    const auto &spec = d->spec;
    const int width = spec.width;
    const int height = spec.height;
    const int channels = spec.nchannels;

    // Read bands of roughly 64 MiB so progress is reported and cancelling is quick.
    const qint64 rowBytes = qint64(width) * channels * qint64(sizeof(float));
    int bandRows = int(std::clamp<qint64>(64LL * 1024 * 1024 / rowBytes, 1, 1024));
    if (spec.tile_height > 0)
        bandRows = std::max(1, bandRows / spec.tile_height) * spec.tile_height;
    std::vector<float> band(size_t(width) * size_t(channels) * size_t(bandRows));

    for (int first = 0; first < height; first += bandRows) {
        const int last = std::min(height, first + bandRows);
        const int yBegin = spec.y + first;
        const int yEnd = spec.y + last;
        const bool ok = spec.tile_width > 0
            ? d->input->read_tiles(0, 0, spec.x, spec.x + width, yBegin, yEnd, spec.z, spec.z + 1,
                                   0, channels, OIIO::TypeFloat, band.data())
            : d->input->read_scanlines(0, 0, yBegin, yEnd, spec.z, 0, channels, OIIO::TypeFloat, band.data());
        if (!ok)
            return fail(error, "corrupt", QString::fromStdString(d->input->geterror()));

        const int red = d->red, green = d->green, blue = d->blue, alpha = d->alpha;
        parallelRows(last - first, [&](int rowBegin, int rowEnd) {
            for (int row = rowBegin; row < rowEnd; ++row) {
                const float *source = band.data() + size_t(row) * size_t(width) * size_t(channels);
                float *target = rgba + (qsizetype(first) + row) * width * 4;
                for (int x = 0; x < width; ++x, source += channels, target += 4) {
                    target[0] = source[red];
                    target[1] = source[green];
                    target[2] = source[blue];
                    target[3] = alpha >= 0 ? source[alpha] : 1.f;
                }
            }
        });
        if (progress && !progress(last))
            return fail(error, "cancelled", "已取消");
    }
    return true;
}

} // namespace hdr
