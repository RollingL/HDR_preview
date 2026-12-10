#pragma once
#include <QImage>
#include <vector>

// Small pictures of the light a lat-long panorama gives, for the preview's
// mirror ball and matte ball. Both are computed from the file's float pixels,
// so a tiny, extremely bright sun counts with its full energy.
namespace hdr {

struct LightProbe {
    // Both pictures carry one extra column on each side that repeats the
    // opposite edge (see sphere.frag).
    // The surroundings, 256 x 128, for mirror reflections.
    QImage environment;
    // For each surface direction, the light a matte white surface facing that
    // way sends back (irradiance / pi), 32 x 16.
    QImage irradiance;
};

inline constexpr int ProbeEnvironmentWidth = 256;
inline constexpr int ProbeIrradianceWidth = 32;

// Probe pictures are 8-bit. A value x (linear, already scaled by the exposure)
// is stored as sqrt(x / (1 + x)): fine steps in the midtones and room for
// highlights up to about 127 times middle brightness.
uchar encodeProbeValue(float linear);
float decodeProbeValue(uchar stored);

// Direction of the centre of a lat-long pixel: x right, y up, -z towards the
// image's centre. u and v run 0..1 from the top-left corner.
void latLongDirection(double u, double v, double direction[3]);

// Area-averages a float RGBA image down to targetWidth x targetHeight RGB.
std::vector<float> averageDown(const float *rgba, int width, int height, int targetWidth, int targetHeight);

// Cosine-weighted light from the hemisphere around each direction, divided by
// pi, as RGB for a targetWidth x (targetWidth / 2) lat-long map.
std::vector<float> irradianceMap(const float *rgb, int width, int height, int targetWidth);

// Both pictures, with values multiplied by 2^exposureStops before storing.
LightProbe makeLightProbe(const float *rgba, int width, int height, double exposureStops);

} // namespace hdr
