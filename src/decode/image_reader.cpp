#include "image_reader.h"
#include "parallel.h"
#include "rgbe_reader.h"
#include <OpenImageIO/imageio.h>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <vector>

namespace hdr {

struct ImageReader::Private {
    std::unique_ptr<OIIO::ImageInput> input;
    OIIO::ImageSpec spec;
    int red = -1, green = -1, blue = -1, alpha = -1;
    std::unique_ptr<RgbeReader> rgbe; // the fast way through ordinary .hdr files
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
    if (hdr) {
        d->rgbe = std::make_unique<RgbeReader>();
        if (!d->rgbe->open(path, spec.width, spec.height))
            d->rgbe.reset();
    }
    return true;
}

bool ImageReader::readBands(const std::function<bool(const float *, int, int)> &consume, bool passing,
                            ReadError *error)
{
    const auto &spec = d->spec;
    const int width = spec.width;
    const int height = spec.height;
    const int channels = spec.nchannels;

    // Bands of roughly 64 MiB keep progress reports and cancelling responsive.
    // EXR files are packed in blocks of up to 256 rows, which should not be
    // split. The rows of .hdr files are independent: when they are only added
    // up (`passing`), smaller bands that stay in the processor's cache are faster.
    const qint64 bandBytes = (d->rgbe && passing ? std::clamp(parallelThreads() * 2, 8, 64) : 64) * 1024LL * 1024;
    const qint64 rowBytes = qint64(width) * channels * qint64(sizeof(float));
    int bandRows = int(std::clamp<qint64>(bandBytes / rowBytes, 1, 1024));
    if (spec.tile_height > 0)
        bandRows = std::max(1, bandRows / spec.tile_height) * spec.tile_height;
    // Not a vector: clearing it first would take longer than filling it.
    const std::unique_ptr<float[]> band(new float[size_t(width) * size_t(channels) * size_t(std::min(bandRows, height))]);

    for (int first = 0; first < height; first += bandRows) {
        const int last = std::min(height, first + bandRows);
        // Once the fast reader meets something it does not know, the general
        // one takes over from there, and decides whether the file is damaged.
        if (d->rgbe && !d->rgbe->readRows(last - first, band.get()))
            d->rgbe.reset();
        if (d->rgbe) {
            if (!consume(band.get(), first, last))
                return fail(error, "cancelled", "已取消");
            continue;
        }
        const int yBegin = spec.y + first;
        const int yEnd = spec.y + last;
        const bool ok = spec.tile_width > 0
            ? d->input->read_tiles(0, 0, spec.x, spec.x + width, yBegin, yEnd, spec.z, spec.z + 1,
                                   0, channels, OIIO::TypeFloat, band.get())
            : d->input->read_scanlines(0, 0, yBegin, yEnd, spec.z, 0, channels, OIIO::TypeFloat, band.get());
        if (!ok)
            return fail(error, "corrupt", QString::fromStdString(d->input->geterror()));
        if (!consume(band.get(), first, last))
            return fail(error, "cancelled", "已取消");
    }
    return true;
}

bool ImageReader::read(float *rgba, const std::function<bool(int)> &progress, ReadError *error)
{
    const int width = d->spec.width;
    const int channels = d->spec.nchannels;
    const int red = d->red, green = d->green, blue = d->blue, alpha = d->alpha;
    return readBands([&](const float *band, int first, int last) {
        parallelRows(last - first, [&](int rowBegin, int rowEnd) {
            for (int row = rowBegin; row < rowEnd; ++row) {
                const float *source = band + size_t(row) * size_t(width) * size_t(channels);
                float *target = rgba + (qsizetype(first) + row) * width * 4;
                for (int x = 0; x < width; ++x, source += channels, target += 4) {
                    target[0] = source[red];
                    target[1] = source[green];
                    target[2] = source[blue];
                    target[3] = alpha >= 0 ? source[alpha] : 1.f;
                }
            }
        });
        return !progress || progress(last);
    }, false, error);
}

bool ImageReader::readReduced(int maximumWidth, std::vector<float> *rgba, int *outWidth, int *outHeight,
                              ReadError *error)
{
    const int width = d->spec.width;
    const int height = d->spec.height;
    const int channels = d->spec.nchannels;
    const int red = d->red, green = d->green, blue = d->blue, alpha = d->alpha;
    const int factor = std::max(1, (width + maximumWidth - 1) / std::max(1, maximumWidth));
    const int reducedWidth = (width + factor - 1) / factor;
    const int reducedHeight = (height + factor - 1) / factor;

    std::vector<double> sums(size_t(reducedWidth) * size_t(reducedHeight) * 4, 0.0);
    const bool ok = readBands([&](const float *band, int first, int last) {
        // Each output row is filled by exactly one thread.
        const int firstOut = first / factor;
        const int lastOut = (last - 1) / factor + 1;
        parallelRows(lastOut - firstOut, [&](int outBegin, int outEnd) {
            for (int outY = firstOut + outBegin; outY < firstOut + outEnd; ++outY) {
                const int y0 = std::max(first, outY * factor);
                const int y1 = std::min(last, (outY + 1) * factor);
                double *row = sums.data() + size_t(outY) * size_t(reducedWidth) * 4;
                for (int y = y0; y < y1; ++y) {
                    const float *source = band + size_t(y - first) * size_t(width) * size_t(channels);
                    for (int x = 0; x < width; ++x, source += channels) {
                        double *sum = row + size_t(x / factor) * 4;
                        const float r = source[red], g = source[green], b = source[blue];
                        const float a = alpha >= 0 ? source[alpha] : 1.f;
                        sum[0] += std::isfinite(r) ? r : 0.f;
                        sum[1] += std::isfinite(g) ? g : 0.f;
                        sum[2] += std::isfinite(b) ? b : 0.f;
                        sum[3] += std::isfinite(a) ? a : 0.f;
                    }
                }
            }
        }, 1);
        return true;
    }, true, error);
    if (!ok)
        return false;

    rgba->resize(sums.size());
    for (int outY = 0; outY < reducedHeight; ++outY) {
        const int rows = std::min(height, (outY + 1) * factor) - outY * factor;
        for (int outX = 0; outX < reducedWidth; ++outX) {
            const int columns = std::min(width, (outX + 1) * factor) - outX * factor;
            const double scale = 1.0 / (double(rows) * columns);
            const size_t index = (size_t(outY) * size_t(reducedWidth) + size_t(outX)) * 4;
            for (int c = 0; c < 4; ++c)
                (*rgba)[index + size_t(c)] = float(sums[index + size_t(c)] * scale);
        }
    }
    *outWidth = reducedWidth;
    *outHeight = reducedHeight;
    return true;
}

bool readableToTheEnd(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return false;
    constexpr qint64 Portion = 1024 * 1024;
    const std::unique_ptr<char[]> bytes(new char[size_t(Portion)]);
    qint64 total = 0;
    while (true) {
        const qint64 count = file.read(bytes.get(), Portion);
        if (count < 0)
            return false;
        if (count == 0)
            break;
        total += count;
    }
    return total >= file.size() && file.error() == QFileDevice::NoError;
}

ReadError interruptedError()
{
    return {"interrupted", "读到一半中断了，文件所在的位置可能断开过"};
}

} // namespace hdr
