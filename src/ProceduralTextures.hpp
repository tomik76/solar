#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace solar {

struct TextureArrayPack {
    static constexpr uint32_t kSize = 512;
    static constexpr uint32_t kMipLevels = 5; // 512, 256, 128, 64, 32
    static constexpr uint32_t kLayers = 24;

    std::vector<uint8_t> albedoData;
    std::vector<uint8_t> normalData; // (nx, ny, height, roughness)
    std::vector<size_t> mipByteOffsets;
};

namespace texgen {

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float smoothstep(float e0, float e1, float x) {
    if (std::abs(e1 - e0) < 1e-6f) return (x >= e1) ? 1.0f : 0.0f;
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline glm::vec3 mix3(const glm::vec3& a, const glm::vec3& b, float t) { return a + (b - a) * t; }

inline uint32_t hashU(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16; return x;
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
    float fx = p.x - ix, fy = p.y - iy, fz = p.z - iz;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    fz = fz * fz * (3.0f - 2.0f * fz);
    float x00 = mixf(hash3(ix, iy, iz, seed), hash3(ix + 1, iy, iz, seed), fx);
    float x10 = mixf(hash3(ix, iy + 1, iz, seed), hash3(ix + 1, iy + 1, iz, seed), fx);
    float x01 = mixf(hash3(ix, iy, iz + 1, seed), hash3(ix + 1, iy, iz + 1, seed), fx);
    float x11 = mixf(hash3(ix, iy + 1, iz + 1, seed), hash3(ix + 1, iy + 1, iz + 1, seed), fx);
    return mixf(mixf(x00, x10, fy), mixf(x01, x11, fy), fz);
}

inline float fbm3(glm::vec3 p, uint32_t seed, int octaves = 3) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise3(p, seed + static_cast<uint32_t>(i) * 31u);
        norm += amp; p = p * 2.09f + glm::vec3(1.7f, 3.1f, 2.3f); amp *= 0.5f;
    }
    return sum / norm;
}

inline int wrapInt(int k, int period) { int m = k % period; return (m < 0) ? (m + period) : m; }

inline float tileNoise2(float u, float v, int period, uint32_t seed) {
    float x = u * static_cast<float>(period), y = v * static_cast<float>(period);
    int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    int x0 = wrapInt(ix, period), x1 = wrapInt(ix + 1, period);
    int y0 = wrapInt(iy, period), y1 = wrapInt(iy + 1, period);
    return mixf(mixf(hash3(x0, y0, 0, seed), hash3(x1, y0, 0, seed), fx),
                mixf(hash3(x0, y1, 0, seed), hash3(x1, y1, 0, seed), fx), fy);
}

inline float tileFbm2(float u, float v, int basePeriod, uint32_t seed, int octaves = 4) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    int p = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * tileNoise2(u, v, p, seed + static_cast<uint32_t>(i) * 47u);
        norm += amp; p *= 2; amp *= 0.5f;
    }
    return sum / norm;
}

inline float tileVoronoiEdge(float u, float v, int period, uint32_t seed, float& outCellVal) {
    float x = u * static_cast<float>(period), y = v * static_cast<float>(period);
    int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    float d1 = 99.0f, d2 = 99.0f, bestId = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = wrapInt(ix + dx, period), cy = wrapInt(iy + dy, period);
            float px = static_cast<float>(ix + dx) + 0.15f + 0.70f * hash3(cx, cy, 1, seed) - x;
            float py = static_cast<float>(iy + dy) + 0.15f + 0.70f * hash3(cx, cy, 2, seed) - y;
            float d = std::sqrt(px * px + py * py);
            if (d < d1) { d2 = d1; d1 = d; bestId = hash3(cx, cy, 3, seed); }
            else if (d < d2) { d2 = d; }
        }
    }
    outCellVal = bestId;
    return clamp01(d2 - d1);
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
        uint32_t srcW = baseSize >> (m - 1), dstW = baseSize >> m;
        size_t srcOff = offsets[layer * mips + (m - 1)], dstOff = offsets[layer * mips + m];
        for (uint32_t y = 0; y < dstW; ++y) {
            for (uint32_t x = 0; x < dstW; ++x) {
                float r = 0, g = 0, b = 0, a = 0;
                for (uint32_t dy = 0; dy < 2; ++dy) {
                    for (uint32_t dx = 0; dx < 2; ++dx) {
                        size_t s = srcOff + (static_cast<size_t>(y * 2 + dy) * srcW + (x * 2 + dx)) * 4;
                        r += buf[s + 0]; g += buf[s + 1]; b += buf[s + 2]; a += buf[s + 3];
                    }
                }
                r /= 1020.0f; g /= 1020.0f; b /= 1020.0f; a /= 1020.0f;
                if (renormalizeNormal) {
                    float nx = r * 2.0f - 1.0f, ny = g * 2.0f - 1.0f;
                    float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                    glm::vec3 n = glm::normalize(glm::vec3(nx, ny, nz));
                    r = n.x * 0.5f + 0.5f; g = n.y * 0.5f + 0.5f;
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
            glm::vec3 n = glm::normalize(glm::vec3((heights[y * N + xm] - heights[y * N + xp]) * strength,
                                                   (heights[ym * N + x] - heights[yp * N + x]) * strength, 1.0f));
            writePixel(nrmBuf, nrmOff, x, y, N, { n.x * 0.5f + 0.5f, n.y * 0.5f + 0.5f, clamp01(heights[y * N + x]) }, rough[y * N + x]);
        }
    }
}

// Loads a real NASA/ESA equirectangular image (.jpg/.png) from assets/planets/<name>.* and resamples cleanly
inline bool tryLoadRealPlanetPhoto(const char* name, uint32_t layer, uint32_t N,
                                   std::vector<uint8_t>& albBuf, size_t albOff,
                                   std::vector<float>& hBuf, std::vector<float>& rBuf, float& outBump) {
    const std::string paths[2] = {
        std::string("./assets/planets/") + name + ".jpg",
        std::string("./assets/planets/") + name + ".png"
    };
    int sw = 0, sh = 0, comp = 0;
    unsigned char* src = nullptr;
    for (const auto& p : paths) {
        src = stbi_load(p.c_str(), &sw, &sh, &comp, 4);
        if (src) break;
    }
    if (!src || sw <= 0 || sh <= 0) return false;

    for (uint32_t y = 0; y < N; ++y) {
        float sy = ((static_cast<float>(y) + 0.5f) / static_cast<float>(N)) * static_cast<float>(sh) - 0.5f;
        int y0 = std::clamp(static_cast<int>(std::floor(sy)), 0, sh - 1);
        int y1 = std::min(y0 + 1, sh - 1);
        float fy = clamp01(sy - static_cast<float>(y0));
        for (uint32_t x = 0; x < N; ++x) {
            float sx = ((static_cast<float>(x) + 0.5f) / static_cast<float>(N)) * static_cast<float>(sw) - 0.5f;
            int ix0 = static_cast<int>(std::floor(sx));
            float fx = sx - static_cast<float>(ix0);
            int x0 = wrapInt(ix0, sw), x1 = wrapInt(ix0 + 1, sw);

            auto sample = [&](int px, int py) {
                size_t i = (static_cast<size_t>(py) * sw + px) * 4;
                return glm::vec3(src[i], src[i + 1], src[i + 2]) / 255.0f;
            };
            glm::vec3 c0 = mix3(sample(x0, y0), sample(x1, y0), fx);
            glm::vec3 c1 = mix3(sample(x0, y1), sample(x1, y1), fx);
            glm::vec3 rgb = mix3(c0, c1, fy);

            writePixel(albBuf, albOff, x, y, N, rgb, 1.0f);
            float lum = glm::dot(rgb, glm::vec3(0.299f, 0.587f, 0.114f));
            hBuf[y * N + x] = lum;

            // Smart roughness per real world
            if (layer == 3) { // Earth: glossy oceans, matte continents
                bool isWater = (rgb.b > rgb.r * 1.25f && rgb.b > rgb.g * 1.06f);
                rBuf[y * N + x] = isWater ? 0.16f : 0.88f;
            } else if (layer == 8) { // Europa ice
                rBuf[y * N + x] = mixf(0.32f, 0.72f, 1.0f - lum);
            } else if (layer == 2 || layer == 6 || layer == 9 || layer == 10 || layer == 11 || layer == 12) {
                rBuf[y * N + x] = 0.82f; // Smooth cloud/gas atmospheres
            } else {
                rBuf[y * N + x] = 0.93f; // Rocky/dusty crust
            }
        }
    }
    stbi_image_free(src);
    outBump = (layer == 0 || layer == 2 || layer == 6 || layer == 9 || layer == 10 || layer == 11 || layer == 12) ? 0.25f : 2.6f;
    return true;
}

} // namespace texgen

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

    static const char* kGlobeNames[15] = {
        "sun", "mercury", "venus", "earth", "moon",
        "mars", "jupiter", "io", "europa", "saturn",
        "titan", "uranus", "neptune", "pluto", "charon"
    };

    // --- 0..14: REAL NASA/ESA Photos (fallback to crisp procedural maps if missing!) ---
    for (uint32_t layer = 0; layer <= 14; ++layer) {
        size_t albOff = pack.mipByteOffsets[layer * M];
        size_t nrmOff = pack.mipByteOffsets[layer * M];
        float bumpStrength = 2.4f;

        bool loadedReal = tryLoadRealPlanetPhoto(kGlobeNames[layer], layer, N, pack.albedoData, albOff, hBuf, rBuf, bumpStrength);
        if (!loadedReal) {
            for (uint32_t y = 0; y < N; ++y) {
                float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(N);
                for (uint32_t x = 0; x < N; ++x) {
                    float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(N);
                    glm::vec3 d = sphereDir(u, v);
                    glm::vec3 rgb(0.5f);
                    float h = 0.5f, r = 0.85f;
                    if (layer == 0) {
                        float n = fbm3(d * 4.5f, 11u, 3);
                        rgb = mix3({ 0.96f, 0.34f, 0.05f }, { 1.0f, 0.95f, 0.58f }, smoothstep(0.22f, 0.78f, n));
                        h = n; bumpStrength = 0.3f;
                    } else if (layer == 1 || layer == 4 || layer == 14) {
                        float mare = fbm3(d * 3.0f, 19u + layer * 17u, 3);
                        float fine = fbm3(d * 14.0f, 23u + layer * 13u, 3);
                        rgb = mix3({ 0.24f, 0.24f, 0.26f }, { 0.62f, 0.62f, 0.64f }, smoothstep(0.35f, 0.68f, mare)) * (0.86f + 0.28f * fine);
                        if (layer == 14) rgb = mix3(rgb, { 0.36f, 0.18f, 0.14f }, smoothstep(0.56f, 0.82f, d.y) * 0.82f);
                        h = mare; r = 0.94f; bumpStrength = 2.8f;
                    } else if (layer == 3) {
                        float cont = fbm3(d * 3.0f, 59u, 4);
                        float land = smoothstep(0.48f, 0.52f, cont);
                        rgb = mix3({ 0.015f, 0.055f, 0.18f }, { 0.08f, 0.16f, 0.06f }, land);
                        rgb = mix3(rgb, { 0.88f, 0.92f, 0.96f }, smoothstep(0.76f, 0.90f, std::abs(d.y)));
                        h = mixf(0.45f, 0.55f, land); r = mixf(0.16f, 0.88f, land); bumpStrength = 1.8f;
                    } else if (layer == 5) {
                        float n = fbm3(d * 3.6f, 83u, 4);
                        rgb = mix3({ 0.68f, 0.34f, 0.17f }, { 0.34f, 0.18f, 0.12f }, smoothstep(0.42f, 0.72f, n));
                        rgb = mix3(rgb, { 0.92f, 0.91f, 0.90f }, smoothstep(0.84f, 0.95f, std::abs(d.y)));
                        h = n; r = 0.92f; bumpStrength = 2.4f;
                    } else if (layer == 6 || layer == 9) {
                        float shear = (fbm3({ d.x * 1.4f, d.y * 5.8f, d.z * 1.4f }, 101u + layer, 3) - 0.5f) * 0.22f;
                        float b1 = 0.5f + 0.5f * std::sin((d.y + shear * 0.25f) * (layer == 6 ? 20.0f : 24.0f));
                        rgb = (layer == 6) ? mix3({ 0.46f, 0.22f, 0.12f }, { 0.90f, 0.85f, 0.74f }, b1)
                                           : mix3({ 0.68f, 0.58f, 0.40f }, { 0.92f, 0.86f, 0.68f }, b1);
                        h = 0.5f; r = 0.80f; bumpStrength = 0.25f;
                    } else if (layer == 7) {
                        float n = fbm3(d * 4.5f, 113u, 3);
                        rgb = mix3({ 0.84f, 0.74f, 0.26f }, { 0.64f, 0.28f, 0.10f }, smoothstep(0.45f, 0.75f, n));
                        h = n; r = 0.88f; bumpStrength = 2.0f;
                    } else if (layer == 8) {
                        float n = fbm3(d * 5.0f, 137u, 3);
                        rgb = mix3({ 0.72f, 0.84f, 0.92f }, { 0.52f, 0.42f, 0.36f }, smoothstep(0.62f, 0.82f, n));
                        h = n; r = 0.36f; bumpStrength = 1.6f;
                    } else if (layer == 2 || layer == 10) {
                        float n = fbm3(d * 3.0f, 37u + layer * 11u, 3);
                        rgb = (layer == 2) ? mix3({ 0.68f, 0.48f, 0.22f }, { 0.95f, 0.82f, 0.50f }, n)
                                           : mix3({ 0.68f, 0.40f, 0.14f }, { 0.88f, 0.62f, 0.24f }, n);
                        h = 0.5f; r = 0.78f; bumpStrength = 0.2f;
                    } else if (layer == 11 || layer == 12) {
                        float n = fbm3(d * 3.0f, 173u + layer, 3);
                        rgb = (layer == 11) ? mix3({ 0.42f, 0.76f, 0.82f }, { 0.64f, 0.90f, 0.94f }, n)
                                            : mix3({ 0.12f, 0.26f, 0.76f }, { 0.24f, 0.46f, 0.92f }, n);
                        h = 0.5f; r = 0.75f; bumpStrength = 0.2f;
                    } else { // 13 Pluto
                        float n = fbm3(d * 4.0f, 197u, 3);
                        glm::vec3 hc = glm::normalize(glm::vec3(-0.35f, 0.04f, -0.93f));
                        glm::vec3 tang = glm::normalize(glm::cross({ 0, 1, 0 }, hc));
                        float hx = glm::dot(d - hc, tang), hy = d.y - hc.y - 0.18f * std::abs(hx);
                        float heart = smoothstep(0.46f, 0.20f, std::sqrt(hx * hx + hy * hy * 1.3f));
                        rgb = mix3({ 0.58f, 0.42f, 0.34f }, { 0.93f, 0.90f, 0.85f }, std::max(heart * 0.92f, n * 0.25f));
                        h = n; r = mixf(0.88f, 0.44f, heart); bumpStrength = 2.2f;
                    }
                    hBuf[y * N + x] = h; rBuf[y * N + x] = r;
                    writePixel(pack.albedoData, albOff, x, y, N, rgb, 1.0f);
                }
            }
        }
        bakeNormalsFromHeight(pack.normalData, nrmOff, hBuf, rBuf, N, bumpStrength, false);
        buildMipChain(pack.albedoData, pack.mipByteOffsets, layer, N, M, false);
        buildMipChain(pack.normalData, pack.mipByteOffsets, layer, N, M, true);
    }

    // --- 15..23: Seamless Tileable Surface Materials (packed nx, ny, height, roughness) ---
    for (uint32_t layer = 15; layer < L; ++layer) {
        size_t albOff = pack.mipByteOffsets[layer * M];
        size_t nrmOff = pack.mipByteOffsets[layer * M];
        float bumpStrength = 2.5f;

        for (uint32_t y = 0; y < N; ++y) {
            float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(N);
            for (uint32_t x = 0; x < N; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(N);
                glm::vec3 rgb(0.5f); float h = 0.5f, r = 0.85f;
                if (layer == 15) {
                    float base = tileFbm2(u, v, 4, 301u, 4), grit = tileFbm2(u, v, 16, 307u, 3), peb = tileNoise2(u, v, 96, 311u);
                    h = base * 0.48f + grit * 0.34f + peb * 0.18f;
                    rgb = mix3({ 0.23f, 0.24f, 0.26f }, { 0.54f, 0.55f, 0.57f }, h) * (0.86f + 0.24f * peb);
                    r = 0.94f; bumpStrength = 2.8f;
                } else if (layer == 16) {
                    float base = tileFbm2(u, v, 4, 331u, 4), streak = tileFbm2(u * 0.5f, v * 1.5f, 8, 337u, 3), gr = tileNoise2(u, v, 48, 347u);
                    h = base * 0.50f + streak * 0.26f + gr * 0.24f;
                    rgb = mix3({ 0.42f, 0.20f, 0.11f }, { 0.72f, 0.36f, 0.18f }, base * 0.65f + streak * 0.35f) * (0.86f + 0.24f * gr);
                    r = 0.92f; bumpStrength = 2.4f;
                } else if (layer == 17) {
                    float base = tileFbm2(u, v, 5, 353u, 4), cid = 0.0f;
                    float wu = u + (tileFbm2(u, v, 3, 355u, 2) - 0.5f) * 0.14f;
                    float wv = v + (tileFbm2(u, v, 3, 357u, 2) - 0.5f) * 0.14f;
                    float crack = 1.0f - smoothstep(0.01f, 0.075f, tileVoronoiEdge(wu, wv, 4, 361u, cid));
                    float frost = tileFbm2(u, v, 24, 359u, 3);
                    h = base * 0.50f + frost * 0.25f - crack * 0.22f;
                    rgb = mix3(mix3({ 0.72f, 0.83f, 0.92f }, { 0.91f, 0.95f, 0.99f }, base * 0.65f + frost * 0.35f),
                               { 0.50f, 0.44f, 0.43f }, crack * 0.35f * (0.4f + 0.6f * cid));
                    r = mixf(0.28f, 0.72f, crack); bumpStrength = 1.8f;
                } else if (layer == 18) {
                    float base = tileFbm2(u, v, 4, 367u, 4), rust = smoothstep(0.46f, 0.74f, tileFbm2(u, v, 8, 373u, 3));
                    h = base * 0.60f + tileNoise2(u, v, 48, 379u) * 0.40f;
                    rgb = mix3({ 0.74f, 0.62f, 0.20f }, { 0.58f, 0.30f, 0.12f }, rust) * (0.80f + 0.32f * h);
                    r = 0.88f; bumpStrength = 2.6f;
                } else if (layer == 19) {
                    float base = tileFbm2(u, v, 6, 383u, 4), silt = tileFbm2(u, v, 24, 387u, 3), gr = tileNoise2(u, v, 96, 389u);
                    h = base * 0.50f + silt * 0.35f + gr * 0.15f;
                    rgb = mix3({ 0.14f, 0.09f, 0.055f }, { 0.34f, 0.23f, 0.13f }, base * 0.6f + silt * 0.4f) * (0.88f + 0.22f * gr);
                    r = 0.88f; bumpStrength = 1.8f;
                } else if (layer == 20) {
                    float cid = 0.0f;
                    float wu = u + (tileFbm2(u, v, 2, 401u, 3) - 0.5f) * 0.22f;
                    float wv = v + (tileFbm2(u, v, 2, 403u, 3) - 0.5f) * 0.22f;
                    float trough = 1.0f - smoothstep(0.015f, 0.10f, tileVoronoiEdge(wu, wv, 2, 409u, cid));
                    float frost = tileFbm2(u, v, 10, 419u, 3);
                    h = 0.55f - trough * 0.09f + (frost - 0.5f) * 0.08f;
                    rgb = mix3(mix3({ 0.84f, 0.82f, 0.79f }, { 0.91f, 0.89f, 0.86f }, cid * 0.35f + frost * 0.65f),
                               { 0.76f, 0.69f, 0.66f }, trough * 0.32f);
                    r = mixf(0.50f, 0.74f, trough); bumpStrength = 0.85f;
                } else if (layer == 21) {
                    h = tileFbm2(u, v, 6, 431u, 4) * 0.66f + tileNoise2(u, v, 64, 433u) * 0.34f;
                    rgb = mix3({ 0.30f, 0.31f, 0.34f }, { 0.64f, 0.65f, 0.68f }, h);
                    r = 0.86f; bumpStrength = 2.6f;
                } else if (layer == 22) {
                    float base = tileFbm2(u, v, 6, 439u, 4), pits = smoothstep(0.28f, 0.55f, tileNoise2(u, v, 24, 443u));
                    h = base * 0.45f + pits * 0.35f + tileNoise2(u, v, 80, 449u) * 0.20f;
                    rgb = mix3({ 0.18f, 0.17f, 0.16f }, { 0.44f, 0.41f, 0.38f }, h);
                    r = 0.94f; bumpStrength = 3.0f;
                } else {
                    float pu = std::fmod(u * 4.0f, 1.0f), pv = std::fmod(v * 4.0f, 1.0f);
                    float seam = smoothstep(0.46f, 0.495f, std::max(std::abs(pu - 0.5f), std::abs(pv - 0.5f)));
                    float panelSeed = hash3(static_cast<int>(u * 4.0f), static_cast<int>(v * 4.0f), 0, 503u);
                    float brush = tileNoise2(u * 0.5f, v * 4.0f, 32, 509u);
                    float rivet = 1.0f - smoothstep(0.018f, 0.038f, glm::length(glm::vec2(std::abs(pu - 0.5f) - 0.40f, std::abs(pv - 0.5f) - 0.40f)));
                    h = 0.5f + brush * 0.08f - seam * 0.45f + rivet * 0.20f;
                    rgb = mix3({ 0.10f, 0.13f, 0.18f }, { 0.18f, 0.22f, 0.28f }, panelSeed * 0.5f + brush * 0.5f);
                    rgb = mix3(rgb, { 0.04f, 0.05f, 0.08f }, seam * 0.92f) + glm::vec3(0.16f, 0.20f, 0.26f) * rivet;
                    r = mixf(0.38f, 0.78f, seam); bumpStrength = 2.4f;
                }
                hBuf[y * N + x] = h; rBuf[y * N + x] = r;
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
