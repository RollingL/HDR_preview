#include "light_probe.h"
#include <QtTest>
#include <cmath>

using namespace hdr;

class LightProbeTest : public QObject {
    Q_OBJECT

    static std::vector<float> filled(int width, int height, float value)
    {
        std::vector<float> pixels(size_t(width) * height * 4, value);
        return pixels;
    }

private slots:
    void storedValuesDecodeBack()
    {
        for (float value : {0.001f, 0.01f, 0.18f, 1.f, 4.f, 30.f, 128.f, 512.f, 8000.f, 60000.f}) {
            const float back = decodeProbeValue(encodeProbeValue(value));
            QVERIFY2(std::abs(back - value) / value < 0.01, qPrintable(QString::number(value)));
        }
        // Two strong lights of different strength must stay different.
        QVERIFY(encodeProbeValue(128.f) < encodeProbeValue(512.f));
        QCOMPARE(encodeProbeValue(-1.f), quint16(0));
        QCOMPARE(encodeProbeValue(std::nanf("")), quint16(0));
        QVERIFY(std::isfinite(decodeProbeValue(65535)));
        QCOMPARE(encodeProbeValue(1e9f), quint16(65535)); // brighter than the range: clamps
    }

    void directionsFollowTheImage()
    {
        double d[3];
        latLongDirection(0.5, 0.5, d); // centre of the image: straight ahead
        QVERIFY(std::abs(d[0]) < 1e-9 && std::abs(d[1]) < 1e-9 && std::abs(d[2] + 1) < 1e-9);
        latLongDirection(0.75, 0.5, d); // a quarter turn to the right
        QVERIFY(std::abs(d[0] - 1) < 1e-9);
        latLongDirection(0.5, 0.0, d); // top edge: straight up
        QVERIFY(std::abs(d[1] - 1) < 1e-9);
    }

    void averagingKeepsTheEnergyOfASmallBrightSpot()
    {
        auto pixels = filled(512, 256, 0.f);
        pixels[(size_t(100) * 512 + 300) * 4] = 5120.f; // one very bright red pixel
        const auto reduced = averageDown(pixels.data(), 512, 256, 64, 32);
        double sum = 0;
        for (size_t i = 0; i < reduced.size(); i += 3)
            sum += reduced[i];
        // 5120 spread over an 8 x 8 block is 80 in one reduced pixel.
        QVERIFY(std::abs(sum - 80.0) < 1e-3);
    }

    void evenLightGivesTheSameLightEverywhere()
    {
        // Under a uniform sky of brightness 1 a white matte surface looks 1, whichever way it faces.
        std::vector<float> sky(64 * 32 * 3, 1.f);
        const auto map = irradianceMap(sky.data(), 64, 32, 32);
        for (float value : map)
            QVERIFY2(std::abs(value - 1.f) < 0.01f, qPrintable(QString::number(value)));
    }

    void lightFromAboveLeavesTheUndersideDark()
    {
        std::vector<float> sky(64 * 32 * 3, 0.f);
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 64; ++x)
                sky[(size_t(y) * 64 + x) * 3 + 1] = 10.f; // green light near the zenith
        }
        const auto map = irradianceMap(sky.data(), 64, 32, 32);
        const float up = map[(size_t(0) * 32 + 5) * 3 + 1];
        const float sideways = map[(size_t(8) * 32 + 5) * 3 + 1];
        const float down = map[(size_t(15) * 32 + 5) * 3 + 1];
        QVERIFY(up > sideways && sideways > down);
        QVERIFY(down < 1e-4f);
        QCOMPARE(map[0], 0.f); // no red anywhere
    }

    void probeHasBothPicturesAndFollowsExposure()
    {
        const auto pixels = filled(128, 64, 0.5f);
        const LightProbe plain = makeLightProbe(pixels.data(), 128, 64, 0);
        QCOMPARE(plain.environment.size(), QSize(516, 128));
        QCOMPARE(plain.irradiance.size(), QSize(68, 16));
        const float seen = decodeProbeValue(probeValue(plain.environment, 10, 64, 0));
        QVERIFY(std::abs(seen - 0.5f) < 0.03f);
        const float matte = decodeProbeValue(probeValue(plain.irradiance, 10, 8, 0));
        QVERIFY(std::abs(matte - 0.5f) < 0.03f);
        // The border columns repeat the opposite edge.
        QCOMPARE(probeValue(plain.environment, -1, 5, 1), probeValue(plain.environment, 255, 5, 1));
        QCOMPARE(probeValue(plain.environment, 256, 5, 1), probeValue(plain.environment, 0, 5, 1));
        const LightProbe brighter = makeLightProbe(pixels.data(), 128, 64, 1);
        QVERIFY(std::abs(decodeProbeValue(probeValue(brighter.environment, 10, 64, 0)) - 1.f) < 0.06f);
    }
};

QTEST_APPLESS_MAIN(LightProbeTest)
#include "test_light_probe.moc"
