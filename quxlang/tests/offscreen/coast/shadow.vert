#version 450
#extension GL_GOOGLE_include_directive : require
#include "camera.glsl"

layout(location = 0) in vec4 position;

void main()
{
    gl_Position = vec4(lightProjection(position.xyz), 1.0);
}
