#version 450

layout(set = 0, binding = 0) uniform sampler2D uTex0;
layout(set = 0, binding = 1) uniform sampler2D uTex1;
layout(set = 0, binding = 2) uniform sampler2D uDepth;

layout(push_constant) uniform PostPC {
    vec4 params;     // x=mode(0 bright, 1 blurH, 2 blurV, 3 final), y=bloomStr, z=ssaoStr, w=simTime
    vec4 screenInfo; // xy=invSize, z=nearPlane, w=farPlane
} pc;

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outFragColor;

const float WEIGHTS[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

const vec2 SSAO_DIRS[12] = vec2[](
    vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
    vec2( 0.71, 0.71), vec2(-0.71, 0.71), vec2( 0.71,-0.71), vec2(-0.71,-0.71),
    vec2( 0.38, 0.92), vec2(-0.92, 0.38), vec2(-0.38,-0.92), vec2( 0.92,-0.38)
);

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float linearizeDepth(float d, float n, float f) {
    return (n * f) / max(f - d * (f - n), 1e-4);
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float computeDepthSSAO(vec2 uv, float nearP, float farP) {
    float rawD = texture(uDepth, uv).r;
    if (rawD >= 0.9999) return 1.0;
    float cD = linearizeDepth(rawD, nearP, farP);
    if (cD > farP * 0.75) return 1.0;

    float ang = hash21(gl_FragCoord.xy) * 6.2831853;
    mat2 rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
    float radiusUV = clamp(0.016 * (9.0 / max(cD, 1.5)), 0.003, 0.026);
    float aspect = pc.screenInfo.y / max(pc.screenInfo.x, 1e-5);
    float occ = 0.0;

    for (int i = 0; i < 12; ++i) {
        float ring = (i < 4) ? 0.45 : (i < 8) ? 0.78 : 1.0;
        vec2 off = (rot * SSAO_DIRS[i]) * (radiusUV * ring);
        off.x /= max(aspect, 0.2);
        vec2 suv = clamp(uv + off, vec2(0.001), vec2(0.999));
        float sD = linearizeDepth(texture(uDepth, suv).r, nearP, farP);
        float diff = cD - sD;
        if (diff > 0.08 && diff < 3.6) {
            occ += (1.0 - smoothstep(0.08, 3.6, diff));
        }
    }
    return clamp(1.0 - (occ / 12.0) * 1.15, 0.28, 1.0);
}

void main() {
    int mode = int(floor(pc.params.x + 0.5));

    // Mode 0: HDR Bright-Pass Extraction (drives real Bloom on Io lava, Sun, geyser, lasers & rover lights!)
    if (mode == 0) {
        vec3 c = texture(uTex0, inUV).rgb;
        float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
        float soft = smoothstep(0.82, 1.65, lum);
        outFragColor = vec4(c * soft, 1.0);
        return;
    }

    // Mode 1/2: Separable Gaussian Blur (Horizontal / Vertical)
    if (mode == 1 || mode == 2) {
        vec2 dir = (mode == 1) ? vec2(pc.screenInfo.x * 1.4, 0.0) : vec2(0.0, pc.screenInfo.y * 1.4);
        vec3 sum = texture(uTex0, inUV).rgb * WEIGHTS[0];
        for (int i = 1; i < 5; ++i) {
            sum += texture(uTex0, inUV + dir * float(i)).rgb * WEIGHTS[i];
            sum += texture(uTex0, inUV - dir * float(i)).rgb * WEIGHTS[i];
        }
        outFragColor = vec4(sum, 1.0);
        return;
    }

    // Mode 3: Final Composite (HDR Scene * Depth-SSAO + HDR Bloom + ACES + Subtle Vignette + Film Grain)
    vec3 hdr = texture(uTex0, inUV).rgb;
    if (pc.params.z > 0.01) {
        float ao = computeDepthSSAO(inUV, pc.screenInfo.z, pc.screenInfo.w);
        hdr *= mix(1.0, ao, pc.params.z);
    }
    vec3 bloom = texture(uTex1, inUV).rgb;
    hdr += bloom * pc.params.y;

    vec3 col = acesToneMap(hdr * 1.06);
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    col *= mix(vec3(0.92, 0.95, 1.06), vec3(1.04, 0.99, 0.92), smoothstep(0.08, 0.78, lum));

    // Subtle cinematic vignette & film grain
    vec2 vigUV = inUV * 2.0 - 1.0;
    float vig = 1.0 - dot(vigUV, vigUV) * 0.16;
    float grain = (hash21(gl_FragCoord.xy + fract(pc.params.w) * 37.0) - 0.5) * 0.010;
    outFragColor = vec4(clamp(col * vig + vec3(grain), 0.0, 1.0), 1.0);
}
