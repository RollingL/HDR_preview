#include "gpu_image.h"
#include "parallel.h"
#include <QFloat16>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace hdr {

TexelFormat chooseTexelFormat(const float *rgba, int width, int height)
{
    std::atomic_bool needsFloat = false;
    parallelRows(height, [&](int first, int last) {
        const float *value = rgba + qsizetype(first) * width * 4;
        const float *end = rgba + qsizetype(last) * width * 4;
        float largest = 0.f;
        for (; value < end; ++value) {
            if (std::isfinite(*value))
                largest = std::max(largest, std::abs(*value));
        }
        if (largest > MaxHalf)
            needsFloat = true;
    });
    return needsFloat ? TexelFormat::Float : TexelFormat::Half;
}

int reductionFactor(int width, int height, int maximumEdge)
{
    const int longest = std::max(width, height);
    return std::max(1, (longest + maximumEdge - 1) / std::max(1, maximumEdge));
}

std::vector<float> downsample(const float *rgba, int width, int height, int factor, QSize *resultSize)
{
    factor = std::max(1, factor);
    const int outWidth = (width + factor - 1) / factor;
    const int outHeight = (height + factor - 1) / factor;
    if (resultSize)
        *resultSize = QSize(outWidth, outHeight);
    std::vector<float> result(size_t(outWidth) * outHeight * 4);
    parallelRows(outHeight, [&](int first, int last) {
        std::vector<double> sums(size_t(outWidth) * 4);
        for (int outY = first; outY < last; ++outY) {
            std::fill(sums.begin(), sums.end(), 0.0);
            const int y0 = outY * factor;
            const int y1 = std::min(height, y0 + factor);
            for (int y = y0; y < y1; ++y) {
                const float *source = rgba + qsizetype(y) * width * 4;
                for (int x = 0; x < width; ++x, source += 4) {
                    double *sum = sums.data() + size_t(x / factor) * 4;
                    for (int c = 0; c < 4; ++c)
                        sum[c] += std::isfinite(source[c]) ? source[c] : 0.f;
                }
            }
            float *target = result.data() + size_t(outY) * outWidth * 4;
            for (int outX = 0; outX < outWidth; ++outX) {
                const int columns = std::min(width, (outX + 1) * factor) - outX * factor;
                const double scale = 1.0 / (double(columns) * (y1 - y0));
                for (int c = 0; c < 4; ++c)
                    target[outX * 4 + c] = float(sums[size_t(outX) * 4 + c] * scale);
            }
        }
    }, 1);
    return result;
}

void packValues(const float *values, qsizetype count, TexelFormat format, char *target)
{
    const float limit = format == TexelFormat::Half ? MaxHalf : std::numeric_limits<float>::max();
    float clean[1024];
    for (qsizetype done = 0; done < count;) {
        const qsizetype chunk = std::min<qsizetype>(count - done, 1024);
        for (qsizetype i = 0; i < chunk; ++i) {
            const float value = values[done + i];
            clean[i] = std::isfinite(value) ? std::clamp(value, -limit, limit) : 0.f;
        }
        if (format == TexelFormat::Half) {
            qFloatToFloat16(reinterpret_cast<qfloat16 *>(target + done * 2), clean, chunk);
        } else {
            std::memcpy(target + done * 4, clean, size_t(chunk) * sizeof(float));
        }
        done += chunk;
    }
}

QByteArray packTexels(const float *rgba, int width, int height, TexelFormat format)
{
    const qsizetype rowValues = qsizetype(width) * 4;
    const int valueBytes = format == TexelFormat::Half ? 2 : 4;
    QByteArray texels(rowValues * height * valueBytes, Qt::Uninitialized);
    char *out = texels.data();
    parallelRows(height, [&](int first, int last) {
        for (int y = first; y < last; ++y)
            packValues(rgba + rowValues * y, rowValues, format, out + rowValues * y * valueBytes);
    });
    return texels;
}

std::shared_ptr<GpuImage> makeGpuImage(const float *rgba, int width, int height, int maximumEdge)
{
    auto image = std::make_shared<GpuImage>();
    image->sourceSize = QSize(width, height);
    const int factor = reductionFactor(width, height, maximumEdge);
    if (factor > 1) {
        QSize reduced;
        const auto pixels = downsample(rgba, width, height, factor, &reduced);
        image->size = reduced;
        image->format = chooseTexelFormat(pixels.data(), reduced.width(), reduced.height());
        image->texels = packTexels(pixels.data(), reduced.width(), reduced.height(), image->format);
    } else {
        image->size = image->sourceSize;
        image->format = chooseTexelFormat(rgba, width, height);
        image->texels = packTexels(rgba, width, height, image->format);
    }
    return image;
}

} // namespace hdr
