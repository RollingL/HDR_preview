#pragma once
#include <QByteArray>
#include <QSize>
#include <memory>
#include <vector>

// Turns decoded float pixels into data a GPU texture can take directly.
namespace hdr {

enum class TexelFormat {
    Half, // 16-bit float per channel: half the memory, enough for values up to 65504
    Float // 32-bit float per channel: needed for extremely bright pixels (e.g. the sun)
};

struct GpuImage {
    QSize size;            // size of `texels`
    QSize sourceSize;      // size of the file's image; larger than `size` when reduced
    TexelFormat format = TexelFormat::Half;
    QByteArray texels;     // premultiplied linear RGBA, row by row from the top

    int bytesPerPixel() const { return format == TexelFormat::Half ? 8 : 16; }
    bool reduced() const { return size != sourceSize; }
};

inline constexpr float MaxHalf = 65504.f;

// Half unless some finite channel value does not fit.
TexelFormat chooseTexelFormat(const float *rgba, int width, int height);

// Area-averages factor x factor blocks. Edge blocks average the pixels they have.
std::vector<float> downsample(const float *rgba, int width, int height, int factor, QSize *resultSize);

// Smallest whole factor that makes the image fit in maximumEdge on both sides.
int reductionFactor(int width, int height, int maximumEdge);

// Replaces NaN/Inf with 0 and packs the pixels in the chosen format.
QByteArray packTexels(const float *rgba, int width, int height, TexelFormat format);

// Complete pipeline: reduce to fit maximumEdge if necessary, choose the format, pack.
std::shared_ptr<GpuImage> makeGpuImage(const float *rgba, int width, int height, int maximumEdge);

} // namespace hdr
