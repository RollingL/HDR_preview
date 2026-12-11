#version 440

// A ball lit by a lat-long panorama, for judging what kind of light an image
// gives: either a mirror ball or a matte grey one. Both textures come from
// hdr::makeLightProbe and hold 16-bit values split over two halves (see hdr::makeLightProbe).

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

// Matches hdr::decodeProbeValue.
vec3 decode(vec3 stored)
{
    vec3 square = stored * stored;
    return square * square * 65536.0;
}

// One texel of a probe picture, in linear light. The picture is twice as wide
// as its contents: high bytes on the left, low bytes on the right (the
// graphics card only gets 8 bits per channel from Qt Quick). `texel` counts
// from the left border column; `padded` is the width of one half.
vec3 fetch(sampler2D picture, vec2 texel, float padded, float rows)
{
    float v = (texel.y + 0.5) / rows;
    vec3 high = floor(texture(picture, vec2((texel.x + 0.5) / (2.0 * padded), v)).rgb * 255.0 + 0.5);
    vec3 low = floor(texture(picture, vec2((texel.x + 0.5 + padded) / (2.0 * padded), v)).rgb * 255.0 + 0.5);
    return decode((high * 256.0 + low) / 65535.0);
}

// Smooth look-up, done by hand because the two halves cannot be blended by
// the sampler. Each half has a repeated column on both sides, so the seam of
// the panorama needs no wrapping. `columns` is the width without those
// (hdr::ProbeEnvironmentWidth and hdr::ProbeIrradianceWidth).
vec3 lookUp(sampler2D picture, vec2 uv, float columns)
{
    float rows = columns * 0.5;
    float padded = columns + 2.0;
    float x = uv.x * columns + 0.5;
    float y = clamp(uv.y * rows - 0.5, 0.0, rows - 1.0);
    vec2 base = floor(vec2(x, y));
    vec2 blend = vec2(x, y) - base;
    float below = min(base.y + 1.0, rows - 1.0);
    vec3 top = mix(fetch(picture, base, padded, rows), fetch(picture, base + vec2(1.0, 0.0), padded, rows), blend.x);
    vec3 bottom = mix(fetch(picture, vec2(base.x, below), padded, rows),
                      fetch(picture, vec2(base.x + 1.0, below), padded, rows), blend.x);
    return mix(top, bottom, blend.y);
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
        colour = lookUp(environment, latLong(reflected), 256.0) * 0.92;
    } else {
        // A mid-grey matte surface: half of the light that falls on it comes back.
        colour = lookUp(irradiance, latLong(normal), 32.0) * 0.5;
    }
    colour *= gain;
    colour = colour / (1.0 + colour);
    colour = pow(colour, vec3(1.0 / 2.2));
    fragColor = vec4(colour * coverage, coverage) * qt_Opacity;
}
