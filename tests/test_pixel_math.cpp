#include "panorama_math.h"
#include "pixel_math.h"
#include <QtTest>
#include <limits>

using namespace hdr;

class PixelMathTest : public QObject {
    Q_OBJECT
private slots:
    void exposureGainIsPowerOfTwoAndClamped()
    {
        QCOMPARE(exposureGain(0), 1.0);
        QCOMPARE(exposureGain(3), 8.0);
        QCOMPARE(exposureGain(-2), 0.25);
        QCOMPARE(exposureGain(99), exposureGain(MaxExposure));
    }

    void displayValueMatchesSrgb()
    {
        QCOMPARE(displayValue(0, ToneMapping::Linear), 0.0);
        QCOMPARE(displayValue(1, ToneMapping::Linear), 1.0);
        QCOMPARE(displayValue(50, ToneMapping::Linear), 1.0);
        QCOMPARE(displayValue(-3, ToneMapping::Linear), 0.0);
        // 18% grey encodes to about 46% in sRGB.
        QVERIFY(qAbs(displayValue(0.18, ToneMapping::Linear) - 0.4614) < 0.001);
        // Reinhard maps 1.0 to one half before encoding and never reaches white.
        QVERIFY(qAbs(displayValue(1, ToneMapping::Reinhard) - displayValue(0.5, ToneMapping::Linear)) < 1e-9);
        QVERIFY(displayValue(1e6, ToneMapping::Reinhard) < 1.0);
    }

    void toneMapImageHandlesAlphaAndBadValues()
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        // Premultiplied pixels: opaque white, half-transparent white, transparent, NaN/Inf.
        const float pixels[] = {1, 1, 1, 1, 0.5f, 0.5f, 0.5f, 0.5f, 0, 0, 0, 0, nan, inf, -1, 1};
        const QImage image = toneMapImage(pixels, 4, 1, 0, ToneMapping::Linear);
        QCOMPARE(image.size(), QSize(4, 1));
        QCOMPARE(image.pixelColor(0, 0), QColor(255, 255, 255, 255));
        QCOMPARE(image.pixelColor(1, 0), QColor(255, 255, 255, 128));
        QCOMPARE(image.pixelColor(2, 0).alpha(), 0);
        QCOMPARE(image.pixelColor(3, 0), QColor(0, 0, 0, 255));
        QVERIFY(toneMapImage(nullptr, 4, 1, 0, ToneMapping::Linear).isNull());
    }

    void autoExposureBringsMeanToMiddleGrey()
    {
        std::vector<float> pixels(64 * 64 * 4);
        for (size_t i = 0; i < pixels.size(); i += 4) {
            pixels[i] = pixels[i + 1] = pixels[i + 2] = 0.72f; // two stops above 18% grey
            pixels[i + 3] = 1.f;
        }
        QVERIFY(qAbs(autoExposure(pixels.data(), 64, 64) + 2.0) < 0.01);

        // Fully transparent pixels do not count.
        for (size_t i = 0; i < pixels.size() / 2; i += 4)
            pixels[i] = pixels[i + 1] = pixels[i + 2] = pixels[i + 3] = 0.f;
        QVERIFY(qAbs(autoExposure(pixels.data(), 64, 64) + 2.0) < 0.01);
        QCOMPARE(autoExposure(nullptr, 0, 0), 0.0);
    }

    void panoramaCentreAndWrap()
    {
        const QPointF centre = panorama::uv(0, 0, 2, 0, 0, 75);
        QVERIFY(qAbs(centre.x() - 0.5) < 1e-9);
        QVERIFY(qAbs(centre.y() - 0.5) < 1e-9);
        const QPointF right = panorama::uv(0, 0, 2, 90, 0, 75);
        QVERIFY(qAbs(right.x() - 0.75) < 1e-9);
        const QPointF up = panorama::uv(0, 0, 2, 0, 45, 75);
        QVERIFY(qAbs(up.y() - 0.25) < 1e-9);
        QCOMPARE(panorama::wrapYaw(190), -170.0);
        QCOMPARE(panorama::clampPitch(120), 89.5);
        QCOMPARE(panorama::clampFov(5), 30.0);
    }
};

QTEST_APPLESS_MAIN(PixelMathTest)
#include "test_pixel_math.moc"
