#pragma once
#include <QImage>
#include <QtGlobal>

// Colour maths shared by the CPU paths (thumbnails, tests) and mirrored by the
// preview shader. All images are linear Rec.709 RGBA float with premultiplied alpha.
namespace hdr {

enum class ToneMapping { Reinhard, Linear };

constexpr double MinExposure = -10.0;
constexpr double MaxExposure = 10.0;

// Multiplier for an exposure given in stops (EV), clamped to the supported range.
double exposureGain(double ev);

// Tone maps one linear value (already multiplied by the exposure gain) and
// encodes it as sRGB in [0, 1].
double displayValue(double linear, ToneMapping mapping);

// Tone maps a premultiplied float image to 8-bit sRGB with straight alpha.
QImage toneMapImage(const float *rgba, int width, int height, double ev, ToneMapping mapping);

// Exposure (EV) that brings the geometric mean luminance to 18% grey.
// Transparent pixels are ignored. Returns 0 for an empty image.
double autoExposure(const float *rgba, int width, int height);

} // namespace hdr
