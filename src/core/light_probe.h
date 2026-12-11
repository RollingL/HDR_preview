#pragma once
#include <QImage>
#include <vector>

// Small pictures of the light a lat-long panorama gives, for the preview's
// mirror ball and matte ball. Both are computed from the file's float pixels,
// so a tiny, extremely bright sun counts with its full energy.
namespace hdr {

struct LightProbe {
    // Both pictures carry one extra column on each side that repeats the
    // opposite edge, and come as high-byte half plus low-byte half (see below).
    // The surroundings, 256 x 128, for mirror reflections.
    QImage environment;
    // For each surface direction, the light a matte white surface facing that
    // way sends back (irradiance / pi), 32 x 16.
    QImage irradiance;
};

inline constexpr int ProbeEnvironmentWidth = 256;
inline constexpr int ProbeIrradianceWidth = 32;

// Probe values need 16 bits: a value x (linear, already scaled by the
// exposure) is stored as (x / 65536)^(1/4), which keeps its error under one
// percent from very dark up to 65536 times middle brightness (16 stops). So a
// lamp and a lamp four times as strong still look different once the exposure
// is turned down; 8 bits ran out at 127 times.
//
// Qt Quick reduces 16-bit pictures to 8 bits on the way to the graphics card,
// so each picture is an ordinary 8-bit one of double width: the left half
// holds the high bytes, the right half the low bytes. sphere.frag puts them
// back together and does the smoothing itself.
inline constexpr float ProbeMaximum = 65536.f;
quint16 encodeProbeValue(float linear);
float decodeProbeValue(quint16 stored);

// Direction of the centre of a lat-long pixel: x right, y up, -z towards the
// image's centre. u and v run 0..1 from the top-left corner.
void latLongDirection(double u, double v, double direction[3]);

// Area-averages a float RGBA image down to targetWidth x targetHeight RGB.
std::vector<float> averageDown(const float *rgba, int width, int height, int targetWidth, int targetHeight);

// Cosine-weighted light from the hemisphere around each direction, divided by
// pi, as RGB for a targetWidth x (targetWidth / 2) lat-long map.
std::vector<float> irradianceMap(const float *rgb, int width, int height, int targetWidth);

// Both pictures, with values multiplied by 2^exposureStops before storing.
// The 16-bit value at a position of a probe picture, for tests. x counts
// from the first real column (the border columns are -1 and `columns`).
quint16 probeValue(const QImage &picture, int x, int y, int channel);

LightProbe makeLightProbe(const float *rgba, int width, int height, double exposureStops);

} // namespace hdr
