#version 450

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    vec4 lightDir;      // xyz = dir toward light, w = mode (1.0 Strategic, 0.0 Surface/EVA)
    vec4 fogColor;      // rgb = horizon/fog color, w = fog density (0 = off)
    vec4 params;        // x = simTime, y = planetSeed (bodyIdx+1), z = focusX, w = focusZ
    vec4 params2;       // x = showTacGrid, y = glowScale, z = gasGiantFlag, w = graphicsPreset (0/1/2)
    vec4 anomalyPos[4]; // xyz = world pos, w = intensity (0 if scanned/inactive)
} ubo;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inWorldNormal;
layout(location = 2) in vec3 inObjPos;
layout(location = 3) in vec4 inColor;
layout(location = 4) flat in int outMatId;

layout(location = 0) out vec4 outFragColor;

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

// Smooth value noise WITH exact analytic 3D gradient in a single pass
// Zero extra hashes, zero 2x2 quad pixelation artifacts!
vec4 vnoiseG(vec3 x) {
    vec3 i = floor(x);
    vec3 f = fract(x);
    vec3 u = f * f * (3.0 - 2.0 * f);
    vec3 du = 6.0 * f * (1.0 - f);

    float a = hash31(i + vec3(0,0,0));
    float b = hash31(i + vec3(1,0,0));
    float c = hash31(i + vec3(0,1,0));
    float d = hash31(i + vec3(1,1,0));
    float e = hash31(i + vec3(0,0,1));
    float g = hash31(i + vec3(1,0,1));
    float h = hash31(i + vec3(0,1,1));
    float k = hash31(i + vec3(1,1,1));

    float k0 = a;
    float k1 = b - a;
    float k2 = c - a;
    float k3 = e - a;
    float k4 = a - b - c + d;
    float k5 = a - c - e + h;
    float k6 = a - b - e + g;
    float k7 = -a + b + c - d + e - g - h + k;

    float val = k0 + k1*u.x + k2*u.y + k3*u.z
              + k4*u.x*u.y + k5*u.y*u.z + k6*u.z*u.x
              + k7*u.x*u.y*u.z;
    vec3 grad = du * vec3(
        k1 + k4*u.y + k6*u.z + k7*u.y*u.z,
        k2 + k5*u.z + k4*u.x + k7*u.z*u.x,
        k3 + k6*u.x + k5*u.y + k7*u.x*u.y
    );
    return vec4(val, grad);
}

// Apply tangential gradient bump cleanly to normal (never blocky!)
vec3 applyGradBump(vec3 N, vec3 grad, float strength) {
    vec3 tGrad = grad - N * dot(grad, N);
    vec3 res = N - tGrad * strength;
    float len = length(res);
    return (len > 1e-6) ? (res / len) : N;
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
    col = acesToneMap(col * 1.12);
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    vec3 shadowTint = vec3(0.88, 0.93, 1.08);
    vec3 highTint   = vec3(1.05, 0.99, 0.91);
    col *= mix(shadowTint, highTint, smoothstep(0.06, 0.72, lum));
    col = mix(col, col * col * (3.0 - 2.0 * col), 0.18);
    float grain = (hash21(gl_FragCoord.xy + fract(ubo.params.x) * 37.0) - 0.5) * grainAmt;
    return clamp(col + vec3(grain), 0.0, 1.0);
}

// Rich NASA-inspired banded atmospheres for Jupiter, Saturn, Uranus, Neptune
vec3 gasGiantBands(vec3 op, vec3 baseCol, float t) {
    bool isCoolIceGiant = (baseCol.b > baseCol.r * 1.04);

    vec3 p1 = vec3(op.x * 1.2 + t * 0.010, op.y * 4.5, op.z * 1.2 - t * 0.008);
    float shear = (fbm3(p1) - 0.5) * (isCoolIceGiant ? 0.16 : 0.24);
    float eddy  = (vnoise(vec3(op.x * 2.6 - shear * 1.8, op.y * 9.5, op.z * 2.6)) - 0.5) * 0.08;
    float lat   = op.y + shear * 0.28 + eddy * 0.22;

    if (isCoolIceGiant) {
        // Uranus / Neptune: silky cyan/cobalt methane bands with delicate white wisps
        float b1 = sin(lat * 11.0) * 0.5 + 0.5;
        float b2 = sin(lat * 22.0 + 1.1) * 0.5 + 0.5;
        vec3 deep = baseCol * vec3(0.58, 0.68, 0.88);
        vec3 pale = mix(baseCol * 1.16, vec3(0.86, 0.94, 1.0), 0.32);
        vec3 col = mix(deep, baseCol, b1);
        float wisp = smoothstep(0.62, 0.86, fbm3(vec3(op.x * 2.2, op.y * 12.0, op.z * 2.2 + t * 0.02)));
        col = mix(col, pale, b2 * 0.24 + wisp * 0.22);
        col *= mix(1.0, 0.70, smoothstep(0.65, 0.98, abs(op.y)));
        return col;
    }

    // Jupiter / Saturn: crisp creamy ivory zones & warm ochre/terracotta belts
    float b1 = sin(lat * 16.0) * 0.5 + 0.5;
    float b2 = sin(lat * 31.0 + 0.9) * 0.5 + 0.5;
    float b3 = sin(lat * 6.5 - 0.4) * 0.5 + 0.5;

    float isWarmJupiter = smoothstep(0.06, 0.26, abs(baseCol.r - baseCol.g));
    vec3 creamZone = mix(vec3(0.88, 0.81, 0.68), vec3(0.92, 0.86, 0.74), b3);
    vec3 ochreBelt = mix(vec3(0.64, 0.52, 0.36), vec3(0.66, 0.38, 0.22), isWarmJupiter);
    vec3 rustBand  = mix(vec3(0.46, 0.38, 0.27), vec3(0.48, 0.24, 0.14), isWarmJupiter);
    vec3 polarHaze = mix(vec3(0.40, 0.38, 0.34), vec3(0.32, 0.30, 0.30), isWarmJupiter);

    vec3 col = mix(rustBand, ochreBelt, b1);
    col = mix(col, creamZone, smoothstep(0.28, 0.82, b2 * 0.55 + b3 * 0.45));

    // Subtle swirling oval storm (Great Red Spot style) on Jupiter-like warmth
    if (isWarmJupiter > 0.2) {
        vec3 spotCenter = normalize(vec3(0.76, -0.24, 0.60));
        vec3 d = op - spotCenter;
        vec3 tang = normalize(cross(vec3(0.0, 1.0, 0.0), spotCenter));
        float dx = dot(d, tang) * 1.0;
        float dy = (op.y - spotCenter.y) * 2.1;
        float dist2 = dx * dx + dy * dy;
        float spot = exp(-dist2 * 52.0);
        float ring = exp(-dist2 * 22.0) * (1.0 - spot * 0.6);
        col = mix(col, creamZone * 0.96, ring * 0.45);
        col = mix(col, vec3(0.72, 0.27, 0.14), spot * 0.78 * isWarmJupiter);
    }

    col = mix(col, polarHaze, smoothstep(0.58, 0.94, abs(op.y)));
    return col;
}

void main() {
    int preset = int(floor(ubo.params2.w + 0.5)); // 0=LOW, 1=MED, 2=HIGH

    if (outMatId == -1) {
        outFragColor = inColor;
        return;
    }

    // Soft radial particle quad batch (matId 14)
    if (outMatId == 14) {
        float r2 = dot(inObjPos.xy, inObjPos.xy);
        if (r2 > 1.0) discard;
        float glow = exp(-r2 * 4.8) * inObjPos.z * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(glow, 0.0, 1.0));
        return;
    }

    // Soft dark contact-shadow disc (matId 13)
    if (outMatId == 13) {
        float r2 = dot(inObjPos.xz, inObjPos.xz);
        if (r2 > 1.0) discard;
        float s = exp(-r2 * 3.4) * (preset >= 2 ? 0.64 : 0.50);
        outFragColor = vec4(0.01, 0.014, 0.024, s);
        return;
    }

    vec3 camPos = -transpose(mat3(ubo.view)) * ubo.view[3].xyz;
    vec3 toCam = camPos - inWorldPos;
    float camDist = length(toCam);
    vec3 V = toCam / max(camDist, 1e-5);
    vec3 N = normalize(inWorldNormal);
    vec3 L = (ubo.lightDir.w > 0.5)
        ? normalize(-inWorldPos)
        : normalize(ubo.lightDir.xyz);

    // Smooth radial additive glow sphere (matId 11)
    if (outMatId == 11) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float core = pow(ndv, 4.8) * 0.50;
        float halo = pow(ndv, 2.3) * 0.12;
        float edgeMask = smoothstep(0.0, 0.34, ndv);
        float intensity = (core + halo) * edgeMask * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(intensity, 0.0, 0.80));
        return;
    }

    // Tight surface-hugging atmospheric rim (matId 15)
    if (outMatId == 15) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float rim = pow(clamp(1.0 - ndv, 0.0, 1.0), 4.8) * smoothstep(0.0, 0.24, ndv);
        float litSide = 0.05 + 0.95 * smoothstep(-0.18, 0.68, dot(N, L));
        outFragColor = vec4(inColor.rgb, clamp(rim * 0.44 * litSide * ubo.params2.y, 0.0, 0.60));
        return;
    }

    // Sky dome gradient + atmospheric solar glow (matId 10)
    if (outMatId == 10) {
        vec3 dir = normalize(inObjPos);
        float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
        float up = clamp(dir.y, 0.0, 1.0);
        vec3 horizon = ubo.fogColor.rgb;
        vec3 zenith = inColor.rgb;
        if (preset >= 2) {
            zenith *= 0.58;
            horizon *= 0.80;
        }
        vec3 sky = mix(horizon, zenith, pow(up, 0.52));
        sky = mix(horizon * 0.42, sky, smoothstep(0.40, 0.52, h));
        float sunAmt = max(dot(dir, L), 0.0);
        vec3 sunTint = (preset >= 2) ? vec3(1.0, 0.82, 0.52) : vec3(1.0, 0.88, 0.68);
        sky += sunTint * (pow(sunAmt, 14.0) * 0.22 + pow(sunAmt, 96.0) * 0.65);
        sky += horizon * (exp(-abs(dir.y) * 11.0) * 0.14);
        outFragColor = vec4((preset >= 2) ? filmicFinish(sky, 0.008) : sky, 1.0);
        return;
    }

    // Animated swirling gas-giant cloud sea below orbital platform (matId 12)
    if (outMatId == 12) {
        float t = ubo.params.x * 0.14;
        vec2 uv = vec2(inWorldPos.x * 0.008 + t * 0.06, inWorldPos.z * 0.028);
        float shear = (fbm3(vec3(uv * vec2(1.4, 2.2), ubo.params.y * 0.4)) - 0.5) * 0.52;
        float b1 = sin((uv.y * 6.5 + shear * 2.4) * 3.14159) * 0.5 + 0.5;
        float b2 = sin((uv.y * 15.0 - shear * 1.6 + t * 0.18) * 3.14159) * 0.5 + 0.5;
        vec3 col = mix(inColor.rgb * 0.36, mix(inColor.rgb * 1.18, vec3(0.95, 0.89, 0.78), 0.26), b1 * 0.68 + b2 * 0.32);
        col *= 0.54 + 0.46 * max(dot(vec3(0, 1, 0), L), 0.16);
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w * 0.82, 0.0001), 1.65));
        col = mix(col, ubo.fogColor.rgb * ((preset >= 2) ? 0.76 : 1.0), clamp(fogAmt, 0.0, 0.98));
        if (preset >= 2) col = filmicFinish(col, 0.010);
        outFragColor = vec4(col, 1.0);
        return;
    }

    // Sun animated boiling plasma (matId 2)
    if (outMatId == 2) {
        float t = ubo.params.x * 0.45;
        vec3 p = normalize(inObjPos) * 4.5;
        float n = fbm3(p + vec3(t, -t * 0.6, t * 0.35));
        float n2 = fbm3(p * 2.1 - vec3(t * 0.8, t * 0.5, 0.0));
        float hot = clamp(n * 0.62 + n2 * 0.48, 0.0, 1.0);
        vec3 col = mix(vec3(0.95, 0.30, 0.04), vec3(1.0, 0.95, 0.60), smoothstep(0.20, 0.82, hot));
        float limb = clamp(dot(N, V), 0.0, 1.0);
        col *= 0.82 + 0.42 * pow(limb, 0.55);
        col += vec3(1.0, 0.72, 0.26) * pow(1.0 - limb, 2.4) * 0.52;
        outFragColor = vec4(col, 1.0);
        return;
    }

    // Sky-dome background planets (matId 20..29): fog-exempt, sharp crescent terminator
    bool isSkyPlanet = (outMatId >= 20 && outMatId < 30);
    int matId = isSkyPlanet ? (outMatId - 20) : outMatId;

    vec3 baseCol = inColor.rgb;
    float specPower = 28.0;
    float specStrength = 0.10;
    float rimStrength = isSkyPlanet ? 0.22 : ((ubo.lightDir.w > 0.5) ? 0.26 : (preset >= 2 ? 0.28 : 0.06));
    vec3 rimColor = mix(baseCol, vec3(0.76, 0.88, 1.0), 0.52);
    float ambient = isSkyPlanet ? 0.020 : ((ubo.lightDir.w > 0.5) ? 0.08 : (preset >= 2 ? 0.09 : 0.26));
    vec3 ambientTint = (preset >= 2 && !isSkyPlanet) ? vec3(0.52, 0.60, 0.86) : vec3(1.0);
    float ao = 1.0;
    float bumpFade = (preset >= 2) ? (1.0 - smoothstep(16.0, 62.0, camDist)) : 0.0;
    vec3 op = normalize(inObjPos);
    vec3 cityLights = vec3(0.0);

    if (matId == 3) {
        // Rocky planets / Moon / Mercury (silky analytic bump, zero 2x2 artifacts)
        float mare = fbm3(op * 3.5 + ubo.params.y * 0.3);
        vec4 mg = vnoiseG(op * 14.0 + 3.1);
        float crater = smoothstep(0.26, 0.52, vnoise(op * 9.0 + 7.2));
        baseCol *= (0.58 + 0.48 * mare) * (0.82 + 0.20 * mg.x) * (0.78 + 0.24 * crater);
        specStrength = 0.04;
        if (preset >= 2) {
            N = applyGradBump(N, mg.yzw, 0.055);
            ao = 0.74 + 0.26 * crater;
        }
    } else if (matId == 4) {
        // Smooth photorealistic Apollo "Earthrise" Earth (ZERO blocky pixels!)
        float warp = (fbm3(op * 2.0 + vec3(0.4, 1.9, 2.3)) - 0.5) * 0.68;
        float cont = fbm3(op * 2.9 + vec3(1.2 + warp, 0.2, 2.7 - warp * 0.8));
        vec4 detG = vnoiseG(op * 9.5 + 1.5);
        float elev = cont + (detG.x - 0.5) * 0.14;
        float land = smoothstep(0.475, 0.530, elev);
        float coast = smoothstep(0.43, 0.495, elev) * (1.0 - land);
        float lat = abs(op.y);
        float polar = smoothstep(0.75, 0.90, lat + (detG.x - 0.5) * 0.10);

        // Deep muted sapphire ocean + turquoise coastal shelf
        vec3 deepOcean = vec3(0.015, 0.052, 0.165);
        vec3 midOcean  = vec3(0.025, 0.095, 0.235);
        vec3 shallow   = vec3(0.055, 0.220, 0.285);
        vec3 oceanCol  = mix(deepOcean, midOcean, smoothstep(0.28, 0.48, elev));
        oceanCol = mix(oceanCol, shallow, coast * 0.80);

        // Muted realistic forests, deserts, alpine rock
        float aridity = smoothstep(0.08, 0.34, lat) * (1.0 - smoothstep(0.36, 0.62, lat))
                      * smoothstep(0.30, 0.74, fbm3(op * 4.2 + vec3(5.2, 0.0, 1.1)));
        vec3 forest  = mix(vec3(0.058, 0.130, 0.055), vec3(0.115, 0.185, 0.075), detG.x);
        vec3 desert  = mix(vec3(0.38, 0.30, 0.19), vec3(0.52, 0.43, 0.29), detG.x);
        vec3 mtnRock = vec3(0.24, 0.22, 0.20);
        vec3 landCol = mix(forest, desert, aridity * 0.85);
        landCol = mix(landCol, mtnRock, smoothstep(0.68, 0.84, elev));

        baseCol = mix(oceanCol, landCol, land);
        baseCol = mix(baseCol, vec3(0.84, 0.89, 0.94), polar);

        // Feathered swirling cyclonic cloud deck + soft shadow cast beneath
        vec3 ct = vec3(ubo.params.x * 0.014, 0.0, -ubo.params.x * 0.006);
        vec3 cw = vec3(op.x * 1.4, op.y * 2.3, op.z * 1.4) + ct;
        float cWarp = (fbm3(cw * 1.25 + vec3(2.4)) - 0.5) * 0.92;
        float cField = fbm3(cw * 2.3 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7));
        float wisp = vnoise(cw * 6.5 + cWarp);
        float cloud = smoothstep(0.41, 0.73, cField * 0.76 + wisp * 0.28);

        vec3 shadowP = normalize(op - L * 0.045);
        vec3 cws = vec3(shadowP.x * 1.4, shadowP.y * 2.3, shadowP.z * 1.4) + ct;
        float cShadow = smoothstep(0.42, 0.72, fbm3(cws * 2.3 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7)));
        baseCol *= 1.0 - cShadow * (1.0 - cloud) * 0.30;
        baseCol = mix(baseCol, vec3(0.90, 0.93, 0.96), cloud * 0.82);

        // Smooth subtle warm coastal glow on dark night hemisphere (no blocky floor() squares!)
        float nightMask = smoothstep(-0.08, -0.34, dot(N, L));
        float coastBand = smoothstep(0.48, 0.53, elev) * (1.0 - smoothstep(0.55, 0.66, elev));
        float urban = smoothstep(0.56, 0.76, fbm3(op * 14.0 + vec3(3.7, 1.2, 8.1)));
        cityLights = vec3(1.0, 0.68, 0.28) * (nightMask * coastBand * urban * (1.0 - polar) * (1.0 - cloud * 0.8) * 0.24);

        specStrength = mix(0.28, 0.02, clamp(max(land, max(cloud, polar)), 0.0, 1.0));
        specPower = 42.0;
        rimStrength = isSkyPlanet ? 0.54 : 0.50;
        rimColor = vec3(0.32, 0.64, 1.0);
        // Subtle smooth analytic relief ONLY on land (never noisy artifacts across ocean/clouds!)
        if (preset >= 2) {
            N = applyGradBump(N, detG.yzw, 0.03 * land * (1.0 - cloud));
        }
    } else if (matId == 5) {
        baseCol = gasGiantBands(op, baseCol, ubo.params.x);
        rimStrength = isSkyPlanet ? 0.24 : 0.32;
        rimColor = mix(baseCol, vec3(0.96, 0.86, 0.72), 0.30);
        specStrength = 0.03;
    } else if (matId == 6) {
        // Europa: bright glacial blue-white with soft sweeping ochre tectonic bands (NO maze worms!)
        vec3 wp = vec3(op.x * 2.2, op.y * 2.8, op.z * 2.2);
        float warp = (fbm3(wp * 1.4) - 0.5) * 0.9;
        float band1 = pow(abs(sin(dot(op, normalize(vec3(0.6, 0.7, 0.3))) * 14.0 + warp * 3.0)), 10.0);
        float band2 = pow(abs(sin(dot(op, normalize(vec3(-0.7, 0.4, 0.6))) * 19.0 - warp * 2.4)), 14.0);
        float streaks = clamp(band1 * 0.65 + band2 * 0.55, 0.0, 1.0);
        vec4 iceG = vnoiseG(op * 8.0);
        baseCol = mix(baseCol * (0.90 + 0.16 * iceG.x), vec3(0.56, 0.40, 0.32), streaks * 0.55);
        specStrength = 0.42;
        specPower = 54.0;
        rimStrength = 0.36;
        rimColor = vec3(0.58, 0.86, 1.0);
        if (preset >= 2) {
            N = applyGradBump(N, iceG.yzw, 0.035);
        }
    } else if (matId == 7) {
        // Venus: silky horizontal sulfuric clouds
        vec3 p = vec3(op.x * 1.4, op.y * 4.2, op.z * 1.4) + vec3(ubo.params.x * 0.014, 0.5, 0.0);
        float sw = (fbm3(p) - 0.5) * 0.52;
        float b = sin((op.y + sw * 0.45) * 11.0) * 0.5 + 0.5;
        baseCol = mix(baseCol * 0.58, vec3(0.95, 0.79, 0.44), b * 0.58 + (sw + 0.5) * 0.25);
        rimStrength = 0.42;
        rimColor = vec3(1.0, 0.74, 0.34);
        specStrength = 0.03;
    } else if (matId == 8) {
        // Smooth analytic planetary terrain (ZERO worm mazes, ZERO 2x2 pixel blocks!)
        vec3 wp = inWorldPos;
        float seed = ubo.params.y;
        float macro = fbm3(wp * 0.055 + vec3(seed * 1.9, 0.0, seed * 0.7));
        vec4 midG  = vnoiseG(wp * 0.42 + vec3(3.1, wp.y * 0.2, 1.7));
        vec4 fineG = vnoiseG(wp * 2.1);
        float strata = sin(wp.y * 4.0 + midG.x * 2.0) * 0.5 + 0.5;

        float slope = 1.0 - clamp(N.y, 0.0, 1.0);
        float rockMask  = smoothstep(0.14, 0.44, slope);
        float basinMask = smoothstep(0.6, -1.2, wp.y);
        float peakMask  = smoothstep(2.8, 12.0, wp.y);

        vec3 dustCol  = baseCol * (0.72 + 0.32 * macro + 0.22 * (midG.x - 0.5) + 0.18 * (fineG.x - 0.5));
        vec3 rockCol  = (baseCol * 0.46 + vec3(0.05, 0.05, 0.055)) * (0.76 + 0.34 * strata + 0.18 * (fineG.x - 0.5));
        vec3 basinCol = baseCol * 0.62;
        vec3 peakCol  = mix(baseCol * 1.08, vec3(0.76, 0.75, 0.74), 0.20);
        vec3 bumpGrad = midG.yzw * 0.55 + fineG.yzw * 0.45;
        float bumpAmt = 0.075;

        if (abs(seed - 4.0) < 0.1) {
            // Earth: natural meadow/forest, dry soil, sandy shore, smooth rippling pond water
            float wet = smoothstep(-0.32, -1.10, wp.y + (macro - 0.5) * 1.4);
            vec3 grass = mix(vec3(0.085, 0.185, 0.068), vec3(0.145, 0.225, 0.088), midG.x * 0.65 + fineG.x * 0.35);
            vec3 soil  = vec3(0.32, 0.25, 0.15) * (0.80 + 0.32 * fineG.x);
            vec3 shore = vec3(0.46, 0.40, 0.27) * (0.86 + 0.24 * fineG.x);
            vec3 water = mix(vec3(0.04, 0.20, 0.30), vec3(0.015, 0.095, 0.22), wet);
            dustCol = mix(grass, soil, smoothstep(0.48, 0.76, macro));
            dustCol = mix(dustCol, shore, smoothstep(0.08, 0.32, wet) * (1.0 - smoothstep(0.32, 0.55, wet)));
            dustCol = mix(dustCol, water, smoothstep(0.38, 0.62, wet));
            rockCol = vec3(0.19, 0.20, 0.22) * (0.74 + 0.36 * strata + 0.20 * (fineG.x - 0.5));
            vec4 ripple = vnoiseG(vec3(wp.x * 2.4 + ubo.params.x * 0.6, 0.0, wp.z * 2.4 - ubo.params.x * 0.4));
            bumpGrad = mix(bumpGrad, ripple.yzw * 0.35, wet);
            specStrength = mix(0.07, 0.68, smoothstep(0.40, 0.62, wet));
            specPower = mix(28.0, 84.0, wet);
        } else if (abs(seed - 9.0) < 0.1) {
            // Europa: silky icy plains with broad soft ochre streaks (NO maze worms!)
            float w = (fbm3(wp * 0.06) - 0.5) * 2.8;
            float s1 = pow(abs(sin(wp.x * 0.14 + wp.z * 0.09 + w)), 8.0);
            float s2 = pow(abs(sin(wp.x * -0.07 + wp.z * 0.17 - w * 0.8)), 10.0);
            float bands = clamp(s1 * 0.65 + s2 * 0.5, 0.0, 1.0);
            dustCol = mix(dustCol, vec3(0.48, 0.38, 0.34), bands * 0.48);
            rockCol = mix(vec3(0.30, 0.36, 0.44), vec3(0.52, 0.46, 0.44), bands * 0.4);
            specStrength = (preset >= 2) ? 0.56 : 0.30;
            specPower = 62.0;
            bumpAmt = 0.05;
        } else if (abs(seed - 8.0) < 0.1) {
            // Io: realistic mottled sulfur yellow/orange pyroclastic plains + dark volcanic calderas!
            float rust = smoothstep(0.46, 0.78, fbm3(wp * 0.09 + vec3(9.1, 0.0, 2.3)));
            float caldera = smoothstep(0.74, 0.90, fbm3(wp * 0.075 + vec3(1.5, 0.0, 6.7)));
            vec3 sulfur = mix(vec3(0.72, 0.62, 0.22), vec3(0.62, 0.36, 0.14), rust);
            dustCol = mix(sulfur, vec3(0.14, 0.11, 0.09), caldera * 0.82) * (0.82 + 0.30 * (midG.x - 0.5) + 0.18 * (fineG.x - 0.5));
            rockCol = mix(vec3(0.38, 0.28, 0.14), vec3(0.16, 0.12, 0.10), rust * 0.6) * (0.76 + 0.34 * strata);
            specStrength = 0.10;
            specPower = 32.0;
            bumpAmt = 0.07;
        } else {
            // Moon / Mars / rocky worlds: clean realistic granular regolith
            specStrength = (preset >= 2) ? 0.10 : 0.04;
            specPower = 30.0;
            bumpAmt = 0.085;
        }

        baseCol = mix(dustCol, basinCol, basinMask * 0.50);
        baseCol = mix(baseCol, rockCol, rockMask * 0.88);
        baseCol = mix(baseCol, peakCol, peakMask * 0.34);

        if (preset >= 2) {
            ao *= clamp(1.0 - slope * 0.34 - basinMask * 0.14, 0.44, 1.0);
            N = applyGradBump(N, bumpGrad, bumpAmt * bumpFade);
            rimColor = mix(baseCol, vec3(0.95, 0.88, 0.78), 0.38);
        }

        if (ubo.params2.x > 0.5) {
            float dFocus = length(wp.xz - ubo.params.zw);
            float mask = 1.0 - smoothstep(6.0, 14.0, dFocus);
            vec2 gf = abs(fract(wp.xz * 0.5 - 0.5) - 0.5) / max(fwidth(wp.xz * 0.5), vec2(0.01));
            float line = 1.0 - min(min(gf.x, gf.y), 1.0);
            float ring = 1.0 - smoothstep(0.04, 0.16, abs(dFocus - 8.0));
            baseCol = mix(baseCol, baseCol * 0.74 + vec3(0.18, 0.72, 0.88), (line * 0.15 + ring * 0.30) * mask);
        }
    } else if (matId == 9) {
        // Brushed dark alloy research platform deck
        vec2 uv = inWorldPos.xz * 0.45;
        vec2 fuv = fract(uv);
        vec2 cell = abs(fuv - 0.5);
        float seam = smoothstep(0.455, 0.492, max(cell.x, cell.y));
        float panelHash = hash31(vec3(floor(uv), 3.0));
        vec4 brG = vnoiseG(vec3(inWorldPos.x * 1.6, 0.0, inWorldPos.z * 11.5));
        vec3 alloy = mix(vec3(0.08, 0.11, 0.16), vec3(0.17, 0.21, 0.27), panelHash * 0.5 + brG.x * 0.5);
        vec2 rc = abs(cell - vec2(0.40));
        float rivet = 1.0 - smoothstep(0.016, 0.034, length(rc));
        alloy += vec3(0.18, 0.22, 0.28) * rivet;
        baseCol = mix(alloy, vec3(0.03, 0.04, 0.07), seam * 0.92);
        float ring = abs(length(inWorldPos.xz) - 10.5);
        float conduit = 1.0 - smoothstep(0.06, 0.16, ring);
        float edgeTrim = smoothstep(22.4, 22.8, max(abs(inWorldPos.x), abs(inWorldPos.z)))
                       * (1.0 - smoothstep(23.1, 23.4, max(abs(inWorldPos.x), abs(inWorldPos.z))));
        baseCol += vec3(0.14, 0.82, 1.0) * conduit * 0.65 + vec3(1.0, 0.64, 0.16) * edgeTrim * 0.82;
        specStrength = (preset >= 2) ? 0.62 : 0.28;
        specPower = 54.0;
        if (preset >= 2) {
            N = applyGradBump(N, brG.yzw, 0.03 * bumpFade);
            ao = 1.0 - seam * 0.44;
        }
        rimStrength = 0.08;
    } else {
        // Boulders, spires, astronauts, rovers, drones, props (silky smooth analytic rock grain!)
        float seed = ubo.params.y;
        vec4 nG = vnoiseG(inWorldPos * 1.9);
        vec4 fineG = vnoiseG(inWorldPos * 5.8);
        float strata = sin(inWorldPos.y * 5.0 + nG.x * 2.0) * 0.5 + 0.5;
        baseCol *= (0.78 + 0.24 * nG.x + 0.14 * (fineG.x - 0.5));

        if (ubo.lightDir.w < 0.5 && abs(seed - 4.0) < 0.1 && inColor.g > inColor.r * 1.15 && inColor.g > inColor.b * 1.10) {
            float l = dot(baseCol, vec3(0.299, 0.587, 0.114));
            vec3 granite = mix(vec3(l * 0.72), vec3(0.18, 0.19, 0.21), 0.74) * (0.74 + 0.36 * strata + 0.18 * (fineG.x - 0.5));
            float moss = smoothstep(0.62, 0.88, N.y) * smoothstep(0.42, 0.75, nG.x);
            baseCol = mix(granite, vec3(0.12, 0.22, 0.10), moss * 0.60);
        } else if (ubo.lightDir.w < 0.5 && abs(seed - 5.0) < 0.1) {
            baseCol *= 0.82 + 0.24 * strata;
        } else if (ubo.lightDir.w < 0.5 && abs(seed - 8.0) < 0.1) {
            baseCol *= 0.80 + 0.26 * strata;
        }

        if (preset >= 2) {
            N = applyGradBump(N, nG.yzw * 0.55 + fineG.yzw * 0.45, 0.065 * bumpFade);
            specStrength = 0.18;
            specPower = 36.0;
        }
    }

    float rawNdl = dot(N, L);
    float ndl = isSkyPlanet ? smoothstep(-0.12, 0.72, rawNdl) : max(rawNdl, 0.0);
    if (ubo.lightDir.w > 0.5) ndl = smoothstep(-0.08, 0.90, rawNdl);

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), specPower) * specStrength * max(rawNdl, 0.0);

    float fresnel = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), isSkyPlanet ? 4.4 : (preset >= 2 ? 3.2 : 3.0));
    vec3 sunLightCol = (preset >= 2 && ubo.lightDir.w < 0.5) ? vec3(1.08, 1.00, 0.90) : vec3(1.0);
    vec3 col = baseCol * (ambient * ambientTint * ao + ndl * (preset >= 2 ? 1.12 : 0.92) * sunLightCol * (0.70 + 0.30 * ao))
             + vec3(spec) * sunLightCol
             + cityLights;
    col += rimColor * fresnel * rimStrength * (isSkyPlanet ? (0.02 + 0.98 * ndl) : (0.16 + 0.84 * max(rawNdl, 0.0)));

    // MED & HIGH: blazing warm torchlike Anomaly point lights
    if (preset >= 1 && ubo.lightDir.w < 0.5 && !isSkyPlanet) {
        vec3 anomDiff = vec3(0.0);
        vec3 anomSpec = vec3(0.0);
        float flicker = 0.86 + 0.14 * sin(ubo.params.x * 8.0 + inWorldPos.x * 0.65 + inWorldPos.z * 0.45);
        float boost = (preset >= 2) ? 2.15 : 1.35;
        for (int i = 0; i < 4; ++i) {
            float power = ubo.anomalyPos[i].w;
            if (power <= 0.01) continue;
            vec3 toL = (ubo.anomalyPos[i].xyz + vec3(0.0, 1.35, 0.0)) - inWorldPos;
            float d2 = dot(toL, toL) + 0.9;
            float att = power * flicker / (1.0 + d2 * 0.10);
            if (att < 0.015) continue;
            vec3 pL = normalize(toL);
            float pNdl = max(dot(N, pL), 0.0);
            vec3 pH = normalize(pL + V);
            float pSpec = pow(max(dot(N, pH), 0.0), max(specPower, 36.0)) * (specStrength + 0.16);
            vec3 torchCol = (preset >= 2) ? vec3(1.0, 0.64, 0.22) : vec3(1.0, 0.78, 0.30);
            anomDiff += torchCol * (pNdl * att * boost);
            if (preset >= 2) anomSpec += vec3(1.0, 0.80, 0.42) * (pSpec * att * 1.5);
        }
        col += baseCol * anomDiff + anomSpec;
    }

    // Distance horizon fog (exempt background sky planets)
    if (!isSkyPlanet && ubo.fogColor.w > 0.0) {
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65));
        vec3 fogCol = ubo.fogColor.rgb * ((preset >= 2) ? 0.78 : 1.0);
        col = mix(col, fogCol, clamp(fogAmt, 0.0, 0.98));
    }

    if (preset >= 2 && !isSkyPlanet) {
        col = filmicFinish(col, 0.012);
    } else if (preset >= 2 && isSkyPlanet) {
        col = acesToneMap(col * 1.08);
    }

    outFragColor = vec4(col, inColor.a);
}
