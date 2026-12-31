#version 450

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    mat4 lightSpaceVP;
    vec4 lightDir;      // xyz = dir toward light, w = mode (1.0 Strategic, 0.0 Surface/EVA)
    vec4 fogColor;      // rgb = horizon/fog color, w = fog density
    vec4 params;        // x = simTime, y = planetSeed (bodyIdx+1), z = focusX, w = focusZ
    vec4 params2;       // x = showTacGrid, y = glowScale, z = lightningFlash, w = graphicsPreset
    vec4 spotPos;       // xyz = lamp world pos, w = intensity
    vec4 spotDir;       // xyz = lamp dir, w = cosCutoff
    vec4 anomalyPos[4]; // xyz = site pos, w = intensity
} ubo;

layout(set = 0, binding = 1) uniform sampler2DArray uAlbedoArray;
layout(set = 0, binding = 2) uniform sampler2DArray uNormalArray;
layout(set = 0, binding = 3) uniform sampler2D uShadowMap;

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
    vec2(-0.7071,  0.7071),
    vec2(-0.0000, -0.8750),
    vec2( 0.5303,  0.5303),
    vec2(-0.6250, -0.0000),
    vec2( 0.3536, -0.3536),
    vec2(-0.0000,  0.3750),
    vec2(-0.1768, -0.1768),
    vec2( 0.1250,  0.0000)
);

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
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

vec3 acesToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 filmicFinish(vec3 col, float grainAmt) {
    col = acesToneMap(col * 1.10);
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    vec3 shadowTint = vec3(0.90, 0.94, 1.06);
    vec3 highTint   = vec3(1.04, 0.99, 0.92);
    col *= mix(shadowTint, highTint, smoothstep(0.06, 0.75, lum));
    float grain = (hash21(gl_FragCoord.xy + fract(ubo.params.x) * 37.0) - 0.5) * grainAmt;
    return clamp(col + vec3(grain), 0.0, 1.0);
}

vec3 cookTorrance(vec3 N, vec3 V, vec3 L, vec3 albedo, float roughness, float metallic) {
    vec3 H = normalize(L + V);
    float ndl = max(dot(N, L), 0.0);
    float ndv = max(dot(N, V), 0.001);
    float ndh = max(dot(N, H), 0.0);
    float hdv = max(dot(H, V), 0.0);

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = F0 + (1.0 - F0) * pow(clamp(1.0 - hdv, 0.0, 1.0), 5.0);

    float a = clamp(roughness, 0.06, 1.0);
    float a2 = a * a;
    float denom = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * denom * denom);

    float k = ((a + 1.0) * (a + 1.0)) * 0.125;
    float G = (ndv / (ndv * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k));

    vec3 spec = (D * G * F) / max(4.0 * ndv * ndl, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedo / PI + spec) * ndl;
}

// Smooth 8-tap rotated Poisson PCF on focused 2048x2048 shadow map (zero staircases!)
float sampleShadow(vec3 geomN, vec3 L, int preset) {
    if (preset <= 0 || ubo.lightDir.w > 0.5) return 1.0;
    vec3 sc = inShadowCoord.xyz / max(inShadowCoord.w, 1e-5);
    sc.xy = sc.xy * 0.5 + 0.5;
    if (sc.x <= 0.0 || sc.x >= 1.0 || sc.y <= 0.0 || sc.y >= 1.0 || sc.z <= 0.0 || sc.z >= 1.0) {
        return 1.0;
    }
    float bias = max(0.0013 * (1.0 - max(dot(geomN, L), 0.0)), 0.00032);
    float edgeFade = smoothstep(0.0, 0.08, min(min(sc.x, 1.0 - sc.x), min(sc.y, 1.0 - sc.y)));

    if (preset == 1) {
        float d = texture(uShadowMap, sc.xy).r;
        float lit = ((sc.z - bias) <= d) ? 1.0 : 0.0;
        return mix(1.0, lit, edgeFade);
    }

    float ang = hash21(gl_FragCoord.xy) * 6.2831853;
    float cs = cos(ang);
    float sn = sin(ang);
    mat2 rot = mat2(cs, -sn, sn, cs);
    float radius = 2.0 / 2048.0;
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) {
        float d = texture(uShadowMap, sc.xy + (rot * POISSON8[i]) * radius).r;
        sum += ((sc.z - bias) <= d) ? 1.0 : 0.0;
    }
    return mix(1.0, sum * 0.125, edgeFade);
}

vec3 applyTexNormal(vec3 N, vec3 texN, float scale) {
    vec3 tn = texN * 2.0 - 1.0;
    tn.xy *= scale;
    tn = normalize(tn);
    vec3 up = (abs(N.y) < 0.985) ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    return normalize(T * tn.x + B * tn.y + N * tn.z);
}

// Cassini-accurate Saturn & Uranus multi-band planetary rings (returns rgb = color, a = optical opacity)
vec4 evalCassiniRing(float r, bool isSaturn) {
    if (!isSaturn) {
        float t = clamp((r - 1.12) / (1.46 - 1.12), 0.0, 1.0);
        float band = 0.35 + 0.65 * pow(sin(t * 24.0) * 0.5 + 0.5, 2.0);
        float edge = smoothstep(0.0, 0.12, t) * smoothstep(1.0, 0.85, t);
        return vec4(inColor.rgb * (0.8 + 0.3 * band), band * edge * 0.35);
    }

    float t = clamp((r - 1.48) / (2.55 - 1.48), 0.0, 1.0);
    float edge = smoothstep(0.0, 0.025, t) * smoothstep(1.0, 0.985, t);

    // Fine concentric icy ringlets
    float ringlets = 0.78 + 0.14 * sin(t * 220.0) + 0.08 * sin(t * 95.0 + 1.2) + 0.05 * cos(t * 420.0);

    // C Ring (0.00..0.19): dusky translucent charcoal-tan
    float inC = 1.0 - smoothstep(0.18, 0.20, t);
    // B Ring (0.19..0.56): dense bright cream-gold ice
    float inB = smoothstep(0.18, 0.205, t) * (1.0 - smoothstep(0.545, 0.562, t));
    // Cassini Division (0.56..0.63): razor-sharp dark gap!
    // A Ring (0.63..0.94) with Encke Gap (0.85..0.87)
    float inA = smoothstep(0.625, 0.642, t) * (1.0 - smoothstep(0.925, 0.945, t));
    float enckeGap = smoothstep(0.845, 0.854, t) * (1.0 - smoothstep(0.866, 0.875, t));
    // Thin F Ring (0.962..0.986)
    float inF = smoothstep(0.960, 0.968, t) * (1.0 - smoothstep(0.978, 0.988, t));

    vec3 colC = vec3(0.46, 0.42, 0.37);
    vec3 colB = mix(vec3(0.86, 0.80, 0.66), vec3(0.96, 0.91, 0.78), ringlets);
    vec3 colA = mix(vec3(0.66, 0.62, 0.54), vec3(0.78, 0.73, 0.64), ringlets);

    vec3 col = colC * inC + colB * inB + colA * inA * (1.0 - enckeGap * 0.85) + vec3(0.82, 0.78, 0.70) * inF;
    float alpha = (0.24 * inC + 0.90 * inB + 0.62 * inA * (1.0 - enckeGap * 0.90) + 0.38 * inF) * edge * ringlets;
    return vec4(col, clamp(alpha, 0.0, 0.96));
}

void main() {
    int preset = int(floor(ubo.params2.w + 0.5)); // 0=LOW, 1=MED, 2=HIGH
    int cls = int(floor(inMatParams.w + 0.5));
    int texLayer = int(floor(inMatParams.x + 0.5));

    // 5: Soft radial particle quad
    if (cls == 5) {
        float r2 = dot(inObjPos.xy, inObjPos.xy);
        if (r2 > 1.0) discard;
        float glow = exp(-r2 * 4.8) * inObjPos.z * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(glow, 0.0, 1.0));
        return;
    }

    // 4: Soft dark contact-shadow disc
    if (cls == 4) {
        float r2 = dot(inObjPos.xz, inObjPos.xz);
        if (r2 > 1.0) discard;
        float s = exp(-r2 * 3.4) * (preset >= 2 ? 0.62 : 0.48);
        outFragColor = vec4(0.01, 0.014, 0.024, s);
        return;
    }

    // 1: Unlit / Emissive (Stars, Beams, LEDs, Sol plasma)
    if (cls == 1) {
        if (texLayer == 0) {
            float t = ubo.params.x * 0.42;
            vec3 p = normalize(inObjPos) * 4.5;
            float n = fbm3(p + vec3(t, -t * 0.6, t * 0.35));
            vec3 texCol = texture(uAlbedoArray, vec3(inUV.x, clamp(inUV.y, 0.005, 0.995), 0.0)).rgb;
            vec3 col = mix(texCol, vec3(1.0, 0.95, 0.58), smoothstep(0.35, 0.85, n));
            outFragColor = vec4(col, 1.0);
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
    vec3 L = (ubo.lightDir.w > 0.5)
        ? normalize(-inWorldPos)
        : normalize(ubo.lightDir.xyz);

    // 13: Europa Massive 24-Meter Erupting Cryo-Geyser Vapor Plume Column!
    if (cls == 13) {
        float h = clamp(inObjPos.y + 0.5, 0.0, 1.0); // 0 at vent base, 1 at top of plume
        float t = ubo.params.x * 2.4;
        float billow = fbm3(vec3(inObjPos.x * 2.2, inObjPos.y * 3.0 - t, inObjPos.z * 2.2));
        float edge = pow(clamp(abs(dot(geomN, V)), 0.0, 1.0), 1.75);
        float verticalFade = smoothstep(0.0, 0.10, h) * smoothstep(1.0, 0.25, h);
        float density = edge * verticalFade * (0.45 + 0.85 * billow) * inColor.a;
        vec3 col = mix(inColor.rgb, vec3(0.96, 0.99, 1.0), billow * 0.65);
        outFragColor = vec4(col, clamp(density * 0.85, 0.0, 0.85));
        return;
    }

    // 6: Smooth radial additive glow sphere
    if (cls == 6) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float core = pow(ndv, 4.8) * 0.50;
        float halo = pow(ndv, 2.3) * 0.12;
        float edgeMask = smoothstep(0.0, 0.34, ndv);
        float intensity = (core + halo) * edgeMask * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(intensity, 0.0, 0.80));
        return;
    }

    // 7: Tight atmospheric rim on Strategic globes
    if (cls == 7) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float rim = pow(clamp(1.0 - ndv, 0.0, 1.0), 4.8) * smoothstep(0.0, 0.24, ndv);
        float litSide = 0.05 + 0.95 * smoothstep(-0.18, 0.68, dot(N, L));
        outFragColor = vec4(inColor.rgb, clamp(rim * 0.44 * litSide * ubo.params2.y, 0.0, 0.60));
        return;
    }

    // 2: Alien Sky Dome + Sun Glow + Venus Lightning Flash
    if (cls == 2) {
        vec3 dir = normalize(inObjPos);
        float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
        float up = clamp(dir.y, 0.0, 1.0);
        vec3 horizon = ubo.fogColor.rgb;
        vec3 zenith = inColor.rgb;
        if (preset >= 2) {
            zenith *= 0.62;
            horizon *= 0.84;
        }
        vec3 sky = mix(horizon, zenith, pow(up, 0.52));
        sky = mix(horizon * 0.44, sky, smoothstep(0.40, 0.52, h));
        float sunAmt = max(dot(dir, L), 0.0);
        sky += vec3(1.0, 0.82, 0.52) * (pow(sunAmt, 14.0) * 0.22 + pow(sunAmt, 96.0) * 0.65);
        sky += horizon * (exp(-abs(dir.y) * 11.0) * 0.14);
        sky += vec3(1.0, 0.85, 0.55) * (ubo.params2.z * 0.22 * exp(-abs(dir.y) * 6.0));
        outFragColor = vec4((preset >= 2) ? filmicFinish(sky, 0.008) : sky, 1.0);
        return;
    }

    // 3: Gas-Giant / Venus Sulfuric Cloud Sea below orbital deck
    if (cls == 3) {
        float t = ubo.params.x * 0.14;
        vec2 uv = vec2(inWorldPos.x * 0.008 + t * 0.06, inWorldPos.z * 0.028);
        float shear = (fbm3(vec3(uv * vec2(1.4, 2.2), ubo.params.y * 0.4)) - 0.5) * 0.52;
        float b1 = sin((uv.y * 6.5 + shear * 2.4) * PI) * 0.5 + 0.5;
        float b2 = sin((uv.y * 15.0 - shear * 1.6 + t * 0.18) * PI) * 0.5 + 0.5;
        vec3 col = mix(inColor.rgb * 0.36, mix(inColor.rgb * 1.18, vec3(0.95, 0.89, 0.78), 0.26), b1 * 0.68 + b2 * 0.32);
        col *= 0.54 + 0.46 * max(dot(vec3(0, 1, 0), L), 0.16);
        float flashZone = smoothstep(0.55, 0.90, vnoise(vec3(inWorldPos.xz * 0.025, floor(ubo.params.x * 0.45))));
        col += vec3(1.0, 0.88, 0.58) * (ubo.params2.z * flashZone * 1.25);
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w * 0.82, 0.0001), 1.65));
        col = mix(col, ubo.fogColor.rgb * ((preset >= 2) ? 0.78 : 1.0), clamp(fogAmt, 0.0, 0.98));
        if (preset >= 2) col = filmicFinish(col, 0.010);
        outFragColor = vec4(col, 1.0);
        return;
    }

    // 11: Rover Tire Treads & Astronaut Bootprints
    if (cls == 11) {
        float tread = 0.5 + 0.5 * sin(inUV.y * 20.0);
        float edgeX = smoothstep(0.0, 0.22, inUV.x) * smoothstep(1.0, 0.78, inUV.x);
        float edgeY = smoothstep(0.0, 0.15, inUV.y) * smoothstep(1.0, 0.85, inUV.y);
        float alpha = inColor.a * edgeX * edgeY * (0.45 + 0.55 * tread);
        float fogAmt = (ubo.fogColor.w > 0.0) ? (1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65))) : 0.0;
        vec3 col = mix(inColor.rgb, ubo.fogColor.rgb * ((preset >= 2) ? 0.78 : 1.0), clamp(fogAmt, 0.0, 0.98));
        outFragColor = vec4(col, alpha * (1.0 - clamp(fogAmt, 0.0, 0.98)));
        return;
    }

    // 12: REAL Cassini Planetary Ring Shader (C/B/Cassini/A/Encke/F + 3D Saturn Sphere Shadow + Sky Airlight!)
    if (cls == 12) {
        bool isSaturn = (texLayer == 9);
        float r = length(inObjPos.xz);
        vec4 ring = evalCassiniRing(r, isSaturn);
        if (ring.a < 0.01) discard;

        vec3 objL = normalize(inObjLightDir);
        float b = dot(inObjPos, objL);
        float planetShadow = 1.0;
        if (b < 0.0) {
            float d2 = dot(inObjPos, inObjPos) - b * b;
            planetShadow = smoothstep(0.965, 1.025, sqrt(max(d2, 0.0)));
        }

        // Ice rings scatter sunlit light nicely even at grazing angles
        float sunLit = 0.28 + 0.72 * abs(dot(geomN, L));
        vec3 col = ring.rgb * (0.04 + 1.05 * sunLit * planetShadow);

        // Foreground atmospheric scattering when seen through Titan's dense orange haze!
        if (ubo.lightDir.w < 0.5 && ubo.fogColor.w > 0.012) {
            vec3 airCol = ubo.fogColor.rgb * 0.74;
            col = mix(col, airCol, clamp((ubo.fogColor.w - 0.010) * 42.0, 0.0, 0.62));
        }
        outFragColor = vec4(acesToneMap(col), ring.a * inColor.a);
        return;
    }

    // 9: Io Molten Silicate Lava Lake (Loki Patera)
    if (cls == 9) {
        float t = ubo.params.x * 0.35;
        vec2 luv = inWorldPos.xz * 0.14;
        float crust = fbm3(vec3(luv * 1.8, t * 0.22));
        float crack = 1.0 - smoothstep(0.46, 0.62, crust);
        float pulse = 0.82 + 0.18 * sin(ubo.params.x * 3.0 + luv.x * 2.0);
        vec3 magma = mix(vec3(0.95, 0.18, 0.02), vec3(1.0, 0.84, 0.22), smoothstep(0.15, 0.55, crack));
        vec3 basalt = vec3(0.10, 0.07, 0.06);
        vec3 col = mix(basalt, magma * (1.65 * pulse), crack);
        float fogAmt = (ubo.fogColor.w > 0.0) ? (1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65))) : 0.0;
        col = mix(col, ubo.fogColor.rgb * ((preset >= 2) ? 0.78 : 1.0), clamp(fogAmt, 0.0, 0.98));
        if (preset >= 2) col = filmicFinish(col, 0.010);
        outFragColor = vec4(col, 1.0);
        return;
    }

    // 8: Titan Kraken Mare Liquid Hydrocarbon Sea
    if (cls == 8) {
        float t = ubo.params.x * 0.75;
        vec2 uv1 = inWorldPos.xz * 0.22 + vec2(t * 0.08, -t * 0.05);
        vec2 uv2 = inWorldPos.xz * 0.45 + vec2(-t * 0.06, t * 0.09);
        vec3 n1 = texture(uNormalArray, vec3(uv1, 19.0)).xyz;
        vec3 n2 = texture(uNormalArray, vec3(uv2, 19.0)).xyz;
        N = applyTexNormal(vec3(0.0, 1.0, 0.0), normalize(n1 + n2), 0.30);
        float fresnel = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 4.0);
        vec3 skyRefl = mix(ubo.fogColor.rgb * 0.95, vec3(0.95, 0.62, 0.24), 0.35);
        vec3 baseHydro = vec3(0.035, 0.024, 0.016);
        vec3 H = normalize(L + V);
        float sunGlint = pow(max(dot(N, H), 0.0), 110.0) * 1.3;
        vec3 col = mix(baseHydro, skyRefl, clamp(fresnel * 0.85, 0.08, 0.88)) + vec3(1.0, 0.76, 0.38) * sunGlint;
        float fogAmt = (ubo.fogColor.w > 0.0) ? (1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65))) : 0.0;
        col = mix(col, ubo.fogColor.rgb * ((preset >= 2) ? 0.78 : 1.0), clamp(fogAmt, 0.0, 0.98));
        if (preset >= 2) col = filmicFinish(col, 0.008);
        outFragColor = vec4(col, mix(0.84, 0.98, fresnel));
        return;
    }

    // --- Standard PBR Path (0 = World/Props/Terrain, 10 = Sky-Dome Background Planet) ---
    bool isSkyPlanet = (cls == 10);
    vec3 albedo = inColor.rgb;
    float roughness = clamp(inMatParams.z, 0.05, 1.0);
    float metallic = 0.0;
    float ao = 1.0;
    vec3 cityLights = vec3(0.0);
    float ringShadowOnSaturn = 1.0;

    if (texLayer >= 0) {
        if (texLayer <= 14) {
            vec2 suv = vec2(inUV.x, clamp(inUV.y, 0.005, 0.995));
            albedo *= texture(uAlbedoArray, vec3(suv, float(texLayer))).rgb;
            vec4 nrmRough = texture(uNormalArray, vec3(suv, float(texLayer)));
            roughness = nrmRough.a;
            if (preset >= 1) {
                N = applyTexNormal(N, nrmRough.xyz, 0.75);
            }

            // Saturn ring shadows cast onto Saturn's cloud bands!
            if (texLayer == 9) {
                vec3 objL = normalize(inObjLightDir);
                if (abs(objL.y) > 0.01) {
                    float tHit = -inObjPos.y / objL.y;
                    if (tHit > 0.0) {
                        vec3 hitP = inObjPos + objL * tHit;
                        float rr = length(hitP.xz);
                        if (rr > 1.48 && rr < 2.55) {
                            vec4 rSample = evalCassiniRing(rr, true);
                            ringShadowOnSaturn = 1.0 - rSample.a * 0.78;
                        }
                    }
                }
            }

            if (texLayer == 3) {
                vec3 op = normalize(inObjPos);
                float earthOcean = 1.0 - smoothstep(0.25, 0.65, roughness);
                vec3 ct = vec3(ubo.params.x * 0.014, 0.0, -ubo.params.x * 0.006);
                vec3 cw = vec3(op.x * 1.4, op.y * 2.3, op.z * 1.4) + ct;
                float cWarp = (fbm3(cw * 1.25 + vec3(2.4)) - 0.5) * 0.85;
                float cField = fbm3(cw * 2.3 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7));
                float cloud = smoothstep(0.42, 0.72, cField);

                vec3 shP = normalize(op - L * 0.045);
                vec3 cws = vec3(shP.x * 1.4, shP.y * 2.3, shP.z * 1.4) + ct;
                float cSh = smoothstep(0.43, 0.72, fbm3(cws * 2.3 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7)));
                albedo *= 1.0 - cSh * (1.0 - cloud) * 0.30;
                albedo = mix(albedo, vec3(0.92, 0.94, 0.97), cloud * 0.84);
                roughness = mix(roughness, 0.88, cloud);

                float nightMask = smoothstep(-0.08, -0.34, dot(geomN, L));
                float urban = smoothstep(0.58, 0.76, fbm3(op * 14.0 + vec3(3.7, 1.2, 8.1)));
                cityLights = vec3(1.0, 0.68, 0.28) * (nightMask * (1.0 - earthOcean) * urban * (1.0 - cloud * 0.8) * 0.26);
            }
        } else {
            vec3 wp = inWorldPos;
            float uvS = inMatParams.y * 0.12;
            vec2 uvXZ = wp.xz * uvS;
            vec2 uvCliff = vec2((wp.x + wp.z) * uvS * 0.75, wp.y * uvS * 1.05);
            float cliffBlend = smoothstep(0.76, 0.42, abs(geomN.y));

            vec3 albFlat = texture(uAlbedoArray, vec3(uvXZ, float(texLayer))).rgb;
            vec3 albWall = texture(uAlbedoArray, vec3(uvCliff, float(texLayer))).rgb;
            vec3 texAlb = mix(albFlat, albWall, cliffBlend);

            vec4 nrmFlat = texture(uNormalArray, vec3(uvXZ, float(texLayer)));
            vec4 nrmWall = texture(uNormalArray, vec3(uvCliff, float(texLayer)));
            vec4 texNrm = mix(nrmFlat, nrmWall, cliffBlend);

            albedo *= texAlb;
            roughness = texNrm.a;
            if (preset >= 1) {
                N = applyTexNormal(N, texNrm.xyz, 0.82);
            }

            if (inMatParams.y > 1.2) {
                float seed = ubo.params.y;
                if (abs(seed - 6.0) < 0.1) { // Mars Valles Marineris canyon cliff strata & dark Olympus basalt
                    float strata = 0.85 + 0.18 * sin(wp.y * 3.8 + texAlb.r * 2.5);
                    float canyonTint = smoothstep(-0.8, -6.5, wp.y);
                    float peakBasalt = smoothstep(5.0, 18.0, wp.y);
                    albedo *= strata;
                    albedo = mix(albedo, albedo * vec3(0.74, 0.56, 0.48), canyonTint * 0.65);
                    albedo = mix(albedo, vec3(0.28, 0.20, 0.18), peakBasalt * 0.55);
                } else if (abs(seed - 14.0) < 0.1) { // Pluto Sputnik Planitia vs Norgay Montes red tholin peaks
                    float mtn = smoothstep(1.2, 8.0, wp.y) + cliffBlend * 0.45;
                    albedo = mix(albedo, vec3(0.46, 0.22, 0.15), clamp(mtn * 0.78, 0.0, 0.88));
                } else if (abs(seed - 15.0) < 0.1) { // Charon Serenity Chasma bright exposed H2O-ice walls vs Mordor Macula tholin cap
                    float mordor = smoothstep(-16.0, -34.0, wp.z);
                    float exposedIceWall = cliffBlend * smoothstep(2.0, -8.0, wp.y);
                    albedo = mix(albedo, vec3(0.74, 0.76, 0.80), exposedIceWall * 0.55);
                    albedo = mix(albedo, vec3(0.36, 0.18, 0.14), mordor * 0.76);
                } else if (abs(seed - 11.0) < 0.1) { // Titan Kraken Mare dark wet hydrocarbon shoreline mud
                    float wet = smoothstep(0.15, -0.75, wp.y);
                    albedo = mix(albedo, albedo * 0.42, wet * 0.85);
                    roughness = mix(roughness, 0.12, wet);
                }

                if (ubo.params2.x > 0.5) {
                    float dFocus = length(wp.xz - ubo.params.zw);
                    float mask = 1.0 - smoothstep(6.0, 14.0, dFocus);
                    vec2 gf = abs(fract(wp.xz * 0.5 - 0.5) - 0.5) / max(fwidth(wp.xz * 0.5), vec2(0.01));
                    float line = 1.0 - min(min(gf.x, gf.y), 1.0);
                    float ring = 1.0 - smoothstep(0.04, 0.16, abs(dFocus - 8.0));
                    albedo = mix(albedo, albedo * 0.74 + vec3(0.18, 0.72, 0.88), (line * 0.15 + ring * 0.30) * mask);
                }
            }

            if (texLayer == 23) {
                metallic = 0.55;
                float ring = abs(length(wp.xz) - 10.5);
                float conduit = 1.0 - smoothstep(0.06, 0.16, ring);
                float edgeTrim = smoothstep(22.4, 22.8, max(abs(wp.x), abs(wp.z)))
                               * (1.0 - smoothstep(23.1, 23.4, max(abs(wp.x), abs(wp.z))));
                cityLights += vec3(0.14, 0.82, 1.0) * conduit * 0.60 + vec3(1.0, 0.64, 0.16) * edgeTrim * 0.78;
            }
        }
    } else {
        metallic = (roughness < 0.36) ? 0.65 : 0.10;
    }

    float shadow = isSkyPlanet ? ringShadowOnSaturn : (sampleShadow(geomN, L, preset) * ringShadowOnSaturn);
    vec3 sunCol = (ubo.lightDir.w > 0.5) ? vec3(3.0) : ((preset >= 2) ? vec3(3.10, 2.92, 2.65) : vec3(2.85));
    if (isSkyPlanet) sunCol = vec3(2.75);

    vec3 direct = cookTorrance(N, V, L, albedo, roughness, metallic) * sunCol * shadow;

    float hemi = 0.5 + 0.5 * N.y;
    vec3 ambCol = (ubo.lightDir.w > 0.5)
        ? vec3(0.035, 0.042, 0.065)
        : isSkyPlanet ? vec3(0.008, 0.010, 0.016)
        : mix(vec3(0.04, 0.045, 0.065), max(ubo.fogColor.rgb * 0.22, vec3(0.03, 0.04, 0.06)), hemi);
    vec3 col = albedo * ambCol * ao + direct + cityLights;

    // Atmospheric grazing limb (including Pluto's backlit blue methane haze & Earth Rayleigh limb!)
    if (texLayer == 3 || texLayer == 13 || isSkyPlanet || ubo.lightDir.w > 0.5) {
        float fresnel = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), (texLayer == 13) ? 5.2 : 4.2);
        vec3 rCol = (texLayer == 3) ? vec3(0.32, 0.64, 1.0)
                  : (texLayer == 13) ? vec3(0.42, 0.76, 1.0)
                  : mix(albedo, vec3(0.80, 0.90, 1.0), 0.45);
        float rStr = (texLayer == 3) ? 0.55 : (texLayer == 13) ? 0.65 : (isSkyPlanet ? 0.18 : 0.26);
        float limbMask = (texLayer == 13 && isSkyPlanet) ? 0.45 + 0.55 * smoothstep(-0.25, 0.65, dot(geomN, L)) : smoothstep(-0.10, 0.65, dot(geomN, L));
        col += rCol * fresnel * rStr * limbMask;
    }

    // Real EVA Suit Flashlight / Rover LED Headlight Spotlight (vital inside Moon Lava Tube!)
    if (ubo.spotPos.w > 0.01 && ubo.lightDir.w < 0.5 && !isSkyPlanet) {
        vec3 toS = ubo.spotPos.xyz - inWorldPos;
        float sd = length(toS);
        if (sd < 32.0) {
            vec3 sL = toS / max(sd, 1e-4);
            float coneDot = dot(-sL, normalize(ubo.spotDir.xyz));
            float cone = smoothstep(ubo.spotDir.w - 0.14, ubo.spotDir.w + 0.04, coneDot);
            float att = ubo.spotPos.w / (1.0 + sd * sd * 0.042);
            vec3 spotLight = vec3(1.0, 0.95, 0.85) * (cone * att * 5.2);
            col += cookTorrance(N, V, sL, albedo, max(roughness, 0.20), metallic) * spotLight;
        }
    }

    // Subtle status/work light from active instruments
    if (preset >= 1 && ubo.lightDir.w < 0.5 && !isSkyPlanet) {
        for (int i = 0; i < 4; ++i) {
            float power = ubo.anomalyPos[i].w;
            if (power <= 0.01) continue;
            vec3 toL = (ubo.anomalyPos[i].xyz + vec3(0.0, 1.4, 0.0)) - inWorldPos;
            float d2 = dot(toL, toL) + 1.2;
            float att = power / (1.0 + d2 * 0.18);
            if (att < 0.015) continue;
            vec3 pL = normalize(toL);
            col += cookTorrance(N, V, pL, albedo, max(roughness, 0.25), metallic) * vec3(1.0, 0.72, 0.28) * (att * 3.0);
        }
    }

    // Distance horizon fog OR Foreground Atmospheric Airlight Scattering on sky planets!
    if (isSkyPlanet) {
        // Real planets seen through Titan's dense orange haze don't go pitch-black against orange airlight!
        if (ubo.fogColor.w > 0.012) {
            vec3 airCol = ubo.fogColor.rgb * 0.76;
            col = mix(col, airCol, clamp((ubo.fogColor.w - 0.010) * 42.0, 0.0, 0.62));
        }
    } else if (ubo.fogColor.w > 0.0) {
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65));
        vec3 fogCol = ubo.fogColor.rgb * ((preset >= 2) ? 0.82 : 1.0);
        col = mix(col, fogCol, clamp(fogAmt, 0.0, 0.98));
    }

    if (preset >= 2 && !isSkyPlanet) {
        col = filmicFinish(col, 0.009);
    } else if (isSkyPlanet || preset >= 1) {
        col = acesToneMap(col);
    }

    outFragColor = vec4(col, inColor.a);
}
