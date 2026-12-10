#version 440

layout(location = 0) in vec2 v_ndc;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Params {
    mat4 clipCorrection;
    vec4 viewportAndImage;
    vec4 view2d;
    vec4 camera;
    vec4 background;
    ivec4 flags;
    vec4 tileGrid;  // columns, rows, tile width, tile height (image pixels)
    vec4 tileExtra; // mip level of `image` that matches the tiles' resolution
} u;

// Linear Rec.709 colour with premultiplied alpha.
layout(binding = 1) uniform sampler2D image;
// Full-resolution pieces of images too large for one texture (see TileSet).
layout(binding = 2) uniform sampler2DArray tiles;

const float PI = 3.14159265358979;

vec3 encodeSrgb(vec3 linear)
{
    vec3 low = 12.92 * linear;
    vec3 high = 1.055 * pow(linear, vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, lessThanEqual(linear, vec3(0.0031308)));
}

// `image` covers every zoom level except the closest ones when the picture
// had to be reduced to fit one texture. There the pieces take over, blending
// in the same way two neighbouring mip levels would.
vec4 sampleImage(vec2 uv, vec2 dx, vec2 dy, vec2 imageSize, bool panorama)
{
    vec4 base = textureGrad(image, uv, dx, dy);
    if (u.flags.w == 0)
        return base;
    float footprint = max(length(dx * imageSize), length(dy * imageSize));
    float level = log2(max(footprint, 1e-6));
    float overviewLevel = u.tileExtra.x;
    if (level >= overviewLevel)
        return base;
    vec2 pixel = uv * imageSize;
    pixel.x = panorama ? mod(pixel.x, imageSize.x) : clamp(pixel.x, 0.5, imageSize.x - 0.5);
    pixel.y = clamp(pixel.y, 0.5, imageSize.y - 0.5);
    vec2 tile = min(floor(pixel / u.tileGrid.zw), u.tileGrid.xy - 1.0);
    vec2 local = pixel - tile * u.tileGrid.zw + 1.0; // +1 skips the border texel
    float layer = tile.y * u.tileGrid.x + tile.x;
    vec4 sharp = textureLod(tiles, vec3(local / (u.tileGrid.zw + 2.0), layer), 0.0);
    return mix(sharp, base, clamp(level / overviewLevel, 0.0, 1.0));
}

void main()
{
    vec2 viewport = u.viewportAndImage.xy;
    vec2 imageSize = u.viewportAndImage.zw;
    bool reinhard = u.flags.x != 0;
    bool panorama = u.flags.y != 0;
    bool hasImage = u.flags.z != 0;

    // Device pixels with the origin at the top-left corner of the item.
    vec2 screen = vec2(v_ndc.x * 0.5 + 0.5, 0.5 - v_ndc.y * 0.5) * viewport;
    vec3 outside = u.background.rgb;
    if (!hasImage) {
        fragColor = vec4(outside, 1.0);
        return;
    }

    vec4 texel;
    if (panorama) {
        vec2 ndc = vec2(v_ndc.x, -v_ndc.y);
        float tangent = tan(radians(u.camera.z) * 0.5);
        vec3 ray = vec3(ndc.x * viewport.x / viewport.y * tangent, -ndc.y * tangent, 1.0);
        float yaw = radians(u.camera.x);
        float pitch = radians(u.camera.y);
        ray.yz = vec2(cos(pitch) * ray.y + sin(pitch) * ray.z, -sin(pitch) * ray.y + cos(pitch) * ray.z);
        ray.xz = vec2(cos(yaw) * ray.x + sin(yaw) * ray.z, -sin(yaw) * ray.x + cos(yaw) * ray.z);
        ray = normalize(ray);
        vec2 uv = vec2(0.5 + atan(ray.x, ray.z) / (2.0 * PI), acos(clamp(ray.y, -1.0, 1.0)) / PI);
        // atan() jumps by one full turn at the seam; remove that jump from the
        // derivatives so the seam does not pick the smallest mip level.
        vec2 dx = dFdx(uv);
        vec2 dy = dFdy(uv);
        dx.x -= round(dx.x);
        dy.x -= round(dy.x);
        texel = sampleImage(uv, dx, dy, imageSize, true);
    } else {
        vec2 pixel = (screen - viewport * 0.5) / u.view2d.z + u.view2d.xy;
        vec2 uv = pixel / imageSize;
        vec2 dx = dFdx(uv);
        vec2 dy = dFdy(uv);
        if (any(lessThan(pixel, vec2(0.0))) || any(greaterThanEqual(pixel, imageSize))) {
            fragColor = vec4(outside, 1.0);
            return;
        }
        texel = sampleImage(uv, dx, dy, imageSize, false);
    }

    float alpha = clamp(texel.a, 0.0, 1.0);
    vec3 linear = texel.a > 0.0 ? max(texel.rgb / texel.a, vec3(0.0)) : vec3(0.0);
    float gain = u.view2d.w;
    vec3 mapped = reinhard ? (linear * gain) / (vec3(1.0) + linear * gain) : min(linear * gain, vec3(1.0));
    vec3 colour = encodeSrgb(clamp(mapped, 0.0, 1.0));

    float checker = mod(floor(screen.x / 16.0) + floor(screen.y / 16.0), 2.0);
    vec3 under = vec3(mix(0.38, 0.26, checker));
    fragColor = vec4(mix(under, colour, alpha), 1.0);
}
