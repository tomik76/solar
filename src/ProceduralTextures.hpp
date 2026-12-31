#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace solar {

struct TextureArrayPack {
    static constexpr uint32_t kSize = 512;
    static constexpr uint32_t kMipLevels = 5; // 512, 256, 128, 64, 32
    static constexpr uint32_t kLayers = 24;

    std::vector<uint8_t> albedoData;
    std::vector<uint8_t> normalData; // rgb = tangent normal, a = roughness
    std::vector<size_t> mipByteOffsets;
};

namespace texgen {

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float smoothstep(float e0, float e1, float x) {
    float t = clamp01((x - e0) / std::max(e1 - e0, 1e-6f));
    return t * t * (3.0f - 2.0f * t);
}
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline glm::vec3 mix3(const glm::vec3& a, const glm::vec3& b, float t) { return a + (b - a) * t; }

inline uint32_t hashU(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float hash3(int ix, int iy, int iz, uint32_t seed) {
    uint32_t h = hashU(static_cast<uint32_t>(ix) * 374761393u
                     ^ static_cast<uint32_t>(iy) * 668265263u
                     ^ static_cast<uint32_t>(iz) * 2147483647u
                     ^ seed * 1597334677u);
    return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

inline float vnoise3(const glm::vec3& p, uint32_t seed) {
    int ix = static_cast<int>(std::floor(p.x));
    int iy = static_cast<int>(std::floor(p.y));
    int iz = static_cast<int>(std::floor(p.z));
    float fx = p.x - ix;
    float fy = p.y - iy;
    float fz = p.z - iz;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    fz = fz * fz * (3.0f - 2.0f * fz);

    float c000 = hash3(ix, iy, iz, seed);
    float c100 = hash3(ix + 1, iy, iz, seed);
    float c010 = hash3(ix, iy + 1, iz, seed);
    float c110 = hash3(ix + 1, iy + 1, iz, seed);
    float c001 = hash3(ix, iy, iz + 1, seed);
    float c101 = hash3(ix + 1, iy, iz + 1, seed);
    float c011 = hash3(ix, iy + 1, iz + 1, seed);
    float c111 = hash3(ix + 1, iy + 1, iz + 1, seed);

    float x00 = mixf(c000, c100, fx);
    float x10 = mixf(c010, c110, fx);
    float x01 = mixf(c001, c101, fx);
    float x11 = mixf(c011, c111, fx);
    return mixf(mixf(x00, x10, fy), mixf(x01, x11, fy), fz);
}

inline float fbm3(glm::vec3 p, uint32_t seed, int octaves = 3) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise3(p, seed + static_cast<uint32_t>(i) * 31u);
        norm += amp;
        p = p * 2.09f + glm::vec3(1.7f, 3.1f, 2.3f);
        amp *= 0.5f;
    }
    return sum / norm;
}

inline int wrapInt(int k, int period) {
    int m = k % period;
    return (m < 0) ? (m + period) : m;
}

inline float tileNoise2(float u, float v, int period, uint32_t seed) {
    float x = u * static_cast<float>(period);
    float y = v * static_cast<float>(period);
    int ix = static_cast<int>(std::floor(x));
    int iy = static_cast<int>(std::floor(y));
    float fx = x - ix;
    float fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);

    int x0 = wrapInt(ix, period), x1 = wrapInt(ix + 1, period);
    int y0 = wrapInt(iy, period), y1 = wrapInt(iy + 1, period);

    float a = hash3(x0, y0, 0, seed);
    float b = hash3(x1, y0, 0, seed);
    float c = hash3(x0, y1, 0, seed);
    float d = hash3(x1, y1, 0, seed);
    return mixf(mixf(a, b, fx), mixf(c, d, fx), fy);
}

inline float tileFbm2(float u, float v, int basePeriod, uint32_t seed, int octaves = 4) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    int p = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * tileNoise2(u, v, p, seed + static_cast<uint32_t>(i) * 47u);
        norm += amp;
        p *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}

// True seamless irregular Voronoi distance-to-border for Pluto's Sputnik Planitia convection cells!
inline float tileVoronoiEdge(float u, float v, int period, uint32_t seed, float& outCellVal) {
    float x = u * static_cast<float>(period);
    float y = v * static_cast<float>(period);
    int ix = static_cast<int>(std::floor(x));
    int iy = static_cast<int>(std::floor(y));

    float d1 = 99.0f, d2 = 99.0f;
    float bestId = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = wrapInt(ix + dx, period);
            int cy = wrapInt(iy + dy, period);
            float ox = 0.15f + 0.70f * hash3(cx, cy, 1, seed);
            float oy = 0.15f + 0.70f * hash3(cx, cy, 2, seed);
            float px = static_cast<float>(ix + dx) + ox - x;
            float py = static_cast<float>(iy + dy) + oy - y;
            float d = std::sqrt(px * px + py * py);
            if (d < d1) {
                d2 = d1;
                d1 = d;
                bestId = hash3(cx, cy, 3, seed);
            } else if (d < d2) {
                d2 = d;
            }
        }
    }
    outCellVal = bestId;
    return clamp01(d2 - d1); // 0 right on irregular polygon seam, >0.2 inside cell
}

inline glm::vec3 sphereDir(float u, float v) {
    float theta = u * glm::two_pi<float>();
    float phi = std::clamp(v, 0.002f, 0.998f) * glm::pi<float>();
    float sp = std::sin(phi);
    return glm::vec3(sp * std::cos(theta), std::cos(phi), sp * std::sin(theta));
}

inline void writePixel(std::vector<uint8_t>& buf, size_t offset, uint32_t x, uint32_t y, uint32_t w,
                       const glm::vec3& rgb, float a) {
    size_t idx = offset + (static_cast<size_t>(y) * w + x) * 4;
    buf[idx + 0] = static_cast<uint8_t>(std::clamp(rgb.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    buf[idx + 1] = static_cast<uint8_t>(std::clamp(rgb.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    buf[idx + 2] = static_cast<uint8_t>(std::clamp(rgb.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    buf[idx + 3] = static_cast<uint8_t>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
}

inline void buildMipChain(std::vector<uint8_t>& buf, const std::vector<size_t>& offsets, uint32_t layer,
                          uint32_t baseSize, uint32_t mips, bool renormalizeNormal) {
    for (uint32_t m = 1; m < mips; ++m) {
        uint32_t srcW = baseSize >> (m - 1);
        uint32_t dstW = baseSize >> m;
        size_t srcOff = offsets[layer * mips + (m - 1)];
        size_t dstOff = offsets[layer * mips + m];
        for (uint32_t y = 0; y < dstW; ++y) {
            for (uint32_t x = 0; x < dstW; ++x) {
                float r = 0, g = 0, b = 0, a = 0;
                for (uint32_t dy = 0; dy < 2; ++dy) {
                    for (uint32_t dx = 0; dx < 2; ++dx) {
                        size_t s = srcOff + (static_cast<size_t>(y * 2 + dy) * srcW + (x * 2 + dx)) * 4;
                        r += buf[s + 0];
                        g += buf[s + 1];
                        b += buf[s + 2];
                        a += buf[s + 3];
                    }
                }
                r /= (4.0f * 255.0f);
                g /= (4.0f * 255.0f);
                b /= (4.0f * 255.0f);
                a /= (4.0f * 255.0f);
if (renormalizeNormal) {
                    float nx = r * 2.0f - 1.0f;
                    float ny = g * 2.0f - 1.0f;
                    float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                    glm::vec3 n = glm::normalize(glm::vec3(nx, ny, nz));
                    r = n.x * 0.5f + 0.5f;
                    g = n.y * 0.5f + 0.5f;
                    // b holds mip-averaged height unchanged for POM!
                }
                writePixel(buf, dstOff, x, y, dstW, { r, g, b }, a);
            }
        }
    }
}

inline void bakeNormalsFromHeight(std::vector<uint8_t>& nrmBuf, size_t nrmOff,
                                  const std::vector<float>& heights, const std::vector<float>& rough,
                                  uint32_t N, float strength, bool wrapY) {
    for (uint32_t y = 0; y < N; ++y) {
        uint32_t ym = (y > 0) ? (y - 1) : (wrapY ? (N - 1) : 0);
        uint32_t yp = (y + 1 < N) ? (y + 1) : (wrapY ? 0 : (N - 1));
        for (uint32_t x = 0; x < N; ++x) {
            uint32_t xm = (x > 0) ? (x - 1) : (N - 1);
            uint32_t xp = (x + 1 < N) ? (x + 1) : 0;
            float hL = heights[y * N + xm];
            float hR = heights[y * N + xp];
            float hD = heights[ym * N + x];
            float hU = heights[yp * N + x];
            glm::vec3 n = glm::normalize(glm::vec3((hL - hR) * strength, (hD - hU) * strength, 1.0f));
            // Pack (nx, ny, HEIGHT, ROUGHNESS) for true Parallax Occlusion Mapping with zero extra bindings!
            writePixel(nrmBuf, nrmOff, x, y, N, { n.x * 0.5f + 0.5f, n.y * 0.5f + 0.5f, clamp01(heights[y * N + x]) }, rough[y * N + x]);
        }
    }
}

} // namespace texgen

// 512x512 High-Res Astronomical Globe & Seamless Surface Material Pack
inline TextureArrayPack generateProceduralTexturePack() {
    using namespace texgen;
    TextureArrayPack pack;
    const uint32_t N = TextureArrayPack::kSize;
    const uint32_t M = TextureArrayPack::kMipLevels;
    const uint32_t L = TextureArrayPack::kLayers;

    size_t totalBytes = 0;
    pack.mipByteOffsets.resize(L * M);
    for (uint32_t layer = 0; layer < L; ++layer) {
        for (uint32_t m = 0; m < M; ++m) {
            pack.mipByteOffsets[layer * M + m] = totalBytes;
            uint32_t w = N >> m;
            totalBytes += static_cast<size_t>(w) * w * 4;
        }
    }
    pack.albedoData.resize(totalBytes, 255);
    pack.normalData.resize(totalBytes, 128);

    std::vector<float> hBuf(static_cast<size_t>(N) * N, 0.5f);
    std::vector<float> rBuf(static_cast<size_t>(N) * N, 0.85f);

    struct Crater { glm::vec3 dir; float rad; float depth; };
    auto makeCraters = [](uint32_t seed, int count) {
        std::vector<Crater> cs;
        for (int i = 0; i < count; ++i) {
            float z = hash3(i, 1, 0, seed) * 2.0f - 1.0f;
            float th = hash3(i, 2, 0, seed) * glm::two_pi<float>();
            float xy = std::sqrt(std::max(0.0f, 1.0f - z * z));
            float r = 0.035f + hash3(i, 3, 0, seed) * 0.14f;
            float d = 0.25f + hash3(i, 4, 0, seed) * 0.55f;
            cs.push_back({ { xy * std::cos(th), z, xy * std::sin(th) }, r, d });
        }
        return cs;
    };
    const auto moonCraters = makeCraters(401u, 48);
    const auto mercCraters = makeCraters(107u, 52);
    const auto charonCraters = makeCraters(911u, 28);
    const auto plutoCraters = makeCraters(733u, 24);

    auto evalCraterDelta = [](const glm::vec3& p, const std::vector<Crater>& cs) {
        float sum = 0.0f;
        for (const auto& c : cs) {
            float d = glm::length(p - c.dir);
            if (d < c.rad * 1.35f) {
                float u = d / c.rad;
                if (u < 0.78f) {
                    float t = u / 0.78f;
                    sum -= c.depth * (1.0f - t * t);
                } else {
                    float t = (u - 0.78f) / 0.57f;
                    float rim = std::sin(t * glm::pi<float>());
                    sum += c.depth * 0.36f * rim * rim;
                }
            }
        }
        return sum;
    };

    // --- 0..14: Crisp 512x512 Astronomical Planet & Moon Globes ---
    for (uint32_t layer = 0; layer <= 14; ++layer) {
        size_t albOff = pack.mipByteOffsets[layer * M];
        size_t nrmOff = pack.mipByteOffsets[layer * M];
        float bumpStrength = 2.6f;

        for (uint32_t y = 0; y < N; ++y) {
            float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(N);
            for (uint32_t x = 0; x < N; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(N);
                glm::vec3 d = sphereDir(u, v);
                glm::vec3 rgb(0.5f);
                float h = 0.5f;
                float r = 0.85f;

                if (layer == 0) { // Sol
                    float n = fbm3(d * 4.5f, 11u, 3);
                    rgb = mix3({ 0.96f, 0.34f, 0.05f }, { 1.0f, 0.95f, 0.58f }, smoothstep(0.22f, 0.78f, n));
                    h = n; r = 0.9f; bumpStrength = 0.3f;
                } else if (layer == 1) { // Mercury
                    float mare = fbm3(d * 3.8f, 19u, 3);
                    float cr = evalCraterDelta(d, mercCraters);
                    float fine = fbm3(d * 18.0f, 23u, 3);
                    h = 0.5f + (mare - 0.5f) * 0.42f + cr * 0.42f + (fine - 0.5f) * 0.16f;
                    rgb = mix3({ 0.25f, 0.23f, 0.22f }, { 0.58f, 0.55f, 0.51f }, smoothstep(0.30f, 0.72f, h));
                    rgb *= 0.85f + 0.28f * smoothstep(0.0f, 0.20f, cr);
                    r = 0.94f; bumpStrength = 3.6f;
                } else if (layer == 2) { // Venus sulfuric clouds
                    float w = (fbm3({ d.x * 2.0f, d.y * 5.0f, d.z * 2.0f }, 37u, 3) - 0.5f) * 0.55f;
                    float band = 0.5f + 0.5f * std::sin((d.y + w * 0.45f) * 14.0f);
                    float fine = fbm3({ d.x * 4.0f, d.y * 10.0f, d.z * 4.0f }, 41u, 3);
                    rgb = mix3({ 0.68f, 0.48f, 0.22f }, { 0.96f, 0.83f, 0.52f }, band * 0.65f + fine * 0.35f);
                    h = band * 0.4f; r = 0.78f; bumpStrength = 0.35f;
                } else if (layer == 3) { // Earth Blue Marble
                    float warp = (fbm3(d * 2.1f, 51u, 3) - 0.5f) * 0.75f;
                    float cont = fbm3(d * 3.0f + glm::vec3(warp, 0.2f, -warp * 0.8f), 59u, 4);
                    float det = fbm3(d * 14.0f, 61u, 3);
                    float elev = cont + (det - 0.5f) * 0.16f;
                    float land = smoothstep(0.478f, 0.522f, elev);
                    float coast = smoothstep(0.42f, 0.495f, elev) * (1.0f - land);
                    float lat = std::abs(d.y);
                    float polar = smoothstep(0.76f, 0.90f, lat + (det - 0.5f) * 0.10f);

                    glm::vec3 ocean = mix3({ 0.015f, 0.055f, 0.18f }, { 0.03f, 0.11f, 0.26f }, smoothstep(0.28f, 0.48f, elev));
                    ocean = mix3(ocean, { 0.06f, 0.24f, 0.30f }, coast * 0.85f);

                    float arid = smoothstep(0.08f, 0.34f, lat) * (1.0f - smoothstep(0.36f, 0.64f, lat))
                               * smoothstep(0.30f, 0.72f, fbm3(d * 4.4f, 67u, 3));
                    glm::vec3 forest = mix3({ 0.055f, 0.135f, 0.05f }, { 0.12f, 0.19f, 0.075f }, det);
                    glm::vec3 desert = mix3({ 0.40f, 0.31f, 0.19f }, { 0.56f, 0.46f, 0.30f }, det);
                    glm::vec3 landCol = mix3(forest, desert, arid * 0.88f);
                    landCol = mix3(landCol, { 0.26f, 0.24f, 0.22f }, smoothstep(0.66f, 0.82f, elev));

                    rgb = mix3(ocean, landCol, land);
                    rgb = mix3(rgb, { 0.88f, 0.92f, 0.96f }, polar);
                    h = mixf(0.45f, 0.50f + (elev - 0.48f) * 1.4f, land);
                    r = mixf(0.16f, 0.88f, std::max(land, polar));
                    bumpStrength = 2.2f;
                } else if (layer == 4) { // Moon
                    float mare = fbm3(d * 2.8f, 71u, 3);
                    float mareMask = smoothstep(0.38f, 0.58f, mare);
                    float cr = evalCraterDelta(d, moonCraters);
                    float grit = fbm3(d * 18.0f, 73u, 3);
                    h = 0.5f + mareMask * 0.18f + cr * 0.45f + (grit - 0.5f) * 0.12f;
                    rgb = mix3({ 0.22f, 0.23f, 0.25f }, { 0.64f, 0.65f, 0.67f }, mareMask);
                    rgb *= 0.82f + 0.30f * grit + 0.24f * smoothstep(0.0f, 0.22f, cr);
                    r = 0.95f; bumpStrength = 3.5f;
                } else if (layer == 5) { // Mars
                    float n = fbm3(d * 3.8f, 83u, 4);
                    float darkBasalt = smoothstep(0.48f, 0.68f, fbm3(d * 2.8f, 89u, 3));
                    float vmLon = smoothstep(0.35f, 0.82f, d.x) * (1.0f - smoothstep(0.70f, 0.98f, d.z));
                    float vmLat = std::exp(-std::pow((d.y + 0.06f * std::sin(d.z * 5.0f)) / 0.045f, 2.0f));
                    float valles = vmLon * vmLat;
                    float olympusD = glm::length(d - glm::normalize(glm::vec3(-0.72f, 0.28f, 0.63f)));
                    float olympus = std::exp(-olympusD * olympusD * 48.0f);
                    float caldera = std::exp(-olympusD * olympusD * 420.0f);
                    float polar = smoothstep(0.84f, 0.95f, std::abs(d.y) + (n - 0.5f) * 0.08f);

                    rgb = mix3({ 0.72f, 0.36f, 0.19f }, { 0.54f, 0.24f, 0.13f }, n);
                    rgb = mix3(rgb, { 0.28f, 0.18f, 0.14f }, darkBasalt * 0.58f);
                    rgb = mix3(rgb, { 0.20f, 0.10f, 0.07f }, valles * 0.88f);
                    rgb = mix3(rgb, { 0.44f, 0.24f, 0.16f }, olympus * 0.65f);
                    rgb = mix3(rgb, { 0.24f, 0.12f, 0.09f }, caldera * 0.65f);
                    rgb = mix3(rgb, { 0.92f, 0.91f, 0.90f }, polar);
                    h = 0.5f + n * 0.25f - valles * 0.45f + olympus * 0.45f - caldera * 0.25f;
                    r = mixf(0.92f, 0.70f, polar); bumpStrength = 3.0f;
                } else if (layer == 6) { // Jupiter (Crisp Juno belts, festoons, Great Red Spot)
                    glm::vec3 p1(d.x * 1.5f, d.y * 6.0f, d.z * 1.5f);
                    float shear = (fbm3(p1, 101u, 3) - 0.5f) * 0.28f;
                    float eddy = (fbm3({ d.x * 4.5f - shear * 2.4f, d.y * 16.0f, d.z * 4.5f }, 103u, 3) - 0.5f) * 0.12f;
                    float lat = d.y + shear * 0.28f + eddy * 0.22f;
                    float b1 = 0.5f + 0.5f * std::sin(lat * 20.0f);
                    float b2 = 0.5f + 0.5f * std::sin(lat * 44.0f + 0.9f);
                    float b3 = 0.5f + 0.5f * std::sin(lat * 8.0f - 0.4f);
                    glm::vec3 cream(0.90f, 0.85f, 0.74f);
                    glm::vec3 ochre(0.66f, 0.40f, 0.23f);
                    glm::vec3 rust(0.44f, 0.21f, 0.12f);
                    rgb = mix3(rust, ochre, b1);
                    rgb = mix3(rgb, cream, smoothstep(0.28f, 0.82f, b2 * 0.55f + b3 * 0.45f));
                    // Subtle bluish-grey equatorial festoons
                    float fest = smoothstep(0.68f, 0.86f, eddy + 0.5f) * (1.0f - smoothstep(0.05f, 0.25f, std::abs(d.y)));
                    rgb = mix3(rgb, { 0.44f, 0.48f, 0.56f }, fest * 0.45f);
                    glm::vec3 sc = glm::normalize(glm::vec3(0.76f, -0.24f, 0.60f));
                    glm::vec3 tang = glm::normalize(glm::cross({ 0, 1, 0 }, sc));
                    float dx = glm::dot(d - sc, tang);
                    float dy = (d.y - sc.y) * 2.15f;
                    float dist2 = dx * dx + dy * dy;
                    float spot = std::exp(-dist2 * 55.0f);
                    float ring = std::exp(-dist2 * 22.0f) * (1.0f - spot * 0.6f);
                    rgb = mix3(rgb, cream * 0.96f, ring * 0.48f);
                    rgb = mix3(rgb, { 0.76f, 0.25f, 0.13f }, spot * 0.88f);
                    rgb = mix3(rgb, { 0.34f, 0.33f, 0.36f }, smoothstep(0.62f, 0.95f, std::abs(d.y)));
                    h = 0.5f + b1 * 0.08f; r = 0.80f; bumpStrength = 0.3f;
                } else if (layer == 7) { // Io
                    float n = fbm3(d * 4.5f, 113u, 3);
                    float rust = smoothstep(0.46f, 0.78f, fbm3(d * 5.6f, 127u, 3));
                    float patera = smoothstep(0.71f, 0.86f, fbm3(d * 8.0f, 131u, 3));
                    rgb = mix3({ 0.84f, 0.74f, 0.26f }, { 0.74f, 0.38f, 0.12f }, rust);
                    rgb *= 0.82f + 0.28f * n;
                    rgb = mix3(rgb, { 0.12f, 0.08f, 0.06f }, patera * 0.88f);
                    h = 0.5f + n * 0.2f - patera * 0.35f; r = 0.88f; bumpStrength = 2.2f;
                } else if (layer == 8) { // Europa
                    float warp = (fbm3(d * 3.0f, 137u, 3) - 0.5f) * 1.1f;
                    float s1 = std::pow(std::abs(std::sin(glm::dot(d, glm::normalize(glm::vec3(0.6f, 0.7f, 0.3f))) * 15.0f + warp * 3.0f)), 10.0f);
                    float s2 = std::pow(std::abs(std::sin(glm::dot(d, glm::normalize(glm::vec3(-0.7f, 0.4f, 0.6f))) * 21.0f - warp * 2.5f)), 14.0f);
                    float streak = clamp01(s1 * 0.7f + s2 * 0.6f);
                    float iceN = fbm3(d * 9.0f, 139u, 3);
                    rgb = mix3({ 0.76f, 0.84f, 0.90f }, { 0.50f, 0.34f, 0.26f }, streak * 0.72f);
                    rgb *= 0.90f + 0.16f * iceN;
                    h = 0.5f + iceN * 0.15f - streak * 0.18f; r = mixf(0.32f, 0.65f, streak); bumpStrength = 1.8f;
                } else if (layer == 9) { // Saturn (Cassini delicate golden-ochre bands & hexagon polar hood)
                    float shear = (fbm3({ d.x * 1.4f, d.y * 5.8f, d.z * 1.4f }, 149u, 3) - 0.5f) * 0.12f;
                    float lat = d.y + shear * 0.18f;
                    float b1 = 0.5f + 0.5f * std::sin(lat * 24.0f);
                    float b2 = 0.5f + 0.5f * std::sin(lat * 52.0f + 1.0f);
                    float eqBand = 1.0f - smoothstep(0.0f, 0.22f, std::abs(d.y));
                    rgb = mix3({ 0.68f, 0.58f, 0.40f }, { 0.92f, 0.86f, 0.68f }, b1 * 0.62f + b2 * 0.38f);
                    rgb = mix3(rgb, { 0.95f, 0.90f, 0.74f }, eqBand * 0.40f);
                    rgb = mix3(rgb, { 0.44f, 0.48f, 0.46f }, smoothstep(0.66f, 0.95f, std::abs(d.y)));
                    h = 0.5f + b1 * 0.04f; r = 0.82f; bumpStrength = 0.20f;
                } else if (layer == 10) { // Titan
                    float haze = fbm3(d * 3.2f, 157u, 3);
                    float band = 0.5f + 0.5f * std::sin(d.y * 8.0f + haze * 1.5f);
                    float kraken = smoothstep(0.55f, 0.85f, d.y) * smoothstep(0.45f, 0.72f, fbm3(d * 4.5f, 163u, 3));
                    rgb = mix3({ 0.68f, 0.40f, 0.14f }, { 0.88f, 0.62f, 0.24f }, band * 0.55f + haze * 0.45f);
                    rgb = mix3(rgb, { 0.36f, 0.22f, 0.10f }, kraken * 0.45f);
                    h = 0.5f; r = 0.72f; bumpStrength = 0.2f;
                } else if (layer == 11) { // Uranus
                    float b = 0.5f + 0.5f * std::sin(d.y * 9.0f + fbm3(d * 2.5f, 173u, 3) * 0.6f);
                    rgb = mix3({ 0.42f, 0.76f, 0.82f }, { 0.64f, 0.90f, 0.94f }, b);
                    h = 0.5f; r = 0.75f; bumpStrength = 0.2f;
                } else if (layer == 12) { // Neptune
                    float b = 0.5f + 0.5f * std::sin(d.y * 12.0f + fbm3(d * 3.0f, 181u, 3) * 0.8f);
                    float cirrus = smoothstep(0.66f, 0.86f, fbm3({ d.x * 2.0f, d.y * 11.0f, d.z * 2.0f }, 191u, 3));
                    glm::vec3 sc = glm::normalize(glm::vec3(0.68f, -0.22f, 0.70f));
                    float ds = std::exp(-glm::dot(d - sc, d - sc) * 42.0f);
                    rgb = mix3({ 0.12f, 0.26f, 0.76f }, { 0.24f, 0.46f, 0.92f }, b);
                    rgb = mix3(rgb, { 0.06f, 0.12f, 0.44f }, ds * 0.78f);
                    rgb = mix3(rgb, { 0.86f, 0.92f, 1.0f }, cirrus * 0.48f);
                    h = 0.5f; r = 0.72f; bumpStrength = 0.25f;
                } else if (layer == 13) { // Pluto (High-detail New Horizons: Tombaugh Regio Heart + Cthulhu Macula + craters!)
                    float n = fbm3(d * 4.2f, 197u, 3);
                    float fine = fbm3(d * 14.0f, 193u, 3);
                    float cr = evalCraterDelta(d, plutoCraters);
                    float cthulhu = smoothstep(0.40f, 0.74f, fbm3(d * 2.6f, 199u, 3))
                                  * (1.0f - smoothstep(0.05f, 0.48f, std::abs(d.y + 0.14f)));
                    // Sputnik Planitia + right lobe of Tombaugh Heart facing Charon
                    glm::vec3 hc = glm::normalize(glm::vec3(-0.35f, 0.04f, -0.93f));
                    glm::vec3 tang = glm::normalize(glm::cross({ 0, 1, 0 }, hc));
                    float hx = glm::dot(d - hc, tang);
                    float hy = d.y - hc.y - 0.18f * std::abs(hx);
                    float heart = smoothstep(0.48f, 0.22f, std::sqrt(hx * hx * 1.05f + hy * hy * 1.35f) + (n - 0.5f) * 0.14f);

                    rgb = mix3({ 0.62f, 0.52f, 0.44f }, { 0.78f, 0.68f, 0.58f }, n);
                    rgb *= 0.86f + 0.28f * fine;
                    rgb = mix3(rgb, { 0.30f, 0.13f, 0.09f }, cthulhu * 0.88f);
                    rgb = mix3(rgb, { 0.93f, 0.90f, 0.85f }, heart * 0.94f);
                    h = 0.5f + (1.0f - heart) * ((n - 0.5f) * 0.42f + cr * 0.42f);
                    r = mixf(0.88f, 0.42f, heart); bumpStrength = 2.8f;
                } else { // 14: Charon (Mordor Macula + Serenity Chasma + Craters)
                    float n = fbm3(d * 4.5f, 211u, 3);
                    float cr = evalCraterDelta(d, charonCraters);
                    float mordor = smoothstep(0.54f, 0.82f, d.y + (n - 0.5f) * 0.16f);
                    float chasm = std::exp(-std::pow((d.y + 0.05f + 0.05f * std::sin(d.x * 4.0f)) / 0.042f, 2.0f))
                                * smoothstep(-0.3f, 0.2f, d.z);
                    rgb = mix3({ 0.46f, 0.47f, 0.49f }, { 0.70f, 0.70f, 0.72f }, n);
                    rgb = mix3(rgb, { 0.36f, 0.18f, 0.14f }, mordor * 0.85f);
                    rgb = mix3(rgb, { 0.20f, 0.21f, 0.24f }, chasm * 0.80f);
                    h = 0.5f + n * 0.25f + cr * 0.38f - chasm * 0.45f;
                    r = 0.88f; bumpStrength = 2.8f;
                }

                hBuf[y * N + x] = h;
                rBuf[y * N + x] = r;
                writePixel(pack.albedoData, albOff, x, y, N, rgb, 1.0f);
            }
        }
        bakeNormalsFromHeight(pack.normalData, nrmOff, hBuf, rBuf, N, bumpStrength, false);
        buildMipChain(pack.albedoData, pack.mipByteOffsets, layer, N, M, false);
        buildMipChain(pack.normalData, pack.mipByteOffsets, layer, N, M, true);
    }

    // --- 15..23: Crisp 512x512 Seamless Tileable Surface Materials ---
    for (uint32_t layer = 15; layer < L; ++layer) {
        size_t albOff = pack.mipByteOffsets[layer * M];
        size_t nrmOff = pack.mipByteOffsets[layer * M];
        float bumpStrength = 2.6f;

        for (uint32_t y = 0; y < N; ++y) {
            float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(N);
            for (uint32_t x = 0; x < N; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(N);
                glm::vec3 rgb(0.5f);
                float h = 0.5f;
                float r = 0.85f;

                if (layer == 15) { // Moon Regolith & Fine Basalt Grit
                    float base = tileFbm2(u, v, 4, 301u, 4);
                    float grit = tileFbm2(u, v, 16, 307u, 3);
                    float pebble = tileNoise2(u, v, 96, 311u);
                    h = base * 0.48f + grit * 0.34f + pebble * 0.18f;
                    rgb = mix3({ 0.23f, 0.24f, 0.26f }, { 0.54f, 0.55f, 0.57f }, h);
                    rgb *= 0.86f + 0.24f * pebble;
                    r = 0.94f; bumpStrength = 2.8f;
                } else if (layer == 16) { // Mars Regolith Dust & Basalt Gravel (NO ugly washboard sine!)
                    float base = tileFbm2(u, v, 4, 331u, 4);
                    float streak = tileFbm2(u * 0.5f, v * 1.5f, 8, 337u, 3);
                    float gravel = tileNoise2(u, v, 48, 347u);
                    float fine = tileNoise2(u, v, 96, 349u);
                    h = base * 0.46f + streak * 0.24f + gravel * 0.18f + fine * 0.12f;
                    rgb = mix3({ 0.42f, 0.20f, 0.11f }, { 0.72f, 0.36f, 0.18f }, base * 0.65f + streak * 0.35f);
                    rgb *= 0.86f + 0.24f * gravel;
                    r = 0.92f; bumpStrength = 2.4f;
} else if (layer == 17) { // Europa Crisp Glacial Blue-White Ice & Fine Salt Fractures
                    float base = tileFbm2(u, v, 6, 353u, 4);
                    float warp = (tileFbm2(u, v, 4, 357u, 2) - 0.5f) * 0.45f;
                    float s1 = std::pow(std::abs(std::sin((u * 2.0f + v * 3.0f + warp) * glm::pi<float>())), 28.0f);
                    float s2 = std::pow(std::abs(std::sin((u * -3.0f + v * 2.0f - warp * 0.8f) * glm::pi<float>())), 32.0f);
                    float streak = clamp01(s1 * 0.8f + s2 * 0.7f);
                    float frost = tileNoise2(u, v, 64, 359u);
                    h = base * 0.55f + frost * 0.25f - streak * 0.30f;
                    rgb = mix3({ 0.72f, 0.84f, 0.94f }, { 0.92f, 0.96f, 1.0f }, base * 0.7f + frost * 0.3f);
                    rgb = mix3(rgb, { 0.54f, 0.46f, 0.44f }, streak * 0.42f);
                    r = mixf(0.28f, 0.74f, streak); bumpStrength = 2.0f;
                } else if (layer == 18) { // Io Sulfur Crust & Basalt
                    float base = tileFbm2(u, v, 4, 367u, 4);
                    float rust = smoothstep(0.46f, 0.74f, tileFbm2(u, v, 8, 373u, 3));
                    float grit = tileNoise2(u, v, 48, 379u);
                    h = base * 0.60f + grit * 0.40f;
                    rgb = mix3({ 0.74f, 0.62f, 0.20f }, { 0.58f, 0.30f, 0.12f }, rust);
                    rgb *= 0.80f + 0.32f * h;
                    r = 0.88f; bumpStrength = 2.6f;
                } else if (layer == 19) { // Titan Fine Dark Hydrocarbon Silt & Subtle Water-Ice Gravel
                    float base = tileFbm2(u, v, 6, 383u, 4);
                    float silt = tileFbm2(u, v, 24, 387u, 3);
                    float gravel = tileNoise2(u, v, 96, 389u);
                    h = base * 0.50f + silt * 0.35f + gravel * 0.15f;
                    rgb = mix3({ 0.14f, 0.09f, 0.055f }, { 0.34f, 0.23f, 0.13f }, base * 0.6f + silt * 0.4f);
                    rgb *= 0.88f + 0.22f * gravel;
                    r = 0.88f; bumpStrength = 1.8f;
                } else if (layer == 20) { // Pluto Sputnik Planitia Irregular Voronoi Nitrogen Convection Cells!
                    float cellId = 0.0f;
                    float warpU = u + (tileFbm2(u, v, 3, 401u, 2) - 0.5f) * 0.10f;
                    float warpV = v + (tileFbm2(u, v, 3, 403u, 2) - 0.5f) * 0.10f;
                    float borderDist = tileVoronoiEdge(warpU, warpV, 3, 409u, cellId);
                    float trough = 1.0f - smoothstep(0.02f, 0.14f, borderDist);
                    float frost = tileFbm2(u, v, 12, 419u, 3);
                    h = 0.55f - trough * 0.18f + (frost - 0.5f) * 0.08f;
                    glm::vec3 cellCream = mix3({ 0.85f, 0.83f, 0.80f }, { 0.92f, 0.89f, 0.86f }, cellId * 0.5f + frost * 0.5f);
                    glm::vec3 seamPink(0.70f, 0.60f, 0.56f);
                    rgb = mix3(cellCream, seamPink, trough * 0.55f);
                    r = mixf(0.44f, 0.72f, trough); bumpStrength = 1.3f;
                } else if (layer == 21) { // Charon Fractured Ice & Chasm Slate
                    float base = tileFbm2(u, v, 6, 431u, 4);
                    float grit = tileNoise2(u, v, 64, 433u);
                    h = base * 0.66f + grit * 0.34f;
                    rgb = mix3({ 0.30f, 0.31f, 0.34f }, { 0.64f, 0.65f, 0.68f }, h);
                    r = 0.86f; bumpStrength = 2.6f;
                } else if (layer == 22) { // Mercury Scorched Pitted Basalt
                    float base = tileFbm2(u, v, 6, 439u, 4);
                    float pits = smoothstep(0.28f, 0.55f, tileNoise2(u, v, 24, 443u));
                    float grit = tileNoise2(u, v, 80, 449u);
                    h = base * 0.45f + pits * 0.35f + grit * 0.20f;
                    rgb = mix3({ 0.18f, 0.17f, 0.16f }, { 0.44f, 0.41f, 0.38f }, h);
                    r = 0.94f; bumpStrength = 3.0f;
                } else { // 23: Brushed Aerospace Alloy Research Deck / Catwalk Grate
                    float pu = std::fmod(u * 4.0f, 1.0f);
                    float pv = std::fmod(v * 4.0f, 1.0f);
                    float edge = std::max(std::abs(pu - 0.5f), std::abs(pv - 0.5f));
                    float seam = smoothstep(0.46f, 0.495f, edge);
                    float panelSeed = hash3(static_cast<int>(u * 4.0f), static_cast<int>(v * 4.0f), 0, 503u);
                    float brush = tileNoise2(u * 0.5f, v * 4.0f, 32, 509u);
                    float rivetD = glm::length(glm::vec2(std::abs(pu - 0.5f) - 0.40f, std::abs(pv - 0.5f) - 0.40f));
                    float rivet = 1.0f - smoothstep(0.018f, 0.038f, rivetD);
                    h = 0.5f + brush * 0.08f - seam * 0.45f + rivet * 0.20f;
                    rgb = mix3({ 0.10f, 0.13f, 0.18f }, { 0.18f, 0.22f, 0.28f }, panelSeed * 0.5f + brush * 0.5f);
                    rgb = mix3(rgb, { 0.04f, 0.05f, 0.08f }, seam * 0.92f);
                    rgb += glm::vec3(0.16f, 0.20f, 0.26f) * rivet;
                    r = mixf(0.38f, 0.78f, seam); bumpStrength = 2.4f;
                }

                hBuf[y * N + x] = h;
                rBuf[y * N + x] = r;
                writePixel(pack.albedoData, albOff, x, y, N, rgb, 1.0f);
            }
        }
        bakeNormalsFromHeight(pack.normalData, nrmOff, hBuf, rBuf, N, bumpStrength, true);
        buildMipChain(pack.albedoData, pack.mipByteOffsets, layer, N, M, false);
        buildMipChain(pack.normalData, pack.mipByteOffsets, layer, N, M, true);
    }

    return pack;
}

} // namespace solar
