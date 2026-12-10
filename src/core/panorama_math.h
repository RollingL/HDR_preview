#pragma once
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <numbers>

// Camera maths for the 360° view. The preview shader implements the same
// mapping; this copy is the reference used by tests and CPU code.
namespace hdr::panorama {

inline constexpr double defaultFov = 75.0;

// Keeps yaw in [-180, 180).
inline double wrapYaw(double degrees)
{
    return degrees - 360.0 * std::floor((degrees + 180.0) / 360.0);
}

// Stops just short of straight up/down, where yaw would become meaningless.
inline double clampPitch(double degrees)
{
    return std::clamp(degrees, -89.5, 89.5);
}

inline double clampFov(double degrees)
{
    return std::clamp(degrees, 30.0, 110.0);
}

// Maps a screen position to equirectangular image coordinates in [0, 1].
// Screen coordinates are [-1, 1] with x to the right and y downwards.
// Yaw 0 faces the image centre, positive yaw turns right, positive pitch looks up.
inline QPointF uv(double screenX, double screenY, double aspect, double yaw, double pitch, double fov)
{
    constexpr double radians = std::numbers::pi / 180.0;
    const double tangent = std::tan(clampFov(fov) * radians * 0.5);
    const double x = screenX * aspect * tangent;
    const double y = -screenY * tangent;
    const double z = 1.0;

    const double pitchedY = std::cos(pitch * radians) * y + std::sin(pitch * radians) * z;
    const double pitchedZ = -std::sin(pitch * radians) * y + std::cos(pitch * radians) * z;
    const double worldX = std::cos(yaw * radians) * x + std::sin(yaw * radians) * pitchedZ;
    const double worldZ = -std::sin(yaw * radians) * x + std::cos(yaw * radians) * pitchedZ;

    double u = 0.5 + std::atan2(worldX, worldZ) / (2.0 * std::numbers::pi);
    u -= std::floor(u);
    const double length = std::sqrt(x * x + y * y + z * z);
    const double v = std::acos(std::clamp(pitchedY / length, -1.0, 1.0)) / std::numbers::pi;
    return {u, v};
}

} // namespace hdr::panorama
