#version 450
#extension GL_GOOGLE_include_directive : require
#include "camera.glsl"

layout(push_constant) uniform Camera { uint reflected; } camera;
layout(set = 0, binding = 0) uniform sampler2D shadowMap;
layout(set = 0, binding = 1) uniform sampler2D mirror;

layout(location = 0) in vec3 world;
layout(location = 1) in vec4 surface;
layout(location = 2) in vec4 albedo;
layout(location = 3) flat in int material;
layout(location = 4) in vec3 screen;
layout(location = 0) out vec4 outputColor;

const vec2 sun = vec2(0.212, 0.046);
const vec3 horizon = vec3(1.0, 0.759, 0.588);

float hash(vec2 point)
{
    vec3 p = fract(point.xyx * vec3(0.1031, 0.11369, 0.13787));
    p += dot(p, p.yzx + 19.19);
    return fract((p.x + p.y) * p.z);
}

float noise(vec2 point)
{
    vec2 cell = floor(point);
    vec2 f = fract(point);
    vec2 t = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1, 0)), t.x),
               mix(hash(cell + vec2(0, 1)), hash(cell + vec2(1, 1)), t.x), t.y);
}

vec3 sky(vec2 slope)
{
    float height = max(slope.y, 0.0);
    vec3 color = mix(horizon, vec3(0.978, 0.581, 0.545), smoothstep(0.0, 0.095, height));
    color = mix(color, vec3(0.229, 0.371, 0.661), smoothstep(0.049, 0.191, height));
    float radius = length(slope - sun);
    color += vec3(0.34, 0.27, 0.095) * exp(-radius * 6.5);
    color += vec3(0.32, 0.32, 0.13) * exp(-radius * 21.0);
    color = mix(color, vec3(1.0, 1.0, 0.864), 1.0 - smoothstep(0.041, 0.0416, radius));

    // Long cloud banks are flattened by the perspective near the horizon.
    vec2 point = vec2(slope.x * 8.0, log(0.03 + height) * 7.2);
    float mass = noise(point) * 0.6 + noise(point * 2.6) * 0.26 + noise(point * 6.3) * 0.14;
    float cover = smoothstep(0.58, 0.69, mass) * smoothstep(0.013, 0.06, height);
    vec3 cloud = mix(vec3(1.0, 0.796, 0.655), vec3(0.941, 0.603, 0.612), smoothstep(0.09, 0.21, height));
    return mix(color, cloud, 0.53 * cover * smoothstep(0.045, 0.11, radius));
}

// Percentage-closer filtering averages comparisons in a 3 by 3 footprint.
float visibility(vec3 position)
{
    vec3 coord = lightProjection(position);
    if (any(greaterThan(abs(coord.xy), vec2(0.998))) || abs(coord.z - 0.5) >= 0.5) {
        return 1.0;
    }
    vec2 pixel = 1.0 / vec2(textureSize(shadowMap, 0));
    float sum = 0.0;
    for (int row = -1; row <= 1; ++row) {
        for (int column = -1; column <= 1; ++column) {
            vec2 uv = coord.xy * 0.5 + 0.5 + vec2(column, row) * pixel;
            sum += step(coord.z - 0.00022, textureLod(shadowMap, uv, 0.0).r);
        }
    }
    return sum / 9.0;
}

vec3 ocean(vec2 uv, vec2 slope)
{
    vec2 point = world.xz;
    float chop = noise(point * vec2(2.6, 13.0)) - 0.5;
    float wave = noise(point * vec2(1.3, 4.6) + vec2(0.0, chop * 0.75)) - 0.5;
    float distanceFade = smoothstep(0.026, 0.126, -slope.y);
    vec2 ripple = vec2(wave * 0.018 + chop * 0.009, wave * 0.055 + chop * 0.026) * (0.4 + 0.6 * distanceFade);
    vec3 reflected = textureLod(mirror, uv + ripple, 0.0).rgb;
    float distanceToHorizon = 1.0 - smoothstep(0.0, 0.28, -slope.y);
    vec3 depth = mix(vec3(0.012, 0.379, 0.437), vec3(0.436, 0.632, 0.738), distanceToHorizon);
    vec3 water = mix(depth, reflected, 0.39 + 0.32 * distanceToHorizon);
    float light = visibility(world);
    float glint = exp(-abs(slope.x - sun.x + ripple.x * 4.0) * 34.0);
    water += vec3(0.68, 0.342, 0.133) * glint;
    water += vec3(0.95, 0.77, 0.45) * glint * smoothstep(0.2, 0.32, wave + chop * 0.36);
    water += vec3(0.15, 0.21, 0.22) * (wave + chop * 0.45) * distanceFade;
    water += vec3(0.35, 0.37, 0.30) * smoothstep(0.422, 0.465, wave);
    water *= mix(vec3(0.46, 0.64, 0.78), vec3(1.0), light);
    return mix(water, horizon + vec3(0.12, 0.09, 0.03), 0.65 * (1.0 - smoothstep(0.018, 0.059, -slope.y)));
}

vec3 litSurface()
{
    vec3 normal = normalize(surface.xyz);
    vec3 view = normalize(eye - world);
    float light = visibility(world + normal * 0.003);
    float diffuse = max(dot(normal, sunlight), 0.0);
    vec3 ambient = mix(vec3(0.265, 0.283, 0.419), vec3(0.811, 0.865, 0.977), normal.y * 0.5 + 0.5);
    ambient += vec3(0.035, 0.105, 0.168) * max(-normal.x, 0.0);
    vec3 illumination = ambient * surface.w + vec3(0.841, 0.554, 0.304) * diffuse * light;
    vec3 color = albedo.rgb * illumination;
    color += vec3(0.07, 0.044, 0.115) * (1.0 - diffuse * light);
    float rim = pow(max(0.0, 1.0 - abs(dot(view, normal))), 3.0);
    color += vec3(0.285, 0.171, 0.105) * rim * light * diffuse;
    color += vec3(0.045, 0.133, 0.178) * exp(-world.y * 2.8) * (0.5 + 0.5 * normal.z);
    color = mix(color, albedo.rgb, albedo.a);
    vec3 mist = mix(vec3(0.663, 0.571, 0.757), horizon, 0.48);
    float distanceToIsland = max(0.0, -world.z - 4.5);
    float haze = 1.0 - exp(-distanceToIsland * 0.025);
    haze += 0.23 * smoothstep(5.0, 37.0, distanceToIsland) * exp(-world.y * 0.46);
    return mix(color, mist, min(haze, 0.97));
}

void main()
{
    vec2 ndc = screen.xy / screen.z;
    vec3 ray = forward + right * ndc.x * halfFrame.x - up * ndc.y * halfFrame.y;
    if (camera.reflected != 0) {
        if (material != 1 && world.y < 0.0) {
            discard;
        }
        ray.y = -ray.y;
    }
    vec2 slope = ray.xy / -ray.z;
    vec3 color;
    if (material == 1) {
        color = sky(slope);
    } else if (material == 2) {
        color = ocean(ndc * 0.5 + 0.5, slope);
    } else {
        color = litSurface();
    }
    vec3 lantern = vec3(-2.48, 6.78, 0.0) - eye;
    float glow = length(slope - lantern.xy / -lantern.z);
    color += vec3(0.98, 0.5, 0.083) * exp(-glow * 60.0);
    color *= 1.0 - 0.048 * dot(ndc, ndc);
    outputColor = vec4(color, 1.0);
}
