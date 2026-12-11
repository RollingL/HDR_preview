#include "gpu_image.h"
#include <QFloat16>
#include <QtTest>
#include <limits>

using namespace hdr;

class GpuImageTest : public QObject {
    Q_OBJECT
private slots:
    void halfIsChosenUnlessValuesAreTooBright()
    {
        std::vector<float> pixels(8 * 4 * 4, 1.f);
        QCOMPARE(chooseTexelFormat(pixels.data(), 8, 4), TexelFormat::Half);
        pixels[17] = 70000.f; // brighter than a half float can store
        QCOMPARE(chooseTexelFormat(pixels.data(), 8, 4), TexelFormat::Float);
        pixels[17] = std::numeric_limits<float>::infinity(); // bad values do not force 32-bit
        QCOMPARE(chooseTexelFormat(pixels.data(), 8, 4), TexelFormat::Half);
    }

    void reductionFactorFitsTheLongestEdge()
    {
        QCOMPARE(reductionFactor(4096, 2048, 16384), 1);
        QCOMPARE(reductionFactor(32768, 16384, 16384), 2);
        QCOMPARE(reductionFactor(16385, 100, 16384), 2);
        QCOMPARE(reductionFactor(8192, 4096, 2048), 4);
    }

    void downsampleAveragesBlocksIncludingPartialEdges()
    {
        // 3 x 2 image, one channel pattern: values 1..6 in red.
        std::vector<float> pixels(3 * 2 * 4, 0.f);
        for (int i = 0; i < 6; ++i) {
            pixels[size_t(i) * 4] = float(i + 1);
            pixels[size_t(i) * 4 + 3] = 1.f;
        }
        QSize size;
        const auto reduced = downsample(pixels.data(), 3, 2, 2, &size);
        QCOMPARE(size, QSize(2, 1));
        QCOMPARE(reduced[0], (1.f + 2.f + 4.f + 5.f) / 4.f); // full 2x2 block
        QCOMPARE(reduced[4], (3.f + 6.f) / 2.f);             // edge block has one column
        QCOMPARE(reduced[3], 1.f);
    }

    void packCleansBadValuesAndConvertsToHalf()
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float pixels[] = {0.5f, nan, 100000.f, 1.f};
        const QByteArray half = packTexels(pixels, 1, 1, TexelFormat::Half);
        QCOMPARE(half.size(), 8);
        const auto *values = reinterpret_cast<const qfloat16 *>(half.constData());
        QCOMPARE(float(values[0]), 0.5f);
        QCOMPARE(float(values[1]), 0.f);
        QCOMPARE(float(values[2]), MaxHalf);
        QCOMPARE(float(values[3]), 1.f);

        const QByteArray full = packTexels(pixels, 1, 1, TexelFormat::Float);
        QCOMPARE(full.size(), 16);
        const auto *floats = reinterpret_cast<const float *>(full.constData());
        QCOMPARE(floats[1], 0.f);
        QCOMPARE(floats[2], 100000.f);
    }

    void makeGpuImageReducesOversizedImages()
    {
        std::vector<float> pixels(64 * 32 * 4, 0.25f);
        auto image = makeGpuImage(pixels.data(), 64, 32, 16);
        QCOMPARE(image->sourceSize, QSize(64, 32));
        QCOMPARE(image->size, QSize(16, 8));
        QVERIFY(image->reduced());
        QCOMPARE(image->texels.size(), 16 * 8 * image->bytesPerPixel());

        image = makeGpuImage(pixels.data(), 64, 32, 4096);
        QVERIFY(!image->reduced());
        QCOMPARE(image->format, TexelFormat::Half);
    }

    void tilesCoverTheImageWithWrappedBorders()
    {
        // 10 x 6 image, value = x + 100 * y in red.
        const int width = 10, height = 6;
        std::vector<float> pixels(size_t(width) * height * 4, 1.f);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x)
                pixels[(size_t(y) * width + x) * 4] = float(x + 100 * y);
        }
        const TileSet plan = planTiles(width, height, 4);
        QCOMPARE(plan.columns, 3);
        QCOMPARE(plan.rows, 2);
        QCOMPARE(plan.tileSize, QSize(4, 3));

        const auto tiles = makeTileSet(pixels.data(), width, height, 4);
        QCOMPARE(tiles->layerCount(), 6);
        QCOMPARE(tiles->layerSize(), QSize(6, 5));
        QCOMPARE(tiles->format, TexelFormat::Half);
        const auto red = [&](int layer, int x, int y) {
            const auto *values = reinterpret_cast<const qfloat16 *>(tiles->layers[size_t(layer)].constData());
            return float(values[(y * 6 + x) * 4]);
        };
        // Layer 0 holds image columns 0..3 and rows 0..2 at offset 1,1.
        QCOMPARE(red(0, 1, 1), 0.f);
        QCOMPARE(red(0, 4, 3), 3.f + 200.f);
        QCOMPARE(red(0, 5, 1), 4.f);         // right border: the neighbour's first column
        QCOMPARE(red(0, 0, 1), 9.f);         // left border wraps to the last column
        QCOMPARE(red(0, 1, 0), 0.f);         // top border repeats the first row
        QCOMPARE(red(0, 1, 4), 300.f);       // bottom border: the next row
        // Layer 5 (column 2, row 1) holds columns 8..9, rows 3..5.
        QCOMPARE(red(5, 1, 1), 8.f + 300.f);
        QCOMPARE(red(5, 2, 3), 9.f + 500.f);
        QCOMPARE(red(5, 3, 1), 0.f + 300.f); // one past the image wraps to column 0
        QCOMPARE(red(5, 2, 4), 9.f + 500.f); // below the image repeats the last row
    }

    void cancelledTilingStopsEarly()
    {
        std::vector<float> pixels(64 * 32 * 4, 1.f);
        std::atomic_bool cancelled{true};
        QVERIFY(!makeTileSet(pixels.data(), 64, 32, 4, &cancelled));
        cancelled = false;
        QVERIFY(makeTileSet(pixels.data(), 64, 32, 4, &cancelled));
    }
};

QTEST_APPLESS_MAIN(GpuImageTest)
#include "test_gpu_image.moc"
