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

// Lightweight 3-octave fBM (fast on integrated GPUs)
float fbm3(vec3 p) {
    float v = 0.50 * vnoise(p);
    p = p * 2.07 + vec3(1.7, 9.2, 4.1);
    v += 0.25 * vnoise(p);
    p = p * 2.11 + vec3(5.3, 2.8, 7.4);
    v += 0.125 * vnoise(p);
    return v / 0.875;
}

// Thin fracture lines ONLY for Europa ice & Io volcanic obsidian crusts
float lineaeCrack(vec3 p) {
    float n1 = abs(vnoise(p) - 0.5) * 2.0;
    float n2 = abs(vnoise(p * 2.15 + vec3(7.3, 1.9, 4.7)) - 0.5) * 2.0;
    return min(n1, n2 * 1.15);
}

// Fast single-evaluation surface-gradient bump mapping via hardware dFdx/dFdy
// (~4x-6x faster than finite-difference 4-sample bumps!)
vec3 perturbNormalDeriv(vec3 N, vec3 wp, float h, float strength) {
    vec3 dPdx = dFdx(wp);
    vec3 dPdy = dFdy(wp);
    float dHdx = dFdx(h);
    float dHdy = dFdy(h);
    vec3 r1 = cross(dPdy, N);
    vec3 r2 = cross(N, dPdx);
    float det = dot(dPdx, r1);
    if (abs(det) < 1e-6 || strength < 1e-4) return N;
    vec3 surfGrad = sign(det) * (dHdx * r1 + dHdy * r2);
    vec3 res = abs(det) * N - strength * surfGrad;
    float len = length(res);
    return (len > 1e-6) ? (res / len) : N;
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
    vec3 shadowTint = vec3(0.86, 0.92, 1.10);
    vec3 highTint   = vec3(1.06, 0.99, 0.90);
    col *= mix(shadowTint, highTint, smoothstep(0.06, 0.72, lum));
    col = mix(col, col * col * (3.0 - 2.0 * col), 0.22);
    float grain = (hash21(gl_FragCoord.xy + fract(ubo.params.x) * 37.0) - 0.5) * grainAmt;
    return clamp(col + vec3(grain), 0.0, 1.0);
}

// Silky horizontally-stretched turbulent bands for gas giants
vec3 gasGiantBands(vec3 op, vec3 baseCol, float t) {
    vec3 p1 = vec3(op.x * 1.35 + t * 0.014, op.y * 5.2, op.z * 1.35 - t * 0.011);
    float shear = (fbm3(p1) - 0.5) * 0.28;
    vec3 p2 = vec3(op.x * 2.2 - shear * 1.4, op.y * 11.0 + shear * 2.2, op.z * 2.2);
    float eddy = (vnoise(p2) - 0.5) * 0.11;

    float lat = op.y + shear * 0.42 + eddy * 0.35;
    float b1 = sin(lat * 19.0) * 0.5 + 0.5;
    float b2 = sin(lat * 39.0 + 1.3) * 0.5 + 0.5;
    float b3 = sin(lat * 8.0 - 0.6) * 0.5 + 0.5;

    vec3 darkZone  = baseCol * vec3(0.42, 0.36, 0.30);
    vec3 midZone   = baseCol * vec3(1.02, 0.94, 0.84);
    vec3 creamZone = mix(baseCol * 1.24, vec3(0.95, 0.89, 0.78), 0.34);

    vec3 col = mix(darkZone, midZone, b1);
    col = mix(col, creamZone, b2 * (0.32 + 0.34 * b3));
    col *= mix(1.0, 0.58, smoothstep(0.60, 0.98, abs(op.y)));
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
        float s = exp(-r2 * 3.4) * (preset >= 2 ? 0.66 : 0.52);
        outFragColor = vec4(0.01, 0.014, 0.024, s);
        return;
    }

    // Fast rigid-body camera position (replaces expensive per-pixel mat4 inverse!)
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
        float core = pow(ndv, 4.8) * 0.54;
        float halo = pow(ndv, 2.3) * 0.13;
        float edgeMask = smoothstep(0.0, 0.34, ndv);
        float intensity = (core + halo) * edgeMask * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(intensity, 0.0, 0.82));
        return;
    }

    // Tight surface-hugging atmospheric rim (matId 15)
    if (outMatId == 15) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float rim = pow(clamp(1.0 - ndv, 0.0, 1.0), 4.6) * smoothstep(0.0, 0.24, ndv);
        float litSide = 0.06 + 0.94 * smoothstep(-0.15, 0.72, dot(N, L));
        outFragColor = vec4(inColor.rgb, clamp(rim * 0.46 * litSide * ubo.params2.y, 0.0, 0.62));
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
        vec3 sunTint = (preset >= 2) ? vec3(1.0, 0.80, 0.48) : vec3(1.0, 0.88, 0.66);
        sky += sunTint * (pow(sunAmt, 14.0) * 0.24 + pow(sunAmt, 96.0) * 0.68);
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
        vec3 col = mix(inColor.rgb * 0.36, mix(inColor.rgb * 1.20, vec3(0.95, 0.89, 0.78), 0.26), b1 * 0.68 + b2 * 0.32);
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
    float specStrength = 0.12;
    float glintStrength = 0.0;
    float rimStrength = isSkyPlanet ? 0.24 : ((ubo.lightDir.w > 0.5) ? 0.28 : (preset >= 2 ? 0.32 : 0.06));
    vec3 rimColor = mix(baseCol, vec3(0.76, 0.88, 1.0), 0.55);
    float ambient = isSkyPlanet ? 0.025 : ((ubo.lightDir.w > 0.5) ? 0.08 : (preset >= 2 ? 0.095 : 0.26));
    vec3 ambientTint = (preset >= 2 && !isSkyPlanet) ? vec3(0.48, 0.58, 0.86) : vec3(1.0);
    float ao = 1.0;
    float bumpFade = (preset >= 2) ? (1.0 - smoothstep(14.0, 56.0, camDist)) : 0.0;
    vec3 op = normalize(inObjPos);
    bool isGas = (matId == 5 || matId == 7);
    vec3 cityLights = vec3(0.0);

    if (matId == 3) {
        // Rocky planets / Moon / Mercury (clean craters & maria, zero wormy squiggles)
        float mare = fbm3(op * 3.6 + ubo.params.y * 0.3);
        float micro = vnoise(op * 18.0 + 3.1);
        float crater = smoothstep(0.28, 0.48, vnoise(op * 11.0 + 7.2));
        baseCol *= (0.56 + 0.52 * mare) * (0.80 + 0.22 * micro) * (0.76 + 0.26 * crater);
        specStrength = 0.05;
        if (preset >= 2) {
            N = perturbNormalDeriv(N, op, mare * 0.5 + micro * 0.5, 0.09);
            ao = 0.72 + 0.28 * crater;
        }
    } else if (matId == 4) {
        // Photorealistic NASA Apollo "Earthrise" Earth!
        float warp = (fbm3(op * 2.1 + vec3(0.4, 1.9, 2.3)) - 0.5) * 0.65;
        float cont = fbm3(op * 3.1 + vec3(1.2 + warp, 0.2, 2.7 - warp * 0.8));
        float detail = vnoise(op * 11.0 + 1.5);
        float elev = cont + (detail - 0.5) * 0.14;
        float land = smoothstep(0.485, 0.520, elev);
        float coast = smoothstep(0.44, 0.495, elev) * (1.0 - land);
        float lat = abs(op.y);
        float polar = smoothstep(0.76, 0.88, lat + (detail - 0.5) * 0.12);

        // Deep realistic oceans (NOT neon crayon blue!)
        vec3 deepOcean = vec3(0.012, 0.048, 0.145);
        vec3 midOcean  = vec3(0.020, 0.088, 0.215);
        vec3 shallow   = vec3(0.045, 0.205, 0.265);
        vec3 oceanCol  = mix(deepOcean, midOcean, smoothstep(0.28, 0.48, elev));
        oceanCol = mix(oceanCol, shallow, coast * 0.85);

        // Natural muted continents (dark forests, arid subtropical desert, mountain rock)
        float aridity = smoothstep(0.10, 0.34, lat) * (1.0 - smoothstep(0.36, 0.62, lat))
                      * smoothstep(0.30, 0.75, fbm3(op * 4.3 + vec3(5.2, 0.0, 1.1)));
        vec3 forest  = mix(vec3(0.055, 0.125, 0.048), vec3(0.095, 0.165, 0.068), detail);
        vec3 desert  = mix(vec3(0.36, 0.28, 0.17), vec3(0.50, 0.41, 0.27), detail);
        vec3 mtnRock = vec3(0.22, 0.20, 0.18);
        vec3 landCol = mix(forest, desert, aridity * 0.88);
        landCol = mix(landCol, mtnRock, smoothstep(0.68, 0.82, elev));

        baseCol = mix(oceanCol, landCol, land);
        baseCol = mix(baseCol, vec3(0.84, 0.89, 0.94), polar);

        // Swirling stretched cyclonic cloud deck + soft cloud shadow cast below!
        vec3 ct = vec3(ubo.params.x * 0.018, 0.0, -ubo.params.x * 0.008);
        vec3 cw = vec3(op.x * 1.45, op.y * 2.35, op.z * 1.45) + ct;
        float cWarp = (fbm3(cw * 1.3 + vec3(2.4)) - 0.5) * 0.85;
        float cField = fbm3(cw * 2.4 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7));
        float wisp = vnoise(cw * 7.2 + cWarp);
        float cloud = smoothstep(0.45, 0.70, cField * 0.78 + wisp * 0.28);

        // Cloud shadow shifted slightly opposite the Sun
        vec3 shadowP = normalize(op - L * 0.045);
        vec3 cws = vec3(shadowP.x * 1.45, shadowP.y * 2.35, shadowP.z * 1.45) + ct;
        float cShadow = smoothstep(0.46, 0.70, fbm3(cws * 2.4 + vec3(cWarp, -cWarp * 0.5, cWarp * 0.7)));
        baseCol *= 1.0 - cShadow * (1.0 - cloud) * 0.36;

        // Layer crisp sunlit clouds on top (muted near terminator later by ndl)
        baseCol = mix(baseCol, vec3(0.92, 0.94, 0.97), cloud * 0.86);

        // Subtle coastal city lights on dark night side!
        float nightMask = smoothstep(-0.02, -0.26, dot(N, L));
        float coastBand = smoothstep(0.49, 0.54, elev) * (1.0 - smoothstep(0.56, 0.68, elev));
        float cityNoise = smoothstep(0.76, 0.93, hash31(floor(op * 46.0))) * smoothstep(0.42, 0.68, fbm3(op * 9.0));
        cityLights = vec3(1.0, 0.72, 0.34) * (nightMask * coastBand * cityNoise * (1.0 - polar) * (1.0 - cloud * 0.75) * 0.85);

        // Focused sun-glint on exposed ocean water ONLY (matte on land & clouds!)
        specStrength = mix(0.46, 0.03, clamp(max(land, max(cloud, polar)), 0.0, 1.0));
        specPower = 64.0;
        rimStrength = isSkyPlanet ? 0.68 : 0.62;
        rimColor = vec3(0.32, 0.62, 1.0);
        if (preset >= 2) {
            N = perturbNormalDeriv(N, op, elev * land + cloud * 0.25, 0.045);
        }
    } else if (matId == 5) {
        // Silky horizontally stretched turbulent bands
        baseCol = gasGiantBands(op, baseCol, ubo.params.x);
        rimStrength = isSkyPlanet ? 0.26 : 0.34;
        rimColor = mix(baseCol, vec3(0.96, 0.86, 0.70), 0.32);
        specStrength = 0.04;
    } else if (matId == 6) {
        // Europa: subtle linear reddish lineae over cool bright ice
        float crack = smoothstep(0.025, 0.13, lineaeCrack(op * 7.5));
        baseCol = mix(vec3(0.30, 0.22, 0.18), baseCol * (0.86 + 0.22 * fbm3(op * 5.0)), crack);
        specStrength = 0.48;
        specPower = 58.0;
        glintStrength = 0.30;
        rimStrength = 0.38;
        rimColor = vec3(0.56, 0.84, 1.0);
        if (preset >= 2) {
            N = perturbNormalDeriv(N, op, crack, 0.06);
            ao = 0.56 + 0.44 * crack;
        }
    } else if (matId == 7) {
        // Venus: silky horizontal sulfuric clouds
        vec3 p = vec3(op.x * 1.4, op.y * 4.2, op.z * 1.4) + vec3(ubo.params.x * 0.015, 0.5, 0.0);
        float sw = (fbm3(p) - 0.5) * 0.52;
        float b = sin((op.y + sw * 0.45) * 11.0) * 0.5 + 0.5;
        baseCol = mix(baseCol * 0.58, vec3(0.95, 0.79, 0.44), b * 0.58 + (sw + 0.5) * 0.25);
        rimStrength = 0.42;
        rimColor = vec3(1.0, 0.74, 0.34);
        specStrength = 0.03;
    } else if (matId == 8) {
        // Natural continuous planetary terrain (NO wormy contour squiggles, fast single-pass bump!)
        vec3 wp = inWorldPos;
        float seed = ubo.params.y;
        float macro = fbm3(wp * 0.055 + vec3(seed * 1.9, 0.0, seed * 0.7));
        float mid   = vnoise(wp * 0.36 + vec3(3.1, wp.y * 0.25, 1.7));
        float fine  = vnoise(wp * 2.2) * 0.65 + vnoise(wp * 6.4) * 0.35;
        float strata = sin(wp.y * 4.4 + mid * 2.4) * 0.5 + 0.5;
        float bumpH = mid * 0.42 + fine * 0.44 + strata * 0.14;

        float slope = 1.0 - clamp(N.y, 0.0, 1.0);
        float rockMask  = smoothstep(0.14, 0.44, slope);
        float basinMask = smoothstep(0.6, -1.2, wp.y);
        float peakMask  = smoothstep(2.8, 12.0, wp.y);

        vec3 dustCol  = baseCol * (0.68 + 0.36 * macro + 0.24 * (mid - 0.5) + 0.22 * (fine - 0.5));
        vec3 rockCol  = (baseCol * 0.44 + vec3(0.05, 0.05, 0.055)) * (0.72 + 0.42 * strata + 0.18 * (fine - 0.5));
        vec3 basinCol = baseCol * 0.58;
        vec3 peakCol  = mix(baseCol * 1.10, vec3(0.76, 0.75, 0.74), 0.22);

        if (abs(seed - 4.0) < 0.1) {
            // Earth: muted natural meadow/forest, dry ochre dirt, sandy shore, dark glossy water
            float wet = smoothstep(-0.32, -1.10, wp.y + (macro - 0.5) * 1.4);
            vec3 grass  = mix(vec3(0.085, 0.185, 0.068), vec3(0.145, 0.225, 0.088), mid * 0.65 + fine * 0.35);
            vec3 soil   = vec3(0.32, 0.25, 0.15) * (0.78 + 0.36 * fine);
            vec3 shore  = vec3(0.46, 0.40, 0.27) * (0.86 + 0.26 * fine);
            vec3 water  = mix(vec3(0.04, 0.20, 0.30), vec3(0.015, 0.095, 0.22), wet);
            dustCol = mix(grass, soil, smoothstep(0.48, 0.76, macro));
            dustCol = mix(dustCol, shore, smoothstep(0.08, 0.32, wet) * (1.0 - smoothstep(0.32, 0.55, wet)));
            dustCol = mix(dustCol, water, smoothstep(0.38, 0.62, wet));
            rockCol = vec3(0.18, 0.19, 0.21) * (0.72 + 0.42 * strata + 0.22 * (fine - 0.5));
            bumpH = mix(bumpH, vnoise(vec3(wp.x * 3.0, ubo.params.x * 0.8, wp.z * 3.0)) * 0.22, wet);
            specStrength = mix(0.08, 0.72, smoothstep(0.40, 0.62, wet));
            specPower = mix(28.0, 88.0, wet);
            glintStrength = 0.24 * smoothstep(0.40, 0.62, wet);
        } else if (abs(seed - 9.0) < 0.1) {
            // Europa fractured ice fissures + glint
            float fCrack = smoothstep(0.02, 0.12, lineaeCrack(wp * 0.22));
            dustCol = mix(vec3(0.24, 0.28, 0.36), dustCol * 1.04, fCrack);
            rockCol = mix(vec3(0.20, 0.25, 0.34), dustCol * 0.78, fCrack);
            bumpH = fCrack * 0.7 + fine * 0.3;
            specStrength = (preset >= 2) ? 0.64 : 0.32;
            specPower = 68.0;
            glintStrength = 0.40;
            if (preset >= 2) ao *= 0.52 + 0.48 * fCrack;
        } else if (abs(seed - 8.0) < 0.1) {
            // Io volcanic sulfur crust with obsidian veins
            float vCrack = smoothstep(0.025, 0.14, lineaeCrack(wp * 0.30));
            dustCol = mix(vec3(0.11, 0.08, 0.04), dustCol, vCrack);
            bumpH = vCrack * 0.65 + fine * 0.35;
            specStrength = 0.16;
            specPower = 40.0;
        } else {
            // Moon / Mars / rocky worlds: natural granular regolith & rock
            specStrength = (preset >= 2) ? 0.14 : 0.05;
            specPower = 34.0;
            glintStrength = 0.10;
        }

        baseCol = mix(dustCol, basinCol, basinMask * 0.52);
        baseCol = mix(baseCol, rockCol, rockMask * 0.88);
        baseCol = mix(baseCol, peakCol, peakMask * 0.36);

        if (preset >= 2) {
            ao *= clamp(1.0 - slope * 0.38 - basinMask * 0.16, 0.40, 1.0);
            N = perturbNormalDeriv(N, wp, bumpH, 0.22 * bumpFade);
            rimColor = mix(baseCol, vec3(0.95, 0.88, 0.76), 0.42);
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
        float brushed = vnoise(vec3(inWorldPos.x * 1.6, 0.0, inWorldPos.z * 11.5));
        vec3 alloy = mix(vec3(0.08, 0.11, 0.16), vec3(0.17, 0.21, 0.27), panelHash * 0.5 + brushed * 0.5);
        vec2 rc = abs(cell - vec2(0.40));
        float rivet = 1.0 - smoothstep(0.016, 0.034, length(rc));
        alloy += vec3(0.18, 0.22, 0.28) * rivet;
        baseCol = mix(alloy, vec3(0.03, 0.04, 0.07), seam * 0.92);
        float ring = abs(length(inWorldPos.xz) - 10.5);
        float conduit = 1.0 - smoothstep(0.06, 0.16, ring);
        float edgeTrim = smoothstep(22.4, 22.8, max(abs(inWorldPos.x), abs(inWorldPos.z)))
                       * (1.0 - smoothstep(23.1, 23.4, max(abs(inWorldPos.x), abs(inWorldPos.z))));
        baseCol += vec3(0.14, 0.82, 1.0) * conduit * 0.65 + vec3(1.0, 0.64, 0.16) * edgeTrim * 0.82;
        specStrength = (preset >= 2) ? 0.66 : 0.30;
        specPower = 54.0;
        glintStrength = 0.22;
        if (preset >= 2) {
            N = perturbNormalDeriv(N, inWorldPos, brushed * 0.4 - seam * 0.6, 0.14 * bumpFade);
            ao = 1.0 - seam * 0.45;
        }
        rimStrength = 0.08;
    } else {
        // Boulders, spires, astronauts, rovers, drones, props (clean natural stone grain!)
        float seed = ubo.params.y;
        float n = vnoise(inWorldPos * 2.1);
        float fine = vnoise(inWorldPos * 7.5);
        float strata = sin(inWorldPos.y * 5.2 + n * 2.2) * 0.5 + 0.5;
        baseCol *= (0.76 + 0.26 * n + 0.16 * (fine - 0.5));

        if (ubo.lightDir.w < 0.5 && abs(seed - 4.0) < 0.1 && inColor.g > inColor.r * 1.15 && inColor.g > inColor.b * 1.10) {
            float l = dot(baseCol, vec3(0.299, 0.587, 0.114));
            vec3 granite = mix(vec3(l * 0.72), vec3(0.17, 0.18, 0.20), 0.74) * (0.72 + 0.40 * strata + 0.20 * (fine - 0.5));
            float moss = smoothstep(0.62, 0.88, N.y) * smoothstep(0.42, 0.75, n);
            baseCol = mix(granite, vec3(0.12, 0.22, 0.10), moss * 0.62);
        } else if (ubo.lightDir.w < 0.5 && abs(seed - 5.0) < 0.1) {
            // Subtle horizontal basalt strata on Moon rocks
            baseCol *= 0.80 + 0.26 * strata;
        }

        if (preset >= 2) {
            N = perturbNormalDeriv(N, inWorldPos, strata * 0.28 + n * 0.34 + fine * 0.38, 0.18 * bumpFade);
            specStrength = 0.24;
            specPower = 40.0;
            glintStrength = 0.14;
        }
    }

    float rawNdl = dot(N, L);
    float ndl = isSkyPlanet ? smoothstep(-0.10, 0.70, rawNdl) : max(rawNdl, 0.0);
    if (ubo.lightDir.w > 0.5) ndl = smoothstep(-0.08, 0.90, rawNdl);

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), specPower) * specStrength * max(rawNdl, 0.0);
    if (preset >= 2 && glintStrength > 0.0 && !isGas && camDist < 38.0) {
        float spk = hash31(floor(inWorldPos * 14.0));
        float sparkMask = smoothstep(0.88, 0.98, spk);
        spec += pow(max(dot(N, H), 0.0), 96.0) * glintStrength * sparkMask * 1.25 * max(rawNdl, 0.0);
    }

    float fresnel = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), isSkyPlanet ? 4.6 : (preset >= 2 ? 3.2 : 3.0));
    vec3 sunLightCol = (preset >= 2 && ubo.lightDir.w < 0.5) ? vec3(1.10, 1.00, 0.88) : vec3(1.0);
    vec3 col = baseCol * (ambient * ambientTint * ao + ndl * (preset >= 2 ? 1.12 : 0.92) * sunLightCol * (0.68 + 0.32 * ao))
             + vec3(spec) * sunLightCol
             + cityLights;
    col += rimColor * fresnel * rimStrength * (isSkyPlanet ? (0.04 + 0.96 * ndl) : (0.16 + 0.84 * max(rawNdl, 0.0)));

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
            float pSpec = pow(max(dot(N, pH), 0.0), max(specPower, 36.0)) * (specStrength + 0.18);
            vec3 torchCol = (preset >= 2) ? vec3(1.0, 0.64, 0.22) : vec3(1.0, 0.78, 0.30);
            anomDiff += torchCol * (pNdl * att * boost);
            if (preset >= 2) anomSpec += vec3(1.0, 0.80, 0.42) * (pSpec * att * 1.7);
        }
        col += baseCol * anomDiff + anomSpec;
    }

    // Distance horizon fog (exempt background sky planets)
    if (!isSkyPlanet && ubo.fogColor.w > 0.0) {
        float fogAmt = 1.0 - exp(-pow(max(camDist * ubo.fogColor.w, 0.0001), 1.65));
        vec3 fogCol = ubo.fogColor.rgb * ((preset >= 2) ? 0.76 : 1.0);
        col = mix(col, fogCol, clamp(fogAmt, 0.0, 0.98));
    }

    if (preset >= 2 && !isSkyPlanet) {
        col = filmicFinish(col, 0.014);
    } else if (preset >= 2 && isSkyPlanet) {
        col = acesToneMap(col * 1.08);
    }

    outFragColor = vec4(col, inColor.a);
}
