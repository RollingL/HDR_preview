#include "pixel_math.h"
#include "parallel.h"
#include <algorithm>
#include <cmath>
#include <mutex>

namespace hdr {

namespace {

float finiteOrZero(float value)
{
    return std::isfinite(value) ? value : 0.f;
}

} // namespace

double exposureGain(double ev)
{
    return std::exp2(std::clamp(ev, MinExposure, MaxExposure));
}

double displayValue(double linear, ToneMapping mapping)
{
    double value = std::max(0.0, linear);
    value = mapping == ToneMapping::Reinhard ? value / (1.0 + value) : std::min(1.0, value);
    return value <= 0.0031308 ? 12.92 * value : 1.055 * std::pow(value, 1.0 / 2.4) - 0.055;
}

QImage toneMapImage(const float *rgba, int width, int height, double ev, ToneMapping mapping)
{
    if (!rgba || width <= 0 || height <= 0)
        return {};
    QImage image(width, height, QImage::Format_RGBA8888);
    if (image.isNull())
        return {};
    const double gain = exposureGain(ev);
    parallelRows(height, [&](int first, int last) {
        for (int y = first; y < last; ++y) {
            const float *source = rgba + qsizetype(y) * width * 4;
            uchar *target = image.scanLine(y);
            for (int x = 0; x < width; ++x, source += 4, target += 4) {
                const float alpha = std::clamp(finiteOrZero(source[3]), 0.f, 1.f);
                const float alphaForDivision = finiteOrZero(source[3]);
                for (int c = 0; c < 3; ++c) {
                    const double straight = alphaForDivision > 0.f ? finiteOrZero(source[c]) / alphaForDivision : 0.0;
                    target[c] = uchar(std::lround(displayValue(straight * gain, mapping) * 255.0));
                }
                target[3] = uchar(std::lround(alpha * 255.f));
            }
        }
    });
    return image;
}

double autoExposure(const float *rgba, int width, int height)
{
    if (!rgba || width <= 0 || height <= 0)
        return 0.0;
    // About four million samples are plenty for a stable mean.
    const qint64 pixels = qint64(width) * height;
    const int step = int(std::max<qint64>(1, std::llround(std::sqrt(double(pixels) / 4.0e6))));
    double sum = 0.0;
    qint64 count = 0;
    std::mutex mutex;
    parallelRows((height + step - 1) / step, [&](int first, int last) {
        double localSum = 0.0;
        qint64 localCount = 0;
        for (int row = first; row < last; ++row) {
            const float *source = rgba + qsizetype(row) * step * width * 4;
            for (int x = 0; x < width; x += step) {
                const float *pixel = source + qsizetype(x) * 4;
                const float alpha = finiteOrZero(pixel[3]);
                if (alpha <= 0.f)
                    continue;
                const double luminance = (0.2126 * std::max(0.f, finiteOrZero(pixel[0]))
                                          + 0.7152 * std::max(0.f, finiteOrZero(pixel[1]))
                                          + 0.0722 * std::max(0.f, finiteOrZero(pixel[2]))) / alpha;
                localSum += std::log(std::max(luminance, 1e-6));
                ++localCount;
            }
        }
        const std::lock_guard lock(mutex);
        sum += localSum;
        count += localCount;
    });
    if (count == 0)
        return 0.0;
    return std::clamp(std::log2(0.18 / std::exp(sum / double(count))), MinExposure, MaxExposure);
}

} // namespace hdr
