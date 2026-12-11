#include "gpu_image.h"
#include "parallel.h"
#include <algorithm>
#include <cstring>

namespace hdr {

TileSet planTiles(int width, int height, int maximumTileEdge)
{
    TileSet plan;
    plan.sourceSize = QSize(width, height);
    const int edge = std::max(1, maximumTileEdge);
    plan.columns = (width + edge - 1) / edge;
    plan.rows = (height + edge - 1) / edge;
    // Equal pieces waste less memory than full-size pieces plus a sliver.
    plan.tileSize = QSize((width + plan.columns - 1) / plan.columns, (height + plan.rows - 1) / plan.rows);
    return plan;
}

std::shared_ptr<TileSet> makeTileSet(const float *rgba, int width, int height, int maximumTileEdge,
                                     const std::atomic_bool *cancelled)
{
    auto tiles = std::make_shared<TileSet>(planTiles(width, height, maximumTileEdge));
    tiles->format = chooseTexelFormat(rgba, width, height);
    const QSize layer = tiles->layerSize();
    const int valueBytes = tiles->format == TexelFormat::Half ? 2 : 4;
    const qsizetype rowValues = qsizetype(layer.width()) * 4;
    tiles->layers.resize(size_t(tiles->layerCount()));

    for (int index = 0; index < tiles->layerCount(); ++index) {
        if (cancelled && cancelled->load(std::memory_order_relaxed))
            return nullptr;
        const int originX = (index % tiles->columns) * tiles->tileSize.width() - 1;
        const int originY = (index / tiles->columns) * tiles->tileSize.height() - 1;
        QByteArray &texels = tiles->layers[size_t(index)];
        texels.resize(rowValues * layer.height() * valueBytes);
        char *out = texels.data();
        // The part of a layer row that maps to consecutive image pixels.
        const int firstInside = std::max(0, -originX);
        const int endInside = std::min(layer.width(), width - originX);
        parallelRows(layer.height(), [&](int first, int last) {
            std::vector<float> row(static_cast<size_t>(rowValues));
            for (int y = first; y < last; ++y) {
                const float *source = rgba + qsizetype(std::clamp(originY + y, 0, height - 1)) * width * 4;
                std::memcpy(row.data() + size_t(firstInside) * 4, source + qsizetype(originX + firstInside) * 4,
                            size_t(endInside - firstInside) * 4 * sizeof(float));
                for (int x = 0; x < layer.width(); ++x) {
                    if (x >= firstInside && x < endInside)
                        continue;
                    // One step outside wraps around; padding further right repeats the edge.
                    const int imageX = originX + x;
                    const int wrapped = imageX < 0 ? width - 1 : imageX == width ? 0 : width - 1;
                    std::memcpy(row.data() + size_t(x) * 4, source + qsizetype(wrapped) * 4, 4 * sizeof(float));
                }
                packValues(row.data(), rowValues, tiles->format, out + rowValues * y * valueBytes);
            }
        });
    }
    return tiles;
}

} // namespace hdr
