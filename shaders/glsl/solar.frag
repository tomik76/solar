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

float fbm(vec3 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += a * vnoise(p);
        p = p * 2.05 + vec3(1.7, 9.2, 4.1);
        a *= 0.5;
    }
    return v;
}

// Fast 3D ridged/cellular crack field (0 = sharp crack seam, 1 = flat plate interior)
float crackField(vec3 p) {
    float n1 = abs(vnoise(p) - 0.5) * 2.0;
    float n2 = abs(vnoise(p * 2.13 + vec3(7.3, 1.9, 4.7)) - 0.5) * 2.0;
    return min(n1, n2 * 1.15);
}

// Multi-scale crisp bump perturbation for non-plastic rock/ice/metal surfaces
float tactileHeight(vec3 p, float baseFreq) {
    float strata = sin(p.y * (baseFreq * 1.35) + vnoise(p * (baseFreq * 0.45)) * 3.4) * 0.5 + 0.5;
    float grit   = vnoise(p * (baseFreq * 2.8));
    float pebble = vnoise(p * (baseFreq * 6.5));
    float crack  = smoothstep(0.03, 0.22, crackField(p * (baseFreq * 0.85)));
    return (strata * 0.30 + grit * 0.32 + pebble * 0.22) * (0.55 + 0.45 * crack);
}

vec3 bumpPerturb(vec3 N, vec3 p, float freq, float strength) {
    float e = 0.045;
    float h0 = tactileHeight(p, freq);
    float hx = tactileHeight(p + vec3(e, 0.0, 0.0), freq);
    float hy = tactileHeight(p + vec3(0.0, e, 0.0), freq);
    float hz = tactileHeight(p + vec3(0.0, 0.0, e), freq);
    vec3 grad = vec3(hx - h0, hy - h0, hz - h0) / e;
    return normalize(N - grad * strength);
}

vec3 bumpSimple(vec3 N, vec3 p, float freq, float strength) {
    float e = 0.06;
    float h0 = vnoise(p * freq);
    float hx = vnoise((p + vec3(e, 0.0, 0.0)) * freq);
    float hy = vnoise((p + vec3(0.0, e, 0.0)) * freq);
    float hz = vnoise((p + vec3(0.0, 0.0, e)) * freq);
    vec3 grad = vec3(hx - h0, hy - h0, hz - h0) / e;
    return normalize(N - grad * strength);
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// Rich filmic contrast S-curve + warm/cool chiaroscuro split-toning
vec3 filmicFinish(vec3 col) {
    col = acesToneMap(col * 1.18);
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    vec3 shadowTint = vec3(0.82, 0.90, 1.12);
    vec3 highTint   = vec3(1.08, 0.99, 0.88);
    col *= mix(shadowTint, highTint, smoothstep(0.08, 0.72, lum));
    col = mix(col, col * col * (3.0 - 2.0 * col), 0.28);
    float grain = (hash21(gl_FragCoord.xy + fract(ubo.params.x) * 37.0) - 0.5) * 0.022;
    return clamp(col + vec3(grain), 0.0, 1.0);
}

// Silky horizontally-stretched turbulent bands for gas giants (zero isotropic pimple noise!)
vec3 gasGiantBands(vec3 op, vec3 baseCol, float t) {
    // Stretch heavily along equator (low XZ freq, high Y freq)
    vec3 p1 = vec3(op.x * 1.35 + t * 0.015, op.y * 5.2, op.z * 1.35 - t * 0.012);
    float shear = (fbm(p1) - 0.5) * 0.28;
    vec3 p2 = vec3(op.x * 2.1 - shear * 1.4, op.y * 10.5 + shear * 2.2, op.z * 2.1);
    float eddy = (fbm(p2) - 0.5) * 0.14;

    float lat = op.y + shear * 0.42 + eddy * 0.35;
    float b1 = sin(lat * 19.0) * 0.5 + 0.5;
    float b2 = sin(lat * 37.0 + 1.3) * 0.5 + 0.5;
    float b3 = sin(lat * 7.5 - 0.6) * 0.5 + 0.5;

    vec3 darkZone  = baseCol * vec3(0.46, 0.40, 0.34);
    vec3 midZone   = baseCol * vec3(1.06, 0.98, 0.88);
    vec3 creamZone = mix(baseCol * 1.32, vec3(0.98, 0.93, 0.82), 0.36);

    vec3 col = mix(darkZone, midZone, b1);
    col = mix(col, creamZone, b2 * (0.35 + 0.35 * b3));
    // Soft polar darkening
    col *= mix(1.0, 0.62, smoothstep(0.62, 0.98, abs(op.y)));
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
        float glow = exp(-r2 * 4.6) * inObjPos.z * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(glow, 0.0, 1.0));
        return;
    }

    // Soft dark contact-shadow disc (matId 13)
    if (outMatId == 13) {
        float r2 = dot(inObjPos.xz, inObjPos.xz);
        if (r2 > 1.0) discard;
        float s = exp(-r2 * 3.4) * (preset >= 2 ? 0.68 : 0.54);
        outFragColor = vec4(0.01, 0.014, 0.024, s);
        return;
    }

    vec3 camPos = inverse(ubo.view)[3].xyz;
    vec3 V = normalize(camPos - inWorldPos);
    vec3 N = normalize(inWorldNormal);
    vec3 L = (ubo.lightDir.w > 0.5)
        ? normalize(-inWorldPos)
        : normalize(ubo.lightDir.xyz);

    // Smooth radial additive glow sphere (matId 11)
    if (outMatId == 11) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float core = pow(ndv, 4.6) * 0.58;
        float halo = pow(ndv, 2.2) * 0.14;
        float edgeMask = smoothstep(0.0, 0.34, ndv);
        float intensity = (core + halo) * edgeMask * ubo.params2.y;
        outFragColor = vec4(inColor.rgb, clamp(intensity, 0.0, 0.85));
        return;
    }

    // Tight surface-hugging atmospheric rim (matId 15)
    if (outMatId == 15) {
        float ndv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float rim = pow(clamp(1.0 - ndv, 0.0, 1.0), 4.2) * smoothstep(0.0, 0.25, ndv);
        float litSide = 0.10 + 0.90 * smoothstep(-0.1, 0.8, dot(N, L));
        outFragColor = vec4(inColor.rgb, clamp(rim * 0.52 * litSide * ubo.params2.y, 0.0, 0.68));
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
            zenith *= 0.62;
            horizon *= 0.82;
        }
        vec3 sky = mix(horizon, zenith, pow(up, 0.52));
        sky = mix(horizon * 0.45, sky, smoothstep(0.40, 0.52, h));
        float sunAmt = max(dot(dir, L), 0.0);
        vec3 sunTint = (preset >= 2) ? vec3(1.0, 0.78, 0.44) : vec3(1.0, 0.86, 0.62);
        sky += sunTint * (pow(sunAmt, 14.0) * 0.26 + pow(sunAmt, 96.0) * 0.70);
        sky += horizon * (exp(-abs(dir.y) * 11.0) * 0.16);
        outFragColor = vec4((preset >= 2) ? filmicFinish(sky) : sky, 1.0);
        return;
    }

    // Animated swirling gas-giant cloud sea below orbital platform (matId 12)
    if (outMatId == 12) {
        float t = ubo.params.x * 0.14;
        vec2 uv = vec2(inWorldPos.x * 0.008 + t * 0.06, inWorldPos.z * 0.028);
        float shear = (fbm(vec3(uv * vec2(1.4, 2.2), ubo.params.y * 0.4)) - 0.5) * 0.55;
        float b1 = sin((uv.y * 6.5 + shear * 2.4) * 3.14159) * 0.5 + 0.5;
        float b2 = sin((uv.y * 15.0 - shear * 1.6 + t * 0.18) * 3.14159) * 0.5 + 0.5;
        vec3 col = mix(inColor.rgb * 0.38, mix(inColor.rgb * 1.24, vec3(0.96, 0.91, 0.82), 0.28), b1 * 0.68 + b2 * 0.32);
        col *= 0.56 + 0.44 * max(dot(vec3(0, 1, 0), L), 0.18);
        float dist = length(camPos - inWorldPos);
        float fogAmt = 1.0 - exp(-pow(max(dist * ubo.fogColor.w * 0.82, 0.0001), 1.65));
        col = mix(col, ubo.fogColor.rgb * ((preset >= 2) ? 0.78 : 1.0), clamp(fogAmt, 0.0, 0.98));
        if (preset >= 2) col = filmicFinish(col);
        outFragColor = vec4(col, 1.0);
        return;
    }

    // Sun animated boiling plasma (matId 2)
    if (outMatId == 2) {
        float t = ubo.params.x * 0.45;
        vec3 p = normalize(inObjPos) * 4.5;
        float n = fbm(p + vec3(t, -t * 0.6, t * 0.35));
        float n2 = fbm(p * 2.2 - vec3(t * 0.8, t * 0.5, 0.0));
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
    float specStrength = 0.14;
    float glintStrength = 0.0;
    float rimStrength = isSkyPlanet ? 0.38 : ((ubo.lightDir.w > 0.5) ? 0.30 : (preset >= 2 ? 0.34 : 0.06));
    vec3 rimColor = mix(baseCol, vec3(0.76, 0.88, 1.0), 0.55);
    // Chiaroscuro: drop flat ambient sharply on HIGH for deep moody shadows
    float ambient = isSkyPlanet ? 0.035 : ((ubo.lightDir.w > 0.5) ? 0.09 : (preset >= 2 ? 0.095 : 0.28));
    vec3 ambientTint = (preset >= 2 && !isSkyPlanet) ? vec3(0.48, 0.58, 0.86) : vec3(1.0);
    float ao = 1.0;
    vec3 op = normalize(inObjPos);
    bool isGas = (matId == 5 || matId == 7);

    if (matId == 3) {
        float n = fbm(op * 6.0 + ubo.params.y * 0.3);
        float crater = smoothstep(0.24, 0.44, vnoise(op * 14.0 + 3.1));
        baseCol *= (0.58 + 0.56 * n) * (0.72 + 0.30 * crater);
        specStrength = 0.08;
        if (preset >= 2) {
            N = bumpSimple(N, op, 18.0, 0.055);
            ao = 0.65 + 0.35 * crater;
        }
    } else if (matId == 4) {
        float cont = fbm(op * 3.4 + vec3(1.2, 0.0, 2.7));
        float land = smoothstep(0.49, 0.55, cont);
        float poles = smoothstep(0.78, 0.90, abs(op.y));
        vec3 ocean = vec3(0.04, 0.22, 0.68) * (0.82 + 0.32 * vnoise(op * 9.0));
        vec3 grass = mix(vec3(0.11, 0.42, 0.16), vec3(0.60, 0.48, 0.24), smoothstep(0.55, 0.78, cont));
        baseCol = mix(ocean, grass, land);
        baseCol = mix(baseCol, vec3(0.92, 0.95, 0.99), poles);
        float clouds = smoothstep(0.56, 0.74, fbm(op * 5.2 + vec3(ubo.params.x * 0.04, 0.0, 0.0)));
        baseCol = mix(baseCol, vec3(0.97, 0.98, 1.0), clouds * 0.56);
        specStrength = mix(0.62, 0.06, max(land, clouds));
        specPower = 52.0;
        rimStrength = isSkyPlanet ? 0.52 : 0.58;
        rimColor = vec3(0.28, 0.68, 1.0);
        if (preset >= 2 && land > 0.3) N = bumpSimple(N, op, 14.0, 0.032);
    } else if (matId == 5) {
        // Silky horizontally stretched turbulent bands — ZERO isotropic pimple noise!
        baseCol = gasGiantBands(op, baseCol, ubo.params.x);
        rimStrength = isSkyPlanet ? 0.32 : 0.40;
        rimColor = mix(baseCol, vec3(0.98, 0.88, 0.72), 0.36);
        specStrength = 0.05;
    } else if (matId == 6) {
        float crack = smoothstep(0.02, 0.14, crackField(op * 7.5));
        baseCol = mix(vec3(0.32, 0.24, 0.20), baseCol * (0.86 + 0.24 * fbm(op * 5.0)), crack);
        specStrength = 0.56;
        specPower = 56.0;
        glintStrength = 0.40;
        rimStrength = 0.46;
        rimColor = vec3(0.58, 0.86, 1.0);
        if (preset >= 2) {
            N = bumpSimple(N, op, 16.0, 0.04);
            ao = 0.45 + 0.55 * crack;
        }
    } else if (matId == 7) {
        // Venus: silky horizontal sulfuric clouds
        vec3 p = vec3(op.x * 1.4, op.y * 4.2, op.z * 1.4) + vec3(ubo.params.x * 0.015, 0.5, 0.0);
        float sw = (fbm(p) - 0.5) * 0.55;
        float b = sin((op.y + sw * 0.45) * 11.0) * 0.5 + 0.5;
        baseCol = mix(baseCol * 0.62, vec3(0.98, 0.82, 0.46), b * 0.58 + (sw + 0.5) * 0.25);
        rimStrength = 0.48;
        rimColor = vec3(1.0, 0.76, 0.36);
        specStrength = 0.04;
    } else if (matId == 8) {
        // Continuous procedural terrain: high-freq grit, strata, fracture cracks & slope realism
        vec3 wp = inWorldPos;
        float seed = ubo.params.y;
        float macro = fbm(wp * 0.048 + vec3(seed * 1.9, 0.0, seed * 0.7));
        float mid   = fbm(wp * 0.24  + vec3(3.1, wp.y * 0.35, 1.7));
        float grit  = vnoise(wp * 2.4);
        float peb   = vnoise(wp * 7.2);
        float strata = sin(wp.y * 4.8 + mid * 3.8) * 0.5 + 0.5;
        float crack = smoothstep(0.025, 0.22, crackField(wp * 0.42 + vec3(seed * 0.5)));

        float slope = 1.0 - clamp(N.y, 0.0, 1.0);
        float rockMask  = smoothstep(0.12, 0.42, slope);
        float basinMask = smoothstep(0.6, -1.2, wp.y);
        float peakMask  = smoothstep(2.6, 11.5, wp.y);

        vec3 dustCol  = baseCol * (0.64 + 0.42 * macro + 0.22 * (grit - 0.5) + 0.14 * (peb - 0.5));
        vec3 rockCol  = (baseCol * 0.40 + vec3(0.055, 0.052, 0.056)) * (0.62 + 0.58 * strata);
        vec3 basinCol = baseCol * 0.52;
        vec3 peakCol  = mix(baseCol * 1.12, vec3(0.76, 0.74, 0.72), 0.24);

        if (abs(seed - 4.0) < 0.1) {
            // Earth: weathered forest, ochre earth, sandy shore, glossy pools
            float wet = smoothstep(-0.32, -1.10, wp.y + (macro - 0.5) * 1.4);
            vec3 forest = vec3(0.09, 0.28, 0.12) * (0.72 + 0.46 * mid + 0.18 * (peb - 0.5));
            vec3 ochre  = vec3(0.46, 0.37, 0.22) * (0.78 + 0.34 * grit);
            vec3 shore  = vec3(0.54, 0.48, 0.32);
            vec3 water  = mix(vec3(0.06, 0.32, 0.50), vec3(0.02, 0.16, 0.38), wet);
            dustCol = mix(forest, ochre, smoothstep(0.42, 0.72, macro));
            dustCol = mix(dustCol, shore, smoothstep(0.08, 0.32, wet) * (1.0 - smoothstep(0.32, 0.55, wet)));
            dustCol = mix(dustCol, water, smoothstep(0.38, 0.62, wet));
            rockCol = vec3(0.20, 0.21, 0.23) * (0.65 + 0.55 * strata);
            specStrength = mix(0.14, 0.78, smoothstep(0.40, 0.62, wet));
            specPower = mix(34.0, 84.0, wet);
            glintStrength = 0.22 * smoothstep(0.40, 0.62, wet);
        } else if (abs(seed - 9.0) < 0.1) {
            // Europa fractured ice fissures + sparkle glints
            float fCrack = smoothstep(0.02, 0.14, crackField(wp * 0.22));
            dustCol = mix(vec3(0.22, 0.30, 0.40), dustCol * 1.04, fCrack);
            rockCol = mix(vec3(0.18, 0.26, 0.36), dustCol * 0.72, fCrack);
            specStrength = (preset >= 2) ? 0.72 : 0.36;
            specPower = 68.0;
            glintStrength = 0.48;
            if (preset >= 2) ao *= 0.45 + 0.55 * fCrack;
        } else if (abs(seed - 8.0) < 0.1) {
            // Io volcanic crust fissures with subtle dark obsidian cracks
            float vCrack = smoothstep(0.03, 0.16, crackField(wp * 0.32));
            dustCol = mix(vec3(0.12, 0.08, 0.04), dustCol, vCrack);
            specStrength = 0.22;
            specPower = 42.0;
        } else {
            specStrength = (preset >= 2) ? 0.22 : 0.06;
            specPower = 38.0;
            glintStrength = 0.14;
        }

        baseCol = mix(dustCol, basinCol, basinMask * 0.55);
        baseCol = mix(baseCol, rockCol, rockMask * 0.90);
        baseCol = mix(baseCol, peakCol, peakMask * 0.40);
        baseCol *= 0.84 + 0.28 * mid;

        if (preset >= 2) {
            // Heavy crevice darkening + sharp tactile bump
            ao *= clamp((0.62 + 0.38 * crack) * (1.0 - slope * 0.46) - basinMask * 0.20, 0.28, 1.0);
            baseCol *= 0.78 + 0.28 * crack;
            N = bumpPerturb(N, wp, 1.55, 0.11);
            rimColor = mix(baseCol, vec3(1.0, 0.86, 0.68), 0.48);
        }

        if (ubo.params2.x > 0.5) {
            float dFocus = length(wp.xz - ubo.params.zw);
            float mask = 1.0 - smoothstep(6.0, 14.0, dFocus);
            vec2 gf = abs(fract(wp.xz * 0.5 - 0.5) - 0.5) / max(fwidth(wp.xz * 0.5), vec2(0.01));
            float line = 1.0 - min(min(gf.x, gf.y), 1.0);
            float ring = 1.0 - smoothstep(0.04, 0.16, abs(dFocus - 8.0));
            baseCol = mix(baseCol, baseCol * 0.72 + vec3(0.18, 0.72, 0.88), (line * 0.16 + ring * 0.32) * mask);
        }
    } else if (matId == 9) {
        // Brushed dark alloy research platform deck with rivets, wear & glowing trims
        vec2 uv = inWorldPos.xz * 0.45;
        vec2 fuv = fract(uv);
        vec2 cell = abs(fuv - 0.5);
        float seam = smoothstep(0.455, 0.492, max(cell.x, cell.y));
        float panelHash = hash31(vec3(floor(uv), 3.0));
        float brushed = vnoise(vec3(inWorldPos.x * 1.6, 0.0, inWorldPos.z * 11.5));
        float wear = vnoise(inWorldPos * 1.8);
        vec3 alloy = mix(vec3(0.08, 0.11, 0.16), vec3(0.18, 0.22, 0.28), panelHash * 0.5 + brushed * 0.5);
        alloy *= 0.84 + 0.30 * wear;
        vec2 rc = abs(cell - vec2(0.40));
        float rivet = 1.0 - smoothstep(0.016, 0.034, length(rc));
        alloy += vec3(0.18, 0.22, 0.28) * rivet;
        baseCol = mix(alloy, vec3(0.03, 0.04, 0.07), seam * 0.92);
        float ring = abs(length(inWorldPos.xz) - 10.5);
        float conduit = 1.0 - smoothstep(0.06, 0.16, ring);
        float edgeTrim = smoothstep(22.4, 22.8, max(abs(inWorldPos.x), abs(inWorldPos.z)))
                       * (1.0 - smoothstep(23.1, 23.4, max(abs(inWorldPos.x), abs(inWorldPos.z))));
        baseCol += vec3(0.14, 0.82, 1.0) * conduit * 0.65 + vec3(1.0, 0.64, 0.16) * edgeTrim * 0.82;
        specStrength = (preset >= 2) ? 0.72 : 0.34;
        specPower = 54.0;
        glintStrength = 0.28;
        if (preset >= 2) {
            N = bumpSimple(N, inWorldPos, 5.2, 0.045);
            ao = 1.0 - seam * 0.48;
        }
        rimStrength = 0.08;
    } else {
        // Boulders, spires, astronauts, rovers, drones, props
        float seed = ubo.params.y;
        float n = vnoise(inWorldPos * 2.2);
        float crack = smoothstep(0.03, 0.22, crackField(inWorldPos * 1.15));
        float strata = sin(inWorldPos.y * 5.6 + n * 2.8) * 0.5 + 0.5;
        baseCol *= (0.76 + 0.32 * n);

        // Desaturate green blocky Earth rocks into dark weathered slate/granite + subtle moss on tops
        if (ubo.lightDir.w < 0.5 && abs(seed - 4.0) < 0.1 && inColor.g > inColor.r * 1.15 && inColor.g > inColor.b * 1.10) {
            float l = dot(baseCol, vec3(0.299, 0.587, 0.114));
            vec3 granite = mix(vec3(l * 0.78), vec3(0.19, 0.20, 0.22), 0.72) * (0.68 + 0.52 * strata);
            float moss = smoothstep(0.65, 0.88, N.y) * smoothstep(0.42, 0.75, n);
            baseCol = mix(granite, vec3(0.14, 0.26, 0.13), moss * 0.58);
        }

        if (preset >= 2) {
            N = bumpPerturb(N, inWorldPos, 2.4, 0.095);
            ao = 0.55 + 0.45 * crack;
            specStrength = 0.44;
            specPower = 48.0;
            glintStrength = 0.22;
        }
    }

    float rawNdl = dot(N, L);
    float ndl = isSkyPlanet ? smoothstep(-0.14, 0.72, rawNdl) : max(rawNdl, 0.0);
    if (ubo.lightDir.w > 0.5) ndl = smoothstep(-0.08, 0.90, rawNdl);

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), specPower) * specStrength * max(rawNdl, 0.0);
    // Crisp micro-glint sparkles on ice/crystals/wet stone/metal in HIGH mode
    if (preset >= 2 && glintStrength > 0.0 && !isGas) {
        float spk = hash31(floor(inWorldPos * 14.0));
        float sparkMask = smoothstep(0.86, 0.98, spk);
        spec += pow(max(dot(N, H), 0.0), 96.0) * glintStrength * sparkMask * 1.45 * max(rawNdl, 0.0);
    }

    float fresnel = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), isSkyPlanet ? 4.4 : (preset >= 2 ? 3.2 : 3.0));
    vec3 sunLightCol = (preset >= 2 && ubo.lightDir.w < 0.5) ? vec3(1.16, 1.00, 0.80) : vec3(1.0);
    vec3 col = baseCol * (ambient * ambientTint * ao + ndl * (preset >= 2 ? 1.12 : 0.92) * sunLightCol * (0.65 + 0.35 * ao))
             + vec3(spec) * sunLightCol;
    col += rimColor * fresnel * rimStrength * (isSkyPlanet ? (0.10 + 0.90 * ndl) : (0.18 + 0.82 * max(rawNdl, 0.0)));

    // MED & HIGH: blazing torchlike golden Anomaly point lights + glossy specular sheen
    if (preset >= 1 && ubo.lightDir.w < 0.5 && !isSkyPlanet) {
        vec3 anomDiff = vec3(0.0);
        vec3 anomSpec = vec3(0.0);
        float flicker = 0.84 + 0.16 * sin(ubo.params.x * 8.2 + inWorldPos.x * 0.65 + inWorldPos.z * 0.45);
        float boost = (preset >= 2) ? 2.45 : 1.45;
        for (int i = 0; i < 4; ++i) {
            float power = ubo.anomalyPos[i].w;
            if (power <= 0.01) continue;
            vec3 toL = (ubo.anomalyPos[i].xyz + vec3(0.0, 1.35, 0.0)) - inWorldPos;
            float d2 = dot(toL, toL) + 0.9;
            float att = power * flicker / (1.0 + d2 * 0.095);
            if (att < 0.012) continue;
            vec3 pL = normalize(toL);
            float pNdl = max(dot(N, pL), 0.0);
            vec3 pH = normalize(pL + V);
            float pSpec = pow(max(dot(N, pH), 0.0), max(specPower, 36.0)) * (specStrength + 0.22);
            vec3 torchCol = (preset >= 2) ? vec3(1.0, 0.60, 0.16) : vec3(1.0, 0.76, 0.28);
            anomDiff += torchCol * (pNdl * att * boost);
            if (preset >= 2) anomSpec += vec3(1.0, 0.78, 0.36) * (pSpec * att * 2.1);
        }
        col += baseCol * anomDiff + anomSpec;
    }

    // Distance horizon fog (exempt background sky planets)
    if (!isSkyPlanet && ubo.fogColor.w > 0.0) {
        float dist = length(camPos - inWorldPos);
        float fogAmt = 1.0 - exp(-pow(max(dist * ubo.fogColor.w, 0.0001), 1.65));
        vec3 fogCol = ubo.fogColor.rgb * ((preset >= 2) ? 0.76 : 1.0);
        col = mix(col, fogCol, clamp(fogAmt, 0.0, 0.98));
    }

    if (preset >= 2 && !isSkyPlanet) {
        col = filmicFinish(col);
    } else if (preset >= 2 && isSkyPlanet) {
        col = acesToneMap(col * 1.10);
    }

    outFragColor = vec4(col, inColor.a);
}
