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

layout(set = 0, binding = 1) uniform sampler2DArray uAlbedoArray;
layout(set = 0, binding = 2) uniform sampler2DArray uNormalArray;
layout(set = 0, binding = 3) uniform sampler2D uShadowMap;
layout(set = 0, binding = 4) uniform sampler2D uReflectionMap;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inWorldNormal;
layout(location = 2) in vec3 inObjPos;
layout(location = 3) in vec2 inUV;
layout(location = 4) in vec4 inColor;
layout(location = 5) in vec4 inMatParams;
layout(location = 6) in vec4 inShadowCoord;
layout(location = 7) in vec3 inObjLightDir;

layout(location = 0) out vec4 outFragColor;

const float PI = 3.14159265359;

const vec2 POISSON8[8] = vec2[](
    vec2(-0.7071,  0.7071), vec2(-0.0000, -0.8750), vec2( 0.5303,  0.5303), vec2(-0.6250, -0.0000),
    vec2( 0.3536, -0.3536), vec2(-0.0000,  0.3750), vec2(-0.1768, -0.1768), vec2( 0.1250,  0.0000)
);

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float vnoise(vec3 x) {
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(mix(hash31(i + vec3(0,0,0)), hash31(i + vec3(1,0,0)), f.x),
            mix(hash31(i + vec3(0,1,0)), hash31(i + vec3(1,1,0)), f.x), f.y),
        mix(mix(hash31(i + vec3(0,0,1)), hash31(i + vec3(1,0,1)), f.x),
            mix(hash31(i + vec3(0,1,1)), hash31(i + vec3(1,1,1)), f.x), f.y),
        f.z);
}

float fbm3(vec3 p) {
    float v = 0.50 * vnoise(p);
    p = p * 2.07 + vec3(1.7, 9.2, 4.1);
    v += 0.25 * vnoise(p);
    p = p * 2.11 + vec3(5.3, 2.8, 7.4);
    v += 0.125 * vnoise(p);
    return v / 0.875;
}

// Fast 2D Voronoi crack distance for Io cooled obsidian lava crust plates
vec2 voronoi2(vec2 p) {
    vec2 n = floor(p);
    vec2 f = fract(p);
    float d1 = 8.0, d2 = 8.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = vec2(hash21(n + g), hash21(n + g + vec2(17.1, 31.7)));
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < d1) { d2 = d1; d1 = d; }
            else if (d < d2) { d2 = d; }
        }
    }
    return vec2(sqrt(d1), sqrt(d2) - sqrt(d1));
}

// Reconstruct full tangent-space normal from packed (nx, ny, height, roughness) texture
vec3 unpackTexNormal(vec2 rg, float scale) {
    vec2 xy = (rg * 2.0 - 1.0) * scale;
    float z = sqrt(max(0.0, 1.0 - min(dot(xy, xy), 0.999)));
    return normalize(vec3(xy, z));
}

vec3 applyTBN(vec3 N, vec3 tn) {
    vec3 up = (abs(N.y) < 0.985) ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    return normalize(T * tn.x + B * tn.y + N * tn.z);
}

// True Parallax Occlusion Mapping (POM) using packed height in uNormalArray.b!
vec2 parallaxOcclusionUV(vec2 uv, float layer, vec3 viewTS, int steps, float depthScale) {
    float layerDepth = 1.0 / float(steps);
    vec2 deltaUV = (viewTS.xy / max(viewTS.z, 0.25)) * depthScale / float(steps);
    vec2 curUV = uv;
    float curLayerDepth = 0.0;
    float curMapH = 1.0 - texture(uNormalArray, vec3(curUV, layer)).b;

    for (int i = 0; i < 10; ++i) {
        if (i >= steps || curLayerDepth >= curMapH) break;
        curUV -= deltaUV;
        curMapH = 1.0 - texture(uNormalArray, vec3(curUV, layer)).b;
        curLayerDepth += layerDepth;
    }
    vec2 prevUV = curUV + deltaUV;
    float afterD = curMapH - curLayerDepth;
    float beforeD = (1.0 - texture(uNormalArray, vec3(prevUV, layer)).b) - (curLayerDepth - layerDepth);
    float w = clamp(afterD / max(afterD - beforeD, 1e-4), 0.0, 1.0);
    return mix(curUV, prevUV, w);
}

vec3 cookTorrance(vec3 N, vec3 V, vec3 L, vec3 albedo, float roughness, float metallic) {
    vec3 H = normalize(L + V);
    float ndl = max(dot(N, L), 0.0);
    float ndv = max(dot(N, V), 0.001);
    float ndh = max(dot(N, H), 0.0);
    float hdv = max(dot(H, V), 0.0);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = F0 + (1.0 - F0) * pow(clamp(1.0 - hdv, 0.0, 1.0), 5.0);
    float a = clamp(roughness, 0.05, 1.0);
    float a2 = a * a;
    float denom = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * denom * denom);
    float k = ((a + 1.0) * (a + 1.0)) * 0.125;
    float G = (ndv / (ndv * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k));
    vec3 spec = (D * G * F) / max(4.0 * ndv * ndl, 0.001);
    return ((vec3(1.0) - F) * (1.0 - metallic) * albedo / PI + spec) * ndl;
}

float sampleShadow(vec3 geomN, vec3 L, int preset) {
    if (preset <= 0 || ubo.lightDir.w > 0.5) return 1.0;
    vec3 sc = inShadowCoord.xyz / max(inShadowCoord.w, 1e-5);
    sc.xy = sc.xy * 0.5 + 0.5;
    if (sc.x <= 0.0 || sc.x >= 1.0 || sc.y <= 0.0 || sc.y >= 1.0 || sc.z <= 0.0 || sc.z >= 1.0) return 1.0;
    float bias = max(0.0013 * (1.0 - max(dot(geomN, L), 0.0)), 0.00032);
    float edgeFade = smoothstep(0.0, 0.08, min(min(sc.x, 1.0 - sc.x), min(sc.y, 1.0 - sc.y)));
    if (preset == 1) {
        return mix(1.0, ((sc.z - bias) <= texture(uShadowMap, sc.xy).r) ? 1.0 : 0.0, edgeFade);
    }
    float ang = hash21(gl_FragCoord.xy) * 6.2831853;
    mat2 rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
    float r = 2.0 / 2048.0;
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) {
        sum += ((sc.z - bias) <= texture(uShadowMap, sc.xy + (rot * POISSON8[i]) * r).r) ? 1.0 : 0.0;
    }
    return mix(1.0, sum * 0.125, edgeFade);
}

vec4 evalCassiniRing(float r, bool isSaturn) {
    if (!isSaturn) {
        float t = clamp((r - 1.12) / (1.46 - 1.12), 0.0, 1.0);
        float band = 0.35 + 0.65 * pow(sin(t * 24.0) * 0.5 + 0.5, 2.0);
        return vec4(inColor.rgb * (0.8 + 0.3 * band), band * smoothstep(0.0, 0.12, t) * smoothstep(1.0, 0.85, t) * 0.35);
    }
    float t = clamp((r - 1.48) / (2.55 - 1.48), 0.0, 1.0);
    float edge = smoothstep(0.0, 0.025, t) * smoothstep(1.0, 0.985, t);
    float ringlets = 0.78 + 0.14 * sin(t * 220.0) + 0.08 * sin(t * 95.0 + 1.2) + 0.05 * cos(t * 420.0);
    float inC = 1.0 - smoothstep(0.18, 0.20, t);
    float inB = smoothstep(0.18, 0.205, t) * (1.0 - smoothstep(0.545, 0.562, t));
    float inA = smoothstep(0.625, 0.642, t) * (1.0 - smoothstep(0.925, 0.945, t));
    float enckeGap = smoothstep(0.845, 0.854, t) * (1.0 - smoothstep(0.866, 0.875, t));
    float inF = smoothstep(0.960, 0.968, t) * (1.0 - smoothstep(0.978, 0.988, t));
    vec3 colC = vec3(0.46, 0.42, 0.37);
    vec3 colB = mix(vec3(0.86, 0.80, 0.66), vec3(0.96, 0.91, 0.78), ringlets);
    vec3 colA = mix(vec3(0.66, 0.62, 0.54), vec3(0.78, 0.73, 0.64), ringlets);
    vec3 col = colC * inC + colB * inB + colA * inA * (1.0 - enckeGap * 0.85) + vec3(0.82, 0.78, 0.70) * inF;
    float alpha = (0.24 * inC + 0.90 * inB + 0.62 * inA * (1.0 - enckeGap * 0.90) + 0.38 * inF) * edge * ringlets;
    return vec4(col, clamp(alpha, 0.0, 0.96));
}

void main() {
    // Reflection pass clip plane (removes terrain submerged beneath Kraken Mare)
    if (ubo.reflClip.x > 0.5 && inWorldPos.y < ubo.reflClip.y) discard;

    int preset = int(floor(ubo.params2.w + 0.5));
    int cls = int(floor(inMatParams.w + 0.5));
    int texLayer = int(floor(inMatParams.x + 0.5));

    if (cls == 5) {
        float r2 = dot(inObjPos.xy, inObjPos.xy);
        if (r2 > 1.0) discard;
        outFragColor = vec4(inColor.rgb, clamp(exp(-r2 * 4.8) * inObjPos.z * ubo.params2.y, 0.0, 1.0));
        return;
    }
    if (cls == 4) {
        float r2 = dot(inObjPos.xz, inObjPos.xz);
        if (r2 > 1.0) discard;
        outFragColor = vec4(0.01, 0.014, 0.024, exp(-r2 * 3.4) * (preset >= 2 ? 0.62 : 0.48));
        return;
    }
    if (cls == 1) {
        if (texLayer == 0) {
            float t = ubo.params.x * 0.42;
            float n = fbm3(normalize(inObjPos) * 4.5 + vec3(t, -t * 0.6, t * 0.35));
            vec3 texCol = texture(uAlbedoArray, vec3(inUV.x, clamp(inUV.y, 0.005, 0.995), 0.0)).rgb;
            outFragColor = vec4(mix(texCol, vec3(2.8, 2.3, 1.1), smoothstep(0.35, 0.85, n)) * 1.4, 1.0);
        } else {
            outFragColor = inColor;
        }
        return;
    }

    vec3 camPos = -transpose(mat3(ubo.view)) * ubo.view[3].xyz;
    vec3 toCam = camPos - inWorldPos;
    float camDist = length(toCam);
    vec3 V = toCam / max(camDist, 1e-5);
    vec3 geomN = normalize(inWorldNormal);
    vec3 N = geomN;
    vec3 L = (ubo.lightDir.w > 0.5) ? normalize(-inWorldPos) : normalize(ubo.lightDir.xyz);

    if (cls == 13) { // Europa cryo-geyser HDR vapor plume
        float h = clamp(inObjPos.y + 0.5, 0.0, 1.0);
        float billow = fbm3(vec3(inObjPos.x * 2.2, inObjPos.y * 3.0 - ubo.params.x * 2.4, inObjPos.z * 2.2));
        float density = pow(clamp(abs(dot(geomN, V)), 0.0, 1.0), 1.75) * smoothstep(0.0, 0.10, h) * smoothstep(1.0, 0.25, h) * (0.45 + 0.85 * billow) * inColor.a;
        outFragColor = vec4(mix(inColor.rgb, vec3(1.6, 1.85, 2.1), billow * 0.65), clamp(density * 0.88, 0.0, 0.88));
        return;
    }
    if (cls == 6) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        outFragColor = vec4(inColor.rgb, clamp((pow(ndv, 4.8) * 0.50 + pow(ndv, 2.3) * 0.12) * smoothstep(0.0, 0.34, ndv) * ubo.params2.y, 0.0, 0.82));
        return;
    }
    if (cls == 7) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float litSide = 0.05 + 0.95 * smoothstep(-0.18, 0.68, dot(N, L));
        outFragColor = vec4(inColor.rgb, clamp(pow(1.0 - ndv, 4.8) * smoothstep(0.0, 0.24, ndv) * 0.44 * litSide * ubo.params2.y, 0.0, 0.62));
        return;
    }
    if (cls == 2) {
        vec3 dir = normalize(inObjPos);
        vec3 horizon = ubo.fogColor.rgb;
        vec3 zenith = inColor.rgb;
        vec3 sky = mix(horizon, zenith, pow(clamp(dir.y, 0.0, 1.0), 0.52));
        sky = mix(horizon * 0.42, sky, smoothstep(0.40, 0.52, clamp(dir.y * 0.5 + 0.5, 0.0, 1.0)));
        float sunAmt = max(dot(dir, L), 0.0);
        sky += vec3(1.0, 0.82, 0.52) * (pow(sunAmt, 14.0) * 0.26 + pow(sunAmt, 96.0) * 0.95);
        sky += horizon * (exp(-abs(dir.y) * 11.0) * 0.14);
        sky += vec3(1.8, 1.4, 0.8) * (ubo.params2.z * 0.25 * exp(-abs(dir.y) * 6.0));
        outFragColor = vec4(sky, 1.0);
        return;
    }
    if (cls == 3) {
        float t = ubo.params.x * 0.14;
        vec2 uv = vec2(inWorldPos.x * 0.008 + t * 0.06, inWorldPos.z * 0.028);
        float shear = (fbm3(vec3(uv * vec2(1.4, 2.2), ubo.params.y * 0.4)) - 0.5) * 0.52;
        float b1 = sin((uv.y * 6.5 + shear * 2.4) * PI) * 0.5 + 0.5;
        float b2 = sin((uv.y * 15.0 - shear * 1.6 + t * 0.18) * PI) * 0.5 + 0.5;
        vec3 col = mix(inColor.rgb * 0.36, mix(inColor.rgb * 1.18, vec3(0.95, 0.89, 0.78), 0.26), b1 * 0.68 + b2 * 0.32);
        col *= 0.54 + 0.46 * max(dot(vec3(0, 1, 0), L), 0.16);
        float flashZone = smoothstep(0.55, 0.90, vnoise(vec3(inWorldPos.xz * 0.025, floor(ubo.params.x * 0.45))));
        col += vec3(2.8, 2.3, 1.3) * (ubo.params2.z * flashZone);
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w * 0.82, 0.0001), 1.65));
        outFragColor = vec4(mix(col, ubo.fogColor.rgb, clamp(fogAmt, 0.0, 0.98)), 1.0);
        return;
    }
    if (cls == 11) {
        float tread = 0.5 + 0.5 * sin(inUV.y * 20.0);
        float edge = smoothstep(0.0, 0.22, inUV.x) * smoothstep(1.0, 0.78, inUV.x)
                   * smoothstep(0.0, 0.15, inUV.y) * smoothstep(1.0, 0.85, inUV.y);
        float fogAmt = (ubo.fogColor.w > 0.0) ? (1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65))) : 0.0;
        outFragColor = vec4(mix(inColor.rgb, ubo.fogColor.rgb, clamp(fogAmt, 0.0, 0.98)),
                            inColor.a * edge * (0.45 + 0.55 * tread) * (1.0 - clamp(fogAmt, 0.0, 0.98)));
        return;
    }
    if (cls == 12) {
        vec4 ring = evalCassiniRing(length(inObjPos.xz), texLayer == 9);
        if (ring.a < 0.01) discard;
        vec3 objL = normalize(inObjLightDir);
        float b = dot(inObjPos, objL);
        float planetShadow = (b < 0.0) ? smoothstep(0.965, 1.025, sqrt(max(dot(inObjPos, inObjPos) - b * b, 0.0))) : 1.0;
        vec3 col = ring.rgb * (0.04 + 1.05 * (0.28 + 0.72 * abs(dot(geomN, L))) * planetShadow);
        if (ubo.lightDir.w < 0.5 && ubo.fogColor.w > 0.012) {
            col = mix(col, ubo.fogColor.rgb * 0.78, clamp((ubo.fogColor.w - 0.010) * 42.0, 0.0, 0.62));
        }
        outFragColor = vec4(col, ring.a * inColor.a);
        return;
    }

    // 9: REALISTIC IO MOLTEN SILICATE LAVA LAKE (1400 K Blackbody Cracks + HDR Bloom!)
    if (cls == 9) {
        float t = ubo.params.x * 0.16;
        vec2 luv = inWorldPos.xz * 0.24;
        vec2 warp = vec2(fbm3(vec3(luv * 0.8, t * 0.4)), fbm3(vec3(luv * 0.8 + 5.1, -t * 0.35))) - 0.5;
        vec2 v1 = voronoi2(luv * 1.4 + warp * 0.85 + vec2(t * 0.12, -t * 0.08));
        vec2 v2 = voronoi2(luv * 3.1 - warp * 0.60 + vec2(-t * 0.09, t * 0.14));
        float crack = 1.0 - smoothstep(0.02, 0.22, min(v1.y, v2.y * 1.35));
        float hot = clamp(crack * (0.75 + 0.45 * vnoise(vec3(luv * 4.5, t * 2.5))), 0.0, 1.0);
        // Physical blackbody ramp (dark obsidian plate -> crimson -> molten orange -> incandescent white-yellow!)
        vec3 plateCol = vec3(0.032, 0.026, 0.024) * (0.6 + 0.8 * vnoise(vec3(luv * 6.0, 0.0)));
        vec3 magma = mix(vec3(0.55, 0.03, 0.005), vec3(2.4, 0.55, 0.04), smoothstep(0.05, 0.45, hot));
        magma = mix(magma, vec3(4.5, 2.9, 0.9), smoothstep(0.55, 0.95, hot)); // Intense HDR drives real Bloom!
        vec3 col = mix(plateCol, magma, smoothstep(0.04, 0.38, crack));
        // Glossy specular sheen on cooled dark obsidian lava crust
        vec3 H = normalize(L + V);
        col += vec3(0.9, 0.7, 0.5) * pow(max(dot(geomN, H), 0.0), 42.0) * 0.22 * (1.0 - crack);
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65));
        outFragColor = vec4(mix(col, ubo.fogColor.rgb, clamp(fogAmt, 0.0, 0.98)), 1.0);
        return;
    }

    // 8: PHOTOREALISTIC BLACK HYDROCARBON LAKE (Kraken Mare!) with 3D Waves + Planar Reflection of Saturn!
    if (cls == 8) {
        float t = ubo.params.x * 0.95;
        vec2 wp = inWorldPos.xz;
        // 4 layered crisp scrolling capillary wavelets (NO pebble dirt texture!)
        vec3 nw = vec3(
            0.14 * cos(wp.x * 1.15 + wp.y * 0.55 - t * 1.6)
          - 0.10 * cos(wp.x * 1.85 - wp.y * 1.20 + t * 2.1)
          + 0.07 * cos(wp.x * 3.40 + wp.y * 2.10 - t * 2.9)
          + 0.04 * (vnoise(vec3(wp * 4.5, t * 0.9)) - 0.5),
            1.0,
            0.12 * sin(wp.x * 0.85 + wp.y * 1.35 - t * 1.7)
          + 0.09 * sin(wp.x * 1.45 - wp.y * 2.05 + t * 2.3)
          - 0.06 * sin(wp.x * 2.90 + wp.y * 3.30 - t * 3.1));
        N = normalize(geomN * 0.82 + normalize(nw) * 0.58);

        // True Mirrored Planar Reflection of Saturn, Cassini Rings, Sky & Cliffs!
        vec4 rc = ubo.reflVP * vec4(inWorldPos, 1.0);
        vec2 ruv = (rc.xy / max(rc.w, 1e-4)) * 0.5 + 0.5;
        vec2 distort = N.xz * 0.068;
        vec3 planarRefl = texture(uReflectionMap, clamp(ruv + distort, vec2(0.002), vec2(0.998))).rgb;

        // Schlick Fresnel for oily dark hydrocarbon liquid (pitch-black straight down, sharp mirror at grazing angle!)
        float ndv = clamp(dot(N, V), 0.0, 1.0);
        float fresnel = 0.04 + 0.94 * pow(1.0 - ndv, 4.2);
        vec3 oilBlack = vec3(0.004, 0.003, 0.0025); // Deep pitch-black liquid methane!

        // Crisp HDR solar glitter shimmering across black ripples
        vec3 H = normalize(L + V);
        float glint = pow(max(dot(N, H), 0.0), 220.0) * 6.5 + pow(max(dot(N, H), 0.0), 42.0) * 0.35;
        vec3 col = mix(oilBlack, planarRefl * 0.92, clamp(fresnel * 1.08, 0.04, 0.96))
                 + vec3(1.6, 1.05, 0.45) * glint;

        // Subtle pale orange methane froth highlights on sharp Gerstner wave crests
        float crest = smoothstep(0.09, 0.23, inWorldPos.y - (-0.70));
        col += ubo.fogColor.rgb * (crest * 0.14);

        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w * 0.92, 0.0001), 1.65));
        outFragColor = vec4(mix(col, ubo.fogColor.rgb, clamp(fogAmt, 0.0, 0.98)), 1.0);
        return;
    }

    // --- Standard PBR Material Path (0 = World/Terrain/Props, 10 = Sky-Dome Background Planet) ---
    bool isSkyPlanet = (cls == 10);
    vec3 albedo = inColor.rgb;
    float roughness = clamp(inMatParams.z, 0.05, 1.0);
    float metallic = 0.0;
    vec3 cityLights = vec3(0.0);
    float ringShadowOnSaturn = 1.0;

    if (texLayer >= 0) {
        if (texLayer <= 14) {
            vec2 suv = vec2(inUV.x, clamp(inUV.y, 0.005, 0.995));
            albedo *= texture(uAlbedoArray, vec3(suv, float(texLayer))).rgb;
            vec4 nr = texture(uNormalArray, vec3(suv, float(texLayer)));
            roughness = nr.a;
            if (preset >= 1) N = applyTBN(N, unpackTexNormal(nr.rg, 0.78));

            if (texLayer == 9) {
                vec3 objL = normalize(inObjLightDir);
                if (abs(objL.y) > 0.01) {
                    float tHit = -inObjPos.y / objL.y;
                    if (tHit > 0.0) {
                        float rr = length((inObjPos + objL * tHit).xz);
                        if (rr > 1.48 && rr < 2.55) ringShadowOnSaturn = 1.0 - evalCassiniRing(rr, true).a * 0.78;
                    }
                }
            }
            if (texLayer == 3) {
                vec3 op = normalize(inObjPos);
                float earthOcean = 1.0 - smoothstep(0.25, 0.65, roughness);
                vec3 ct = vec3(ubo.params.x * 0.014, 0.0, -ubo.params.x * 0.006);
                vec3 cw = vec3(op.x * 1.4, op.y * 2.3, op.z * 1.4) + ct;
                float cWarp = (fbm3(cw * 1.25 + vec3(2.4)) - 0.5) * 0.85;
                float cloud = smoothstep(0.42, 0.72, fbm3(cw * 2.3 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7)));
                vec3 cws = vec3(normalize(op - L * 0.045).x * 1.4, normalize(op - L * 0.045).y * 2.3, normalize(op - L * 0.045).z * 1.4) + ct;
                albedo *= 1.0 - smoothstep(0.43, 0.72, fbm3(cws * 2.3 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7))) * (1.0 - cloud) * 0.30;
                albedo = mix(albedo, vec3(0.92, 0.94, 0.97), cloud * 0.84);
                roughness = mix(roughness, 0.88, cloud);
                float nightMask = smoothstep(-0.08, -0.34, dot(geomN, L));
                cityLights = vec3(1.6, 1.0, 0.35) * (nightMask * (1.0 - earthOcean) * smoothstep(0.58, 0.76, fbm3(op * 14.0 + vec3(3.7, 1.2, 8.1))) * (1.0 - cloud * 0.8) * 0.25);
            }
        } else {
            vec3 wp = inWorldPos;
            float uvS = inMatParams.y * 0.12;
            vec2 uvXZ = wp.xz * uvS;
            vec2 uvCliff = vec2((wp.x + wp.z) * uvS * 0.75, wp.y * uvS * 1.05);
            float cliffBlend = smoothstep(0.76, 0.42, abs(geomN.y));

            // REAL Parallax Occlusion Mapping (POM) on close ground & deck plates!
            if (preset >= 1 && camDist < 28.0 && cliffBlend < 0.35 && ubo.reflClip.x < 0.5) {
                vec3 up = (abs(geomN.y) < 0.985) ? vec3(0, 1, 0) : vec3(0, 0, 1);
                vec3 T = normalize(cross(up, geomN));
                vec3 B = cross(geomN, T);
                vec3 viewTS = vec3(dot(V, T), dot(V, B), dot(V, geomN));
                int steps = (preset >= 2) ? 9 : 4;
                float depthScale = (texLayer == 23) ? 0.045 : 0.065;
                uvXZ = parallaxOcclusionUV(uvXZ, float(texLayer), viewTS, steps, depthScale * (1.0 - smoothstep(14.0, 28.0, camDist)));
            }

            vec3 texAlb = mix(texture(uAlbedoArray, vec3(uvXZ, float(texLayer))).rgb,
                              texture(uAlbedoArray, vec3(uvCliff, float(texLayer))).rgb, cliffBlend);
            vec4 nr = mix(texture(uNormalArray, vec3(uvXZ, float(texLayer))),
                          texture(uNormalArray, vec3(uvCliff, float(texLayer))), cliffBlend);
            albedo *= texAlb;
            roughness = nr.a;
            if (preset >= 1) N = applyTBN(N, unpackTexNormal(nr.rg, 0.85));

            if (inMatParams.y > 1.2) {
                float seed = ubo.params.y;
                if (abs(seed - 6.0) < 0.1) {
                    float strata = 0.85 + 0.18 * sin(wp.y * 3.8 + texAlb.r * 2.5);
                    albedo *= strata;
                    albedo = mix(albedo, albedo * vec3(0.74, 0.56, 0.48), smoothstep(-0.8, -6.5, wp.y) * 0.65);
                    albedo = mix(albedo, vec3(0.28, 0.20, 0.18), smoothstep(5.0, 18.0, wp.y) * 0.55);
                } else if (abs(seed - 14.0) < 0.1) {
                    albedo = mix(albedo, vec3(0.46, 0.22, 0.15), clamp((smoothstep(1.2, 8.0, wp.y) + cliffBlend * 0.45) * 0.78, 0.0, 0.88));
                } else if (abs(seed - 15.0) < 0.1) {
                    albedo = mix(albedo, vec3(0.74, 0.76, 0.80), cliffBlend * smoothstep(2.0, -8.0, wp.y) * 0.55);
                    albedo = mix(albedo, vec3(0.36, 0.18, 0.14), smoothstep(-16.0, -34.0, wp.z) * 0.76);
                } else if (abs(seed - 11.0) < 0.1) {
                    // Glossy pitch-dark wet beach strip right where Kraken Mare waves lap onto shore!
                    float wet = smoothstep(0.15, -0.78, wp.y);
                    albedo = mix(albedo, albedo * 0.22, wet * 0.90);
                    roughness = mix(roughness, 0.09, wet);
                }
                if (ubo.params2.x > 0.5) {
                    float dFocus = length(wp.xz - ubo.params.zw);
                    float mask = 1.0 - smoothstep(6.0, 14.0, dFocus);
                    vec2 gf = abs(fract(wp.xz * 0.5 - 0.5) - 0.5) / max(fwidth(wp.xz * 0.5), vec2(0.01));
                    albedo = mix(albedo, albedo * 0.74 + vec3(0.18, 0.72, 0.88), ((1.0 - min(min(gf.x, gf.y), 1.0)) * 0.15 + (1.0 - smoothstep(0.04, 0.16, abs(dFocus - 8.0))) * 0.30) * mask);
                }
            }
            if (texLayer == 23) {
                metallic = 0.55;
                float conduit = 1.0 - smoothstep(0.06, 0.16, abs(length(wp.xz) - 10.5));
                float edgeTrim = smoothstep(22.4, 22.8, max(abs(wp.x), abs(wp.z))) * (1.0 - smoothstep(23.1, 23.4, max(abs(wp.x), abs(wp.z))));
                cityLights += vec3(0.24, 1.4, 1.9) * conduit * 0.65 + vec3(1.8, 1.1, 0.24) * edgeTrim * 0.85;
            }
        }
    } else {
        metallic = (roughness < 0.36) ? 0.65 : 0.10;
    }

    float shadow = isSkyPlanet ? ringShadowOnSaturn : (sampleShadow(geomN, L, preset) * ringShadowOnSaturn);
    vec3 sunCol = (ubo.lightDir.w > 0.5) ? vec3(3.0) : (isSkyPlanet ? vec3(2.75) : vec3(3.15, 2.95, 2.65));
    vec3 direct = cookTorrance(N, V, L, albedo, roughness, metallic) * sunCol * shadow;

    float hemi = 0.5 + 0.5 * N.y;
    vec3 ambCol = (ubo.lightDir.w > 0.5) ? vec3(0.035, 0.042, 0.065)
        : isSkyPlanet ? vec3(0.008, 0.010, 0.016)
        : mix(vec3(0.04, 0.045, 0.065), max(ubo.fogColor.rgb * 0.24, vec3(0.03, 0.04, 0.06)), hemi);
    vec3 col = albedo * ambCol + direct + cityLights;

    if (texLayer == 3 || texLayer == 13 || isSkyPlanet || ubo.lightDir.w > 0.5) {
        float fresnel = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), (texLayer == 13) ? 5.2 : 4.2);
        vec3 rCol = (texLayer == 3) ? vec3(0.32, 0.64, 1.0) : (texLayer == 13) ? vec3(0.42, 0.76, 1.0) : mix(albedo, vec3(0.80, 0.90, 1.0), 0.45);
        float rStr = (texLayer == 3) ? 0.55 : (texLayer == 13) ? 0.65 : (isSkyPlanet ? 0.18 : 0.26);
        float limbMask = (texLayer == 13 && isSkyPlanet) ? (0.45 + 0.55 * smoothstep(-0.25, 0.65, dot(geomN, L))) : smoothstep(-0.10, 0.65, dot(geomN, L));
        col += rCol * fresnel * rStr * limbMask;
    }

    if (ubo.spotPos.w > 0.01 && ubo.lightDir.w < 0.5 && !isSkyPlanet) {
        vec3 toS = ubo.spotPos.xyz - inWorldPos;
        float sd = length(toS);
        if (sd < 32.0) {
            vec3 sL = toS / max(sd, 1e-4);
            float cone = smoothstep(ubo.spotDir.w - 0.14, ubo.spotDir.w + 0.04, dot(-sL, normalize(ubo.spotDir.xyz)));
            col += cookTorrance(N, V, sL, albedo, max(roughness, 0.20), metallic) * vec3(1.0, 0.95, 0.85) * (cone * ubo.spotPos.w * 5.8 / (1.0 + sd * sd * 0.042));
        }
    }

    if (preset >= 1 && ubo.lightDir.w < 0.5 && !isSkyPlanet) {
        for (int i = 0; i < 4; ++i) {
            float power = ubo.anomalyPos[i].w;
            if (power <= 0.01) continue;
            vec3 toL = (ubo.anomalyPos[i].xyz + vec3(0.0, 1.4, 0.0)) - inWorldPos;
            float att = power / (1.0 + (dot(toL, toL) + 1.2) * 0.18);
            if (att > 0.015) col += cookTorrance(N, V, normalize(toL), albedo, max(roughness, 0.25), metallic) * vec3(1.0, 0.72, 0.28) * (att * 3.0);
        }
    }

    if (isSkyPlanet) {
        if (ubo.fogColor.w > 0.012) col = mix(col, ubo.fogColor.rgb * 0.76, clamp((ubo.fogColor.w - 0.010) * 42.0, 0.0, 0.62));
    } else if (ubo.fogColor.w > 0.0) {
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65));
        col = mix(col, ubo.fogColor.rgb, clamp(fogAmt, 0.0, 0.98));
    }

    // Linear HDR output -> ss_post.frag applies Depth-SSAO + HDR Bloom + ACES + Vignette!
    outFragColor = vec4(max(col, vec3(0.0)), inColor.a);
}
