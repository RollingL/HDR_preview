#include "color_signature.h"
#include <QPainter>
#include <QtTest>

using namespace hdr;

namespace {

const QColor Sky(70, 130, 220);
const QColor Grass(60, 140, 50);
const QColor Sunset(240, 140, 50);
const QColor Grey(128, 128, 128);

// A picture of horizontal bands; `shares` are the heights of the bands.
QImage bands(const QVector<QPair<QColor, double>> &shares, QSize size = QSize(256, 128))
{
    QImage image(size, QImage::Format_RGB32);
    QPainter painter(&image);
    double top = 0;
    for (const auto &[color, share] : shares) {
        painter.fillRect(QRectF(0, top * size.height(), size.width(), share * size.height() + 1), color);
        top += share;
    }
    return image;
}

int colorDifference(const QColor &left, const QColor &right)
{
    return qAbs(left.red() - right.red()) + qAbs(left.green() - right.green()) + qAbs(left.blue() - right.blue());
}

} // namespace

class ColorSignatureTest : public QObject {
    Q_OBJECT
private slots:
    void aPlainPictureHasOneColour()
    {
        const ColorSignature signature = colorSignature(bands({{Sunset, 1.0}}));
        QCOMPARE(signature.size(), 1);
        QVERIFY(qAbs(signature.first().weight - 1.0f) < 0.001f);
        QVERIFY2(colorDifference(signature.first().color(), Sunset) <= 6, "the swatch shows the picture's colour");
    }

    void skyAndGroundStaySeparate()
    {
        // The average of blue and green is neither; both must be found.
        const ColorSignature signature = colorSignature(bands({{Sky, 0.5}, {Grass, 0.5}}));
        QVERIFY(signature.size() >= 2);
        const double both = colorMatch(signature, Sky) + colorMatch(signature, Grass);
        QVERIFY(colorMatch(signature, Sky) > 0.35);
        QVERIFY(colorMatch(signature, Grass) > 0.35);
        QVERIFY(both > 4 * colorMatch(signature, Sunset));
    }

    void polesOfAPanoramaCountLess()
    {
        // The top and bottom sixths of a panorama cover only about an eighth
        // of the sphere, though they are a third of the picture.
        const QImage panorama = bands({{Sunset, 1.0 / 6}, {Sky, 4.0 / 6}, {Sunset, 1.0 / 6}});
        const ColorSignature signature = colorSignature(panorama);
        float orange = 0;
        for (const ColorSwatch &swatch : signature) {
            if (colorDifference(swatch.color(), Sunset) < 60)
                orange += swatch.weight;
        }
        QVERIFY2(orange > 0.08f && orange < 0.20f, qPrintable(QString::number(orange)));
        // The same bands in a picture that is no panorama count by their height.
        float flat = 0;
        for (const ColorSwatch &swatch : colorSignature(bands({{Sunset, 1.0 / 6}, {Sky, 4.0 / 6}, {Sunset, 1.0 / 6}}, QSize(200, 200)))) {
            if (colorDifference(swatch.color(), Sunset) < 60)
                flat += swatch.weight;
        }
        QVERIFY2(flat > 0.28f && flat < 0.40f, qPrintable(QString::number(flat)));
    }

    void closerPicturesScoreHigher()
    {
        const ColorSignature allSky = colorSignature(bands({{Sky, 1.0}}));
        const ColorSignature halfSky = colorSignature(bands({{Sky, 0.5}, {Grey, 0.5}}, QSize(200, 200)));
        const ColorSignature sunset = colorSignature(bands({{Sunset, 1.0}}));
        const ColorSignature green = colorSignature(bands({{Grass, 1.0}}));
        QVERIFY(colorMatch(allSky, Sky) > colorMatch(halfSky, Sky));
        QVERIFY(colorMatch(halfSky, Sky) > colorMatch(green, Sky));
        // Nothing blue in either: the one less far away still comes first.
        QVERIFY(colorMatch(green, Sky) > colorMatch(sunset, Sky));
        // A darker blue is still found when looking for blue.
        const ColorSignature night = colorSignature(bands({{QColor(30, 60, 120), 1.0}}));
        QVERIFY(colorMatch(night, Sky) > colorMatch(green, Sky));
        // A picture whose colours are not known comes after all others.
        QVERIFY(colorMatch({}, Sky) < colorMatch(sunset, Sky));
    }

    void theScoreIsShareTimesCloseness()
    {
        // Half the picture has exactly the colour, the other half nothing like it.
        const ColorSignature half = colorSignature(bands({{Sky, 0.5}, {Sunset, 0.5}}, QSize(200, 200)));
        QVERIFY2(qAbs(colorMatch(half, Sky) - 0.5) < 0.01, qPrintable(QString::number(colorMatch(half, Sky))));
        QVERIFY(qAbs(colorMatch(colorSignature(bands({{Sky, 1.0}})), Sky) - 1.0) < 0.01);
        // A large area of a similar colour beats a small area of the exact one:
        // how close the single closest swatch is adds nothing of its own.
        const QColor black(20, 20, 20);
        const ColorSignature dim = colorSignature(bands({{QColor(70, 70, 70), 1.0}}, QSize(200, 200)));
        const ColorSignature speck = colorSignature(bands({{black, 0.04}, {QColor(250, 250, 250), 0.96}}, QSize(200, 200)));
        QVERIFY(colorMatch(dim, black) > colorMatch(speck, black));
    }

    void theSamePictureGivesTheSameSignature()
    {
        const QImage image = bands({{Sky, 0.4}, {Grey, 0.1}, {Grass, 0.3}, {Sunset, 0.2}});
        QCOMPARE(encodeSignature(colorSignature(image)), encodeSignature(colorSignature(image)));
        QVERIFY(colorSignature(image).size() <= MaximumSwatches);
        float sum = 0;
        for (const ColorSwatch &swatch : colorSignature(image))
            sum += swatch.weight;
        QVERIFY(qAbs(sum - 1.0f) < 0.001f);
    }

    void textFormSurvivesARoundTrip()
    {
        const ColorSignature signature = colorSignature(bands({{Sky, 0.5}, {Grass, 0.3}, {Sunset, 0.2}}));
        const ColorSignature back = decodeSignature(encodeSignature(signature));
        QCOMPARE(back.size(), signature.size());
        for (int index = 0; index < back.size(); ++index) {
            QVERIFY(qAbs(back[index].lightness - signature[index].lightness) < 0.001f);
            QVERIFY(qAbs(back[index].weight - signature[index].weight) < 0.001f);
        }
        QVERIFY(decodeSignature("").isEmpty());
        QVERIFY(decodeSignature("nonsense").isEmpty());
        QVERIFY(decodeSignature("0.5,0,0").isEmpty());
        QVERIFY(decodeSignature("0.5,0,0,nan").isEmpty());
        QVERIFY(colorSignature(QImage()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(ColorSignatureTest)
#include "test_color_signature.moc"
