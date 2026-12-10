#version 440

// A ball lit by a lat-long panorama, for judging what kind of light an image
// gives: either a mirror ball or a matte grey one. Both textures come from
// hdr::makeLightProbe and hold values stored as sqrt(x / (1 + x)).

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float gain;   // linear brightness scale on top of the probe's own exposure
    float yaw;    // radians; the direction the viewer faces
    float mirror; // 1 = mirror ball, 0 = matte ball
};
layout(binding = 1) uniform sampler2D environment; // the surroundings
layout(binding = 2) uniform sampler2D irradiance;  // light on a matte white surface, per direction

const float PI = 3.14159265358979;

// Lat-long position of a direction given in the viewer's frame (x right, y up,
// -z ahead). Matches hdr::latLongDirection.
vec2 latLong(vec3 direction)
{
    float c = cos(yaw);
    float s = sin(yaw);
    vec3 world = vec3(direction.x * c - direction.z * s, direction.y, direction.x * s + direction.z * c);
    return vec2(fract(atan(world.x, -world.z) / (2.0 * PI) + 0.5),
                clamp(0.5 - asin(clamp(world.y, -1.0, 1.0)) / PI, 0.0, 1.0));
}

// The pictures have a repeated column on each side, so the seam needs no
// wrapping. `columns` is the width without them (hdr::ProbeEnvironmentWidth and
// hdr::ProbeIrradianceWidth).
vec3 lookUp(sampler2D picture, vec2 uv, float columns)
{
    float rows = columns * 0.5;
    float u = (uv.x * columns + 1.0) / (columns + 2.0);
    float v = clamp(uv.y, 0.5 / rows, 1.0 - 0.5 / rows);
    return texture(picture, vec2(u, v)).rgb;
}

vec3 decode(vec3 stored)
{
    vec3 e = stored * stored;
    return e / max(vec3(0.004), 1.0 - e);
}

void main()
{
    vec2 p = vec2(qt_TexCoord0.x * 2.0 - 1.0, 1.0 - qt_TexCoord0.y * 2.0);
    float r2 = dot(p, p);
    float coverage = 1.0 - smoothstep(0.96, 1.0, r2);
    if (coverage <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }
    vec3 normal = vec3(p, sqrt(max(0.0, 1.0 - r2)));
    vec3 colour;
    if (mirror > 0.5) {
        vec3 reflected = reflect(vec3(0.0, 0.0, -1.0), normal);
        colour = decode(lookUp(environment, latLong(reflected), 256.0)) * 0.92;
    } else {
        // A mid-grey matte surface: half of the light that falls on it comes back.
        colour = decode(lookUp(irradiance, latLong(normal), 32.0)) * 0.5;
    }
    colour *= gain;
    colour = colour / (1.0 + colour);
    colour = pow(colour, vec3(1.0 / 2.2));
    fragColor = vec4(colour * coverage, coverage) * qt_Opacity;
}
