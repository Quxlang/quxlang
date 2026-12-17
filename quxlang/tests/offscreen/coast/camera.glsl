// World units are metres, Y points up and the ocean lies at Y = 0.
const vec3 eye = vec3(0.0, 5.05, 23.0);
const vec3 forward = normalize(vec3(0.0, 3.08, 0.0) - eye);
const vec3 right = vec3(1.0, 0.0, 0.0);
const vec3 up = cross(right, forward);
const vec2 halfFrame = vec2(1.6, 1.0) * 0.255;
const vec3 sunlight = normalize(vec3(0.94, 0.54, 0.082));
const vec3 lightRight = normalize(cross(vec3(0, 1, 0), sunlight));
const vec3 lightUp = cross(sunlight, lightRight);

// The viewport has positive height. Clip Y points down and Z ranges from zero to W.
vec4 project(vec3 position)
{
    vec3 offset = position - eye;
    float distanceAlongView = dot(offset, forward);
    vec2 plane = vec2(dot(offset, right), -dot(offset, up)) / halfFrame;
    const float nearPlane = 0.5;
    const float farPlane = 200.0;
    float depth = (distanceAlongView - nearPlane) * farPlane / (farPlane - nearPlane);
    return vec4(plane, depth, distanceAlongView);
}

vec3 lightProjection(vec3 position)
{
    vec3 offset = position - vec3(-0.5, 1.0, 0.0);
    return vec3(dot(offset, lightRight) / 10.0, dot(offset, lightUp) / 10.0,
                0.5 - dot(offset, sunlight) / 32.0);
}
