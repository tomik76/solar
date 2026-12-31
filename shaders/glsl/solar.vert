#version 450

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    mat4 lightSpaceVP;
    mat4 reflVP;
    vec4 lightDir;
    vec4 fogColor;
    vec4 params;
    vec4 params2;
    vec4 spotPos;
    vec4 spotDir;
    vec4 reflClip;
    vec4 anomalyPos[4];
} ubo;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 color;
    vec4 matParams;
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outWorldNormal;
layout(location = 2) out vec3 outObjPos;
layout(location = 3) out vec2 outUV;
layout(location = 4) out vec4 outColor;
layout(location = 5) out vec4 outMatParams;
layout(location = 6) out vec4 outShadowCoord;
layout(location = 7) out vec3 outObjLightDir;

vec3 gerstnerWave(vec2 pos, vec2 dir, float steepness, float wavelength, float t, inout vec3 tangent, inout vec3 binormal) {
    float k = 6.2831853 / wavelength;
    float c = sqrt(9.81 / k) * 0.65;
    vec2 d = normalize(dir);
    float f = k * (dot(d, pos) - c * t);
    float a = steepness / k;

    tangent += vec3(-d.x * d.x * (steepness * sin(f)), d.x * (steepness * cos(f)), -d.x * d.y * (steepness * sin(f)));
    binormal += vec3(-d.x * d.y * (steepness * sin(f)), d.y * (steepness * cos(f)), -d.y * d.y * (steepness * sin(f)));
    return vec3(d.x * (a * cos(f)), a * sin(f), d.y * (a * cos(f)));
}

void main() {
    vec4 wp = pc.model * vec4(inPos, 1.0);
    int cls = int(floor(pc.matParams.w + 0.5));
    vec3 wn;

    if (cls == 8) {
        // Real 3D Gerstner Hydrocarbon Waves on Titan's Kraken Mare!
        float t = ubo.params.x * 1.15;
        vec2 p0 = wp.xz;
        vec3 tang = vec3(1.0, 0.0, 0.0);
        vec3 bino = vec3(0.0, 0.0, 1.0);
        vec3 disp = vec3(0.0);
        disp += gerstnerWave(p0, vec2( 0.85,  0.52), 0.14, 14.0, t, tang, bino);
        disp += gerstnerWave(p0, vec2(-0.42,  0.90), 0.11,  8.5, t * 1.18, tang, bino);
        disp += gerstnerWave(p0, vec2( 0.30, -0.95), 0.08,  4.8, t * 1.42, tang, bino);
        disp += gerstnerWave(p0, vec2(-0.92, -0.38), 0.06,  2.9, t * 1.75, tang, bino);
        wp.xyz += disp;
        wn = normalize(cross(bino, tang));
    } else if (cls == 9) {
        // Slow viscous convection heave on Io's Loki Patera molten lava lake
        float t = ubo.params.x * 0.65;
        float h = 0.22 * sin(wp.x * 0.45 + t) * cos(wp.z * 0.40 - t * 0.8)
                + 0.11 * sin(wp.x * 0.95 - wp.z * 0.72 + t * 1.4);
        wp.y += h;
        wn = normalize(vec3(
            -0.22 * 0.45 * cos(wp.x * 0.45 + t) * cos(wp.z * 0.40 - t * 0.8),
            1.0,
            0.22 * 0.40 * sin(wp.x * 0.45 + t) * sin(wp.z * 0.40 - t * 0.8)));
    } else {
        mat3 normalMat = transpose(inverse(mat3(pc.model)));
        wn = normalize(normalMat * inNormal);
    }

    mat3 invModel = inverse(mat3(pc.model));
    vec3 worldL = (ubo.lightDir.w > 0.5) ? normalize(-wp.xyz) : normalize(ubo.lightDir.xyz);

    outWorldPos = wp.xyz;
    outWorldNormal = wn;
    outObjPos = inPos;
    outUV = inUV;
    outColor = pc.color;
    outMatParams = pc.matParams;
    outShadowCoord = ubo.lightSpaceVP * wp;
    outObjLightDir = normalize(invModel * worldL);

    gl_Position = ubo.proj * ubo.view * wp;
}
