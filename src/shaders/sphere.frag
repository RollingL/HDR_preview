#version 440

// A ball lit by a lat-long panorama, for judging what kind of light an image
// gives: either a mirror ball or a matte grey one. The panorama here is the
// asset's thumbnail, which is tone mapped; undoing that brings back most of
// the highlights, enough for a preview but not exact.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float gain;   // linear brightness scale
    float yaw;    // radians; the direction the viewer faces
    float mirror; // 1 = mirror ball, 0 = matte ball
};
layout(binding = 1) uniform sampler2D source;

const float PI = 3.14159265358979;

vec3 environment(vec3 direction, float lod)
{
    float c = cos(yaw);
    float s = sin(yaw);
    vec3 world = vec3(direction.x * c - direction.z * s, direction.y, direction.x * s + direction.z * c);
    vec2 uv = vec2(fract(atan(world.x, -world.z) / (2.0 * PI) + 0.5),
                   clamp(0.5 - asin(clamp(world.y, -1.0, 1.0)) / PI, 0.002, 0.998));
    vec3 encoded = textureLod(source, uv, lod).rgb;
    vec3 shown = pow(encoded, vec3(2.2));
    // Undo the thumbnail's Reinhard curve.
    return shown / max(vec3(0.02), 1.0 - shown);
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
        colour = environment(reflected, 0.0) * 0.92;
    } else {
        // Cosine-weighted light from the hemisphere around the normal.
        vec3 tangent = normalize(abs(normal.y) < 0.99 ? cross(normal, vec3(0.0, 1.0, 0.0)) : cross(normal, vec3(1.0, 0.0, 0.0)));
        vec3 bitangent = cross(normal, tangent);
        vec3 sum = vec3(0.0);
        const int taps = 32;
        for (int i = 0; i < taps; ++i) {
            float u = (float(i) + 0.5) / float(taps);
            float radius = sqrt(u);
            float angle = float(i) * 2.39996323;
            vec3 direction = tangent * (radius * cos(angle)) + bitangent * (radius * sin(angle)) + normal * sqrt(1.0 - u);
            sum += environment(direction, 5.0);
        }
        colour = sum / float(taps) * 0.5;
    }
    colour *= gain;
    colour = colour / (1.0 + colour);
    colour = pow(colour, vec3(1.0 / 2.2));
    fragColor = vec4(colour * coverage, coverage) * qt_Opacity;
}
