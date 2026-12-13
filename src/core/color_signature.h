#pragma once
#include <QColor>
#include <QImage>
#include <QString>
#include <QVector>

// The few colours that make up a picture, used to order the library by how
// close each image is to a colour the user picked.
namespace hdr {

// One dominant colour in OKLab (a space where equal distances look about
// equally different to the eye) and the share of the picture it covers.
struct ColorSwatch {
    float lightness = 0; // 0 black .. 1 white
    float a = 0;         // green .. red
    float b = 0;         // blue .. yellow
    float weight = 0;    // 0 .. 1; the weights of a signature add up to 1

    QColor color() const;
};

// Up to five swatches, the largest first. Empty when not known yet.
using ColorSignature = QVector<ColorSwatch>;

constexpr int MaximumSwatches = 5;

// Works on the tone-mapped thumbnail. A picture twice as wide as high is
// taken for a panorama: its rows count by the area they cover on the sphere,
// so the stretched top and bottom do not dominate.
ColorSignature colorSignature(const QImage &thumbnail);

// A short text form for the database, and back. Unreadable text gives an
// empty signature.
QString encodeSignature(const ColorSignature &signature);
ColorSignature decodeSignature(const QString &text);

// How well the picture matches `target`: the sum over its swatches of share
// times closeness, 0 not at all .. 1 when the whole picture has that colour.
// Larger is closer. An empty signature gives -1
// so that unknown pictures come last.
class ColorMatcher {
public:
    explicit ColorMatcher(const QColor &target);
    double score(const ColorSignature &signature) const;

private:
    float l_, a_, b_;
};

inline double colorMatch(const ColorSignature &signature, const QColor &target)
{
    return ColorMatcher(target).score(signature);
}

} // namespace hdr
