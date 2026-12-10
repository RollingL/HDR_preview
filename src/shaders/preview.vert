#version 440

layout(location = 0) in vec2 position;
layout(location = 0) out vec2 v_ndc;

layout(std140, binding = 0) uniform Params {
    mat4 clipCorrection;
    vec4 viewportAndImage; // viewport size (device px), image size (px)
    vec4 view2d;           // center (image px), zoom (device px per image px), exposure gain
    vec4 camera;           // yaw, pitch, field of view (degrees), unused
    vec4 background;       // rgb outside the image, unused
    ivec4 flags;           // reinhard, panorama, has image, unused
} u;

void main()
{
    v_ndc = position;
    gl_Position = u.clipCorrection * vec4(position, 0.0, 1.0);
}
