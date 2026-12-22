#include "light_probe.h"
#include "parallel.h"
#include <algorithm>
#include <cmath>

namespace hdr {

namespace {

const double Pi = 3.14159265358979323846;

// One extra column on each side repeats the opposite edge, so smooth sampling
// can cross the panorama's seam without the texture having to wrap.
QImage encode(const std::vector<float> &rgb, int width, int height, float scale)
{
    const int padded = width + 2;
    QImage image(padded * 2, height, QImage::Format_RGB888);
    for (int y = 0; y < height; ++y) {
        uchar *row = image.scanLine(y);
        const float *source = rgb.data() + size_t(y) * width * 3;
        for (int x = -1; x <= width; ++x) {
            const float *pixel = source + size_t((x + width) % width) * 3;
            for (int c = 0; c < 3; ++c) {
                const quint16 value = encodeProbeValue(pixel[c] * scale);
                row[(x + 1) * 3 + c] = uchar(value >> 8);
                row[(x + 1 + padded) * 3 + c] = uchar(value & 0xff);
            }
        }
    }
    return image;
}

} // namespace

quint16 encodeProbeValue(float linear)
{
    if (!(linear > 0.f)) // also catches NaN
        return 0;
    const double stored = std::pow(std::min(double(linear), double(ProbeMaximum)) / ProbeMaximum, 0.25);
    return quint16(std::round(stored * 65535.0));
}

float decodeProbeValue(quint16 stored)
{
    const double s = double(stored) / 65535.0;
    return float(s * s * s * s * ProbeMaximum);
}

quint16 probeValue(const QImage &picture, int x, int y, int channel)
{
    const int padded = picture.width() / 2;
    const uchar *row = picture.constScanLine(y);
    return quint16(row[(x + 1) * 3 + channel] << 8 | row[(x + 1 + padded) * 3 + channel]);
}

void latLongDirection(double u, double v, double direction[3])
{
    const double yaw = (u - 0.5) * 2.0 * Pi;
    const double pitch = (0.5 - v) * Pi;
    direction[0] = std::sin(yaw) * std::cos(pitch);
    direction[1] = std::sin(pitch);
    direction[2] = -std::cos(yaw) * std::cos(pitch);
}

std::vector<float> averageDown(const float *rgba, int width, int height, int targetWidth, int targetHeight)
{
    std::vector<float> result(size_t(targetWidth) * targetHeight * 3, 0.f);
    const auto averageRow = [&](int ty) {
        const int y0 = int(qint64(ty) * height / targetHeight);
        const int y1 = std::max(y0 + 1, int(qint64(ty + 1) * height / targetHeight));
        for (int tx = 0; tx < targetWidth; ++tx) {
            const int x0 = int(qint64(tx) * width / targetWidth);
            const int x1 = std::max(x0 + 1, int(qint64(tx + 1) * width / targetWidth));
            double sum[3] = {0, 0, 0};
            for (int y = y0; y < y1 && y < height; ++y) {
                const float *pixel = rgba + (size_t(y) * width + x0) * 4;
                for (int x = x0; x < x1 && x < width; ++x, pixel += 4) {
                    for (int c = 0; c < 3; ++c) {
                        if (std::isfinite(pixel[c]) && pixel[c] > 0.f)
                            sum[c] += pixel[c];
                    }
                }
            }
            const double count = double(std::min(y1, height) - y0) * double(std::min(x1, width) - x0);
            float *target = result.data() + (size_t(ty) * targetWidth + tx) * 3;
            for (int c = 0; c < 3; ++c)
                target[c] = count > 0 ? float(sum[c] / count) : 0.f;
        }
    };
    parallelRows(targetHeight, [&](int first, int last) {
        for (int ty = first; ty < last; ++ty)
            averageRow(ty);
    }, 1);
    return result;
}

std::vector<float> irradianceMap(const float *rgb, int width, int height, int targetWidth)
{
    const int targetHeight = targetWidth / 2;
    // Direction and solid angle of every source pixel, once.
    std::vector<double> directions(size_t(width) * height * 3);
    std::vector<double> solidAngles(static_cast<size_t>(height), 0.0);
    for (int y = 0; y < height; ++y) {
        const double v = (y + 0.5) / height;
        solidAngles[size_t(y)] = std::sin(v * Pi) * (Pi / height) * (2.0 * Pi / width);
        for (int x = 0; x < width; ++x)
            latLongDirection((x + 0.5) / width, v, directions.data() + (size_t(y) * width + x) * 3);
    }
    std::vector<float> result(size_t(targetWidth) * targetHeight * 3);
    const auto gatherRow = [&](int ty) {
        for (int tx = 0; tx < targetWidth; ++tx) {
            double normal[3];
            latLongDirection((tx + 0.5) / targetWidth, (ty + 0.5) / targetHeight, normal);
            double sum[3] = {0, 0, 0};
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const size_t index = size_t(y) * width + x;
                    const double *d = directions.data() + index * 3;
                    const double cosine = normal[0] * d[0] + normal[1] * d[1] + normal[2] * d[2];
                    if (cosine <= 0)
                        continue;
                    const double weight = cosine * solidAngles[size_t(y)];
                    for (int c = 0; c < 3; ++c)
                        sum[c] += rgb[index * 3 + c] * weight;
                }
            }
            float *target = result.data() + (size_t(ty) * targetWidth + tx) * 3;
            for (int c = 0; c < 3; ++c)
                target[c] = float(sum[c] / Pi);
        }
    };
    parallelRows(targetHeight, [&](int first, int last) {
        for (int ty = first; ty < last; ++ty)
            gatherRow(ty);
    }, 1);
    return result;
}

LightProbe makeLightProbe(const float *rgba, int width, int height, double exposureStops)
{
    const float scale = float(std::pow(2.0, exposureStops));
    const int environmentHeight = ProbeEnvironmentWidth / 2;
    const auto environment = averageDown(rgba, width, height, ProbeEnvironmentWidth, environmentHeight);
    // The matte ball only needs the broad distribution of light; 64 x 32
    // directions keep the sum cheap and still carry all of the energy.
    std::vector<float> coarse(64 * 32 * 3, 0.f);
    for (int y = 0; y < environmentHeight; ++y) {
        for (int x = 0; x < ProbeEnvironmentWidth; ++x) {
            for (int c = 0; c < 3; ++c)
                coarse[(size_t(y / 4) * 64 + x / 4) * 3 + c] += environment[(size_t(y) * ProbeEnvironmentWidth + x) * 3 + c] / 16.f;
        }
    }
    const auto irradiance = irradianceMap(coarse.data(), 64, 32, ProbeIrradianceWidth);
    LightProbe probe;
    probe.environment = encode(environment, ProbeEnvironmentWidth, environmentHeight, scale);
    probe.irradiance = encode(irradiance, ProbeIrradianceWidth, ProbeIrradianceWidth / 2, scale);
    return probe;
}

} // namespace hdr
