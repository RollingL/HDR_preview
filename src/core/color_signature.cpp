#include "color_signature.h"
#include <QStringList>
#include <array>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace hdr {

namespace {

struct Lab {
    float l = 0, a = 0, b = 0;
};

float toLinear(float value)
{
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

float toDisplay(float value)
{
    value = std::clamp(value, 0.0f, 1.0f);
    return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
}

// sRGB (0..1, display-encoded) to OKLab, after Björn Ottosson.
Lab toLab(float red, float green, float blue)
{
    const float r = toLinear(red), g = toLinear(green), b = toLinear(blue);
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
            1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
            0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s};
}

Lab toLab(const QColor &color)
{
    return toLab(color.redF(), color.greenF(), color.blueF());
}

// Lightness counts half: a darker or lighter version of the picked colour is
// still "that colour" to someone looking for it.
float distance(const Lab &left, const Lab &right)
{
    const float l = 0.5f * (left.l - right.l), a = left.a - right.a, b = left.b - right.b;
    return std::sqrt(l * l + a * a + b * b);
}

struct Sample {
    Lab lab;
    float weight = 0;
};

// Colours closer than this are one colour.
constexpr float MergeDistance = 0.03f;
// Smaller shares are noise.
constexpr float MinimumWeight = 0.02f;
// How far a swatch may be from the target and still count as matching.
constexpr float MatchWidth = 0.12f;

} // namespace

QColor ColorSwatch::color() const
{
    const float l = lightness + 0.3963377774f * a + 0.2158037573f * b;
    const float m = lightness - 0.1055613458f * a - 0.0638541728f * b;
    const float s = lightness - 0.0894841775f * a - 1.2914855480f * b;
    const float l3 = l * l * l, m3 = m * m * m, s3 = s * s * s;
    return QColor::fromRgbF(toDisplay(4.0767416621f * l3 - 3.3077115913f * m3 + 0.2309699292f * s3),
                            toDisplay(-1.2684380046f * l3 + 2.6097574011f * m3 - 0.3413193965f * s3),
                            toDisplay(-0.0041960863f * l3 - 0.7034186147f * m3 + 1.7076147010f * s3));
}

ColorSignature colorSignature(const QImage &thumbnail)
{
    if (thumbnail.isNull())
        return {};
    // Small enough to be quick, large enough to keep every sizeable area.
    const QImage image = thumbnail.scaled(64, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_RGB32);
    const double aspect = double(thumbnail.width()) / qMax(1, thumbnail.height());
    const bool panorama = aspect > 1.9 && aspect < 2.1;

    QVector<Sample> samples;
    samples.reserve(image.width() * image.height());
    double total = 0;
    for (int y = 0; y < image.height(); ++y) {
        // Rows near the poles of a panorama cover little of the sphere.
        const double latitude = ((y + 0.5) / image.height() - 0.5) * std::numbers::pi;
        const float weight = panorama ? float(std::cos(latitude)) : 1.0f;
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            samples.append({toLab(qRed(line[x]) / 255.0f, qGreen(line[x]) / 255.0f, qBlue(line[x]) / 255.0f), weight});
            total += weight;
        }
    }
    if (samples.isEmpty() || total <= 0)
        return {};

    // Starting points: the average colour, then each time the sample farthest
    // from all chosen so far. No randomness, so a picture always gives the
    // same signature.
    std::array<Lab, MaximumSwatches> centres;
    Lab mean;
    for (const Sample &sample : std::as_const(samples)) {
        mean.l += sample.lab.l * sample.weight;
        mean.a += sample.lab.a * sample.weight;
        mean.b += sample.lab.b * sample.weight;
    }
    centres[0] = {float(mean.l / total), float(mean.a / total), float(mean.b / total)};
    QVector<float> nearest(samples.size(), 1e9f);
    for (int centre = 1; centre < MaximumSwatches; ++centre) {
        int farthest = 0;
        for (int index = 0; index < samples.size(); ++index) {
            nearest[index] = std::min(nearest[index], distance(samples[index].lab, centres[centre - 1]));
            if (nearest[index] > nearest[farthest])
                farthest = index;
        }
        centres[centre] = samples[farthest].lab;
    }

    std::array<double, MaximumSwatches> weights{};
    for (int round = 0; round < 12; ++round) {
        std::array<double, MaximumSwatches> l{}, a{}, b{};
        weights.fill(0);
        for (const Sample &sample : std::as_const(samples)) {
            int best = 0;
            float bestDistance = 1e9f;
            for (int centre = 0; centre < MaximumSwatches; ++centre) {
                const float d = distance(sample.lab, centres[centre]);
                if (d < bestDistance) {
                    bestDistance = d;
                    best = centre;
                }
            }
            l[best] += sample.lab.l * sample.weight;
            a[best] += sample.lab.a * sample.weight;
            b[best] += sample.lab.b * sample.weight;
            weights[best] += sample.weight;
        }
        for (int centre = 0; centre < MaximumSwatches; ++centre) {
            if (weights[centre] > 0)
                centres[centre] = {float(l[centre] / weights[centre]), float(a[centre] / weights[centre]),
                                   float(b[centre] / weights[centre])};
        }
    }

    // Merge what ended up as the same colour, drop the crumbs.
    ColorSignature signature;
    for (int centre = 0; centre < MaximumSwatches; ++centre) {
        const float weight = float(weights[centre] / total);
        if (weight <= 0)
            continue;
        bool merged = false;
        for (ColorSwatch &swatch : signature) {
            if (distance({swatch.lightness, swatch.a, swatch.b}, centres[centre]) >= MergeDistance)
                continue;
            const float sum = swatch.weight + weight;
            swatch.lightness = (swatch.lightness * swatch.weight + centres[centre].l * weight) / sum;
            swatch.a = (swatch.a * swatch.weight + centres[centre].a * weight) / sum;
            swatch.b = (swatch.b * swatch.weight + centres[centre].b * weight) / sum;
            swatch.weight = sum;
            merged = true;
            break;
        }
        if (!merged)
            signature.append({centres[centre].l, centres[centre].a, centres[centre].b, weight});
    }
    signature.removeIf([&](const ColorSwatch &swatch) { return swatch.weight < MinimumWeight && signature.size() > 1; });
    std::sort(signature.begin(), signature.end(),
              [](const ColorSwatch &left, const ColorSwatch &right) { return left.weight > right.weight; });
    float kept = 0;
    for (const ColorSwatch &swatch : std::as_const(signature))
        kept += swatch.weight;
    for (ColorSwatch &swatch : signature)
        swatch.weight /= kept;
    return signature;
}

QString encodeSignature(const ColorSignature &signature)
{
    QStringList parts;
    for (const ColorSwatch &swatch : signature) {
        parts.append(QString("%1,%2,%3,%4")
                         .arg(swatch.lightness, 0, 'f', 4)
                         .arg(swatch.a, 0, 'f', 4)
                         .arg(swatch.b, 0, 'f', 4)
                         .arg(swatch.weight, 0, 'f', 4));
    }
    return parts.join(';');
}

ColorSignature decodeSignature(const QString &text)
{
    ColorSignature signature;
    if (text.isEmpty())
        return signature;
    for (const QString &part : text.split(';')) {
        const QStringList numbers = part.split(',');
        if (numbers.size() != 4 || signature.size() >= MaximumSwatches)
            return {};
        bool ok[4] = {};
        const ColorSwatch swatch{numbers[0].toFloat(&ok[0]), numbers[1].toFloat(&ok[1]), numbers[2].toFloat(&ok[2]),
                                 numbers[3].toFloat(&ok[3])};
        if (!ok[0] || !ok[1] || !ok[2] || !ok[3] || !std::isfinite(swatch.lightness) || !std::isfinite(swatch.a)
            || !std::isfinite(swatch.b) || !(swatch.weight > 0) || swatch.weight > 1.001f)
            return {};
        signature.append(swatch);
    }
    return signature;
}

// One conversion for the entire gallery, including when dragging the picker.
ColorMatcher::ColorMatcher(const QColor &target)
{
    const Lab lab = toLab(target);
    l_ = lab.l;
    a_ = lab.a;
    b_ = lab.b;
}

double ColorMatcher::score(const ColorSignature &signature) const
{
    if (signature.isEmpty())
        return -1;
    const Lab wanted{l_, a_, b_};
    // Share times closeness, summed over the swatches, and nothing else: a
    // large area of a similar colour beats a speck of the exact one.
    double match = 0;
    for (const ColorSwatch &swatch : signature) {
        const float d = distance({swatch.lightness, swatch.a, swatch.b}, wanted);
        match += swatch.weight * std::exp(-double(d) * d / (MatchWidth * MatchWidth));
    }
    return match;
}

} // namespace hdr
