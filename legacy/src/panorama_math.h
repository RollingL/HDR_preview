#pragma once
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace hdr::panorama {
inline constexpr double defaultFov=75.;
inline double wrapYaw(double degrees) {return degrees-360.*std::floor((degrees+180.)/360.);}
inline double clampPitch(double degrees) {return std::clamp(degrees,-89.5,89.5);}
inline double clampFov(double degrees) {return std::clamp(degrees,30.,110.);}
// Screen coordinates are [-1,1], positive x right, positive y down. Yaw 0
// faces the image center, positive yaw turns right, positive pitch looks up.
inline QPointF uv(double screenX,double screenY,double aspect,double yaw,double pitch,double fov) {
    constexpr double radians=std::numbers::pi/180.;
    const double t=std::tan(clampFov(fov)*radians*.5);
    const double x=screenX*aspect*t,y=-screenY*t,z=1.;
    const double py=std::cos(pitch*radians)*y+std::sin(pitch*radians)*z;
    const double pz=-std::sin(pitch*radians)*y+std::cos(pitch*radians)*z;
    const double wx=std::cos(yaw*radians)*x+std::sin(yaw*radians)*pz;
    const double wz=-std::sin(yaw*radians)*x+std::cos(yaw*radians)*pz;
    double u=.5+std::atan2(wx,wz)/(2.*std::numbers::pi);u-=std::floor(u);
    return {u,std::acos(std::clamp(py/std::sqrt(x*x+y*y+z*z),-1.,1.))/std::numbers::pi};
}
}
