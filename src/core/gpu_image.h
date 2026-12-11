#pragma once
#include <QByteArray>
#include <QSize>
#include <atomic>
#include <memory>
#include <vector>

// Turns decoded float pixels into data a GPU texture can take directly.
namespace hdr {

enum class TexelFormat {
    Half, // 16-bit float per channel: half the memory, enough for values up to 65504
    Float // 32-bit float per channel: needed for extremely bright pixels (e.g. the sun)
};

// A large image cut into equally sized pieces that each fit in one texture
// layer. Every piece carries a one-texel border copied from its neighbours
// (wrapping around horizontally, as a panorama does), so that smooth sampling
// across piece boundaries gives exactly the same result as one big texture.
struct TileSet {
    QSize sourceSize;
    int columns = 0;
    int rows = 0;
    QSize tileSize;        // pixels of image per tile, without the border
    int overviewFactor = 1; // how much the accompanying overview image was reduced
    TexelFormat format = TexelFormat::Half;
    std::vector<QByteArray> layers; // row-major: layer = row * columns + column

    QSize layerSize() const { return tileSize + QSize(2, 2); }
    int layerCount() const { return columns * rows; }
    int bytesPerPixel() const { return format == TexelFormat::Half ? 8 : 16; }
};

struct GpuImage {
    QSize size;            // size of `texels`
    QSize sourceSize;      // size of the file's image; larger than `size` when reduced
    TexelFormat format = TexelFormat::Half;
    QByteArray texels;     // premultiplied linear RGBA, row by row from the top
    // Full-resolution pieces, present when `texels` had to be reduced and the
    // graphics device can show pieces. `texels` then serves zoomed-out views.
    std::shared_ptr<TileSet> tiles;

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

// Cleans (NaN/Inf to 0, clamps to the format's range) and packs `count` values.
void packValues(const float *values, qsizetype count, TexelFormat format, char *target);

// Decides how to cut an image so no piece exceeds maximumTileEdge. Sets
// columns, rows and tileSize only.
TileSet planTiles(int width, int height, int maximumTileEdge);

// Cuts the image into pieces at full resolution.
// Returns nothing when `cancelled` turns true; that is checked before every piece.
std::shared_ptr<TileSet> makeTileSet(const float *rgba, int width, int height, int maximumTileEdge,
                                     const std::atomic_bool *cancelled = nullptr);

// Complete pipeline: reduce to fit maximumEdge if necessary, choose the format, pack.
std::shared_ptr<GpuImage> makeGpuImage(const float *rgba, int width, int height, int maximumEdge);

} // namespace hdr
