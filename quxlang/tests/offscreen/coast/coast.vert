#version 450
#extension GL_GOOGLE_include_directive : require
#include "camera.glsl"

layout(push_constant) uniform Camera { uint reflected; } camera;

layout(location = 0) in vec4 position;
layout(location = 1) in vec4 normal;
layout(location = 2) in vec4 color;

layout(location = 0) out vec3 world;
layout(location = 1) out vec4 surface;
layout(location = 2) out vec4 albedo;
layout(location = 3) flat out int material;
layout(location = 4) out vec3 screen;

void main()
{
    world = position.xyz;
    surface = normal;
    albedo = color;
    material = int(position.w);
    vec3 point = world;
    if (camera.reflected != 0) {
        point.y = -point.y;
    }
    gl_Position = material == 1 ? vec4(position.xy, 1.0, 1.0) : project(point);
    screen = gl_Position.xyw;
}
