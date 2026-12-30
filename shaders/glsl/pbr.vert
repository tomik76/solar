#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;

struct GPULight {
    vec4 posRadius;
    vec4 colorIntensity;
};

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 invProj;
    mat4 viewProj;
    mat4 lightViewProj;
    mat4 reflectViewProj;
    vec4 camPosTime;
    vec4 screenParams;
    vec4 moonDirIntensity;
    vec4 moonColorFlash;
    vec4 ambientFogDensity;
    vec4 fogColorDarkness;
    vec4 playerPosLamp;
    vec4 pointShadowPosRad;
    ivec4 counts;
    GPULight lights[16];
} ubo;

layout(push_constant) uniform ObjPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveLayer;
    vec4 matParams;
    vec4 extra; // x=pomScale, y=rimStrength, z=mode/weight, w=swayAmp
} pc;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) out vec4 outTangent;
layout(location = 4) out vec4 outShadowCoord;
layout(location = 5) out float outLocalY;

vec3 applyClothSway(vec3 p, int flags, float t) {
    float amp = pc.extra.w;
    if (amp <= 0.0001) return p;

    if ((flags & 1) != 0) {
        // Ghost shroud: strong dual-frequency wave at bottom hem, gentle drift at head
        float gSpd = clamp(pc.extra.z, 0.0, 1.0);
        float shroud = pow(clamp(1.0 - (p.y - 0.15) / 1.35, 0.0, 1.0), 1.3);
        float m = 0.15 + 0.85 * shroud;
        p.x += sin(t * 2.8 + p.z * 3.8 + p.y * 2.6) * amp * m;
        p.z += cos(t * 2.3 + p.x * 3.6 + p.y * 2.2) * amp * 0.75 * m - gSpd * amp * 1.1 * shroud;
    } else if (pc.extra.z < -0.5) {
        // Bride hair & lightning streaks: face/eyes/choker (y <= 1.64) stay 100% locked
        float ww = clamp(-pc.extra.z - 1.0, 0.0, 1.0);
        float tip = clamp((p.y - 1.64) / 0.36, 0.0, 1.0);
        tip *= tip;
        p.x += sin(t * (3.4 + 2.4 * ww) + p.z * 6.5) * amp * (0.45 + 0.65 * ww) * tip;
        p.z += (cos(t * 2.9 + p.x * 6.0) * 0.35 - ww * 0.95) * amp * tip;
    } else {
        // Bride dress: waist/corset (y >= 0.92) stays 100% locked to torso
        float ww = clamp(pc.extra.z, 0.0, 1.0);
        float hem = clamp(1.0 - p.y / 0.92, 0.0, 1.0);
        hem *= hem;
        p.x += sin(p.z * 6.0 + t * (3.2 + 3.0 * ww)) * amp * (0.45 + 0.85 * ww) * hem;
        p.y += (0.5 + 0.5 * cos(p.x * 7.5 + p.z * 7.5 + t * 4.5)) * amp * 0.28 * hem;
        p.z += (cos(p.x * 5.2 + t * 3.6) * 0.45 - ww * 1.15) * amp * hem;
    }
    return p;
}

void main() {
    int flags = int(pc.matParams.w + 0.5);
    vec3 pos = applyClothSway(inPos, flags, ubo.camPosTime.w);

    vec4 wp = pc.model * vec4(pos, 1.0);
    mat3 normalMat = mat3(transpose(inverse(pc.model)));
    vec3 wn = normalize(normalMat * inNormal);
    vec3 wt = normalize(mat3(pc.model) * inTangent.xyz);
    float tw = inTangent.w;

    vec2 uv = inUV * pc.matParams.z;
    if ((flags & 32) != 0) {
        vec3 an = abs(wn);
        if (an.y >= an.x && an.y >= an.z) {
            uv = wp.xz * 0.5 * pc.matParams.z;
            wt = vec3(1.0, 0.0, 0.0);
            tw = 1.0;
        } else if (an.x >= an.z) {
            uv = vec2(wp.z, -wp.y) * 0.42 * pc.matParams.z;
            wt = vec3(0.0, 0.0, 1.0);
            tw = 1.0;
        } else {
            uv = vec2(wp.x, -wp.y) * 0.42 * pc.matParams.z;
            wt = vec3(1.0, 0.0, 0.0);
            tw = 1.0;
        }
    }

    outWorldPos = wp.xyz;
    outNormal = wn;
    outUV = uv;
    outTangent = vec4(wt, tw);
    outShadowCoord = ubo.lightViewProj * wp;
    outLocalY = inPos.y;
    gl_Position = ubo.viewProj * wp;
}
