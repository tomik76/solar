#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

namespace solar {

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

inline MeshData makeSphere(uint32_t stacks = 32, uint32_t slices = 56) {
    MeshData m;
    for (uint32_t i = 0; i <= stacks; ++i) {
        float v = static_cast<float>(i) / static_cast<float>(stacks);
        float phi = v * glm::pi<float>();
        float sy = std::cos(phi);
        float sr = std::sin(phi);
        for (uint32_t j = 0; j <= slices; ++j) {
            float u = static_cast<float>(j) / static_cast<float>(slices);
            float theta = u * glm::two_pi<float>();
            glm::vec3 n(sr * std::cos(theta), sy, sr * std::sin(theta));
            m.vertices.push_back({ n, n, { u, v } });
        }
    }
    uint32_t stride = slices + 1;
    for (uint32_t i = 0; i < stacks; ++i) {
        for (uint32_t j = 0; j < slices; ++j) {
            uint32_t a = i * stride + j;
            uint32_t b = a + stride;
            m.indices.push_back(a);
            m.indices.push_back(a + 1);
            m.indices.push_back(b);
            m.indices.push_back(a + 1);
            m.indices.push_back(b + 1);
            m.indices.push_back(b);
        }
    }
    return m;
}

inline MeshData makeVisorArc(uint32_t stacks = 4, uint32_t slices = 12) {
    MeshData m;
    float phiMin = glm::radians(68.0f);
    float phiMax = glm::radians(102.0f);
    float thMin = glm::radians(-140.0f);
    float thMax = glm::radians(-40.0f);
    for (uint32_t i = 0; i <= stacks; ++i) {
        float v = static_cast<float>(i) / static_cast<float>(stacks);
        float phi = glm::mix(phiMin, phiMax, v);
        float sy = std::cos(phi);
        float sr = std::sin(phi);
        for (uint32_t j = 0; j <= slices; ++j) {
            float u = static_cast<float>(j) / static_cast<float>(slices);
            float theta = glm::mix(thMin, thMax, u);
            glm::vec3 n(sr * std::cos(theta), sy, sr * std::sin(theta));
            m.vertices.push_back({ n * 1.06f, n, { u, v } });
        }
    }
    uint32_t stride = slices + 1;
    for (uint32_t i = 0; i < stacks; ++i) {
        for (uint32_t j = 0; j < slices; ++j) {
            uint32_t a = i * stride + j;
            uint32_t b = a + stride;
            m.indices.push_back(a);
            m.indices.push_back(a + 1);
            m.indices.push_back(b);
            m.indices.push_back(a + 1);
            m.indices.push_back(b + 1);
            m.indices.push_back(b);
        }
    }
    return m;
}

inline MeshData makeCube() {
    MeshData m;
    const glm::vec3 n[6] = {
        { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 },
        { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }
    };
    const glm::vec3 t[6] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, -1 },
        { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 }
    };
    const glm::vec3 b[6] = {
        { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 },
        { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 }
    };
    for (int f = 0; f < 6; ++f) {
        uint32_t base = static_cast<uint32_t>(m.vertices.size());
        glm::vec3 c = n[f] * 0.5f;
        glm::vec3 u = t[f] * 0.5f;
        glm::vec3 v = b[f] * 0.5f;
        m.vertices.push_back({ c - u - v, n[f], { 0.0f, 0.0f } });
        m.vertices.push_back({ c + u - v, n[f], { 1.0f, 0.0f } });
        m.vertices.push_back({ c + u + v, n[f], { 1.0f, 1.0f } });
        m.vertices.push_back({ c - u + v, n[f], { 0.0f, 1.0f } });
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 3);
    }
    return m;
}

inline MeshData makeOctahedron() {
    MeshData m;
    const glm::vec3 v[6] = {
        {  0.0f,  1.0f,  0.0f },
        {  0.0f, -1.0f,  0.0f },
        {  0.72f, 0.0f,  0.0f },
        { -0.72f, 0.0f,  0.0f },
        {  0.0f,  0.0f,  0.72f },
        {  0.0f,  0.0f, -0.72f }
    };
    const uint32_t tris[8][3] = {
        { 0, 4, 2 }, { 0, 2, 5 }, { 0, 5, 3 }, { 0, 3, 4 },
        { 1, 2, 4 }, { 1, 5, 2 }, { 1, 3, 5 }, { 1, 4, 3 }
    };
    for (int i = 0; i < 8; ++i) {
        glm::vec3 a = v[tris[i][0]];
        glm::vec3 b = v[tris[i][1]];
        glm::vec3 c = v[tris[i][2]];
        glm::vec3 fn = glm::normalize(glm::cross(b - a, c - a));
        uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ a, fn, { 0.5f, 1.0f } });
        m.vertices.push_back({ b, fn, { 0.0f, 0.0f } });
        m.vertices.push_back({ c, fn, { 1.0f, 0.0f } });
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
    }
    return m;
}

// Tapered cylinder / cone frustum (used for geyser plume cone, drill augers, nozzles, dishes)
inline MeshData makeFrustum(float botR = 0.5f, float topR = 0.5f, uint32_t slices = 18) {
    MeshData m;
    float dy = 1.0f;
    float dr = botR - topR;
    for (uint32_t i = 0; i <= slices; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(slices);
        float theta = u * glm::two_pi<float>();
        float cx = std::cos(theta);
        float sz = std::sin(theta);
        glm::vec3 n = glm::normalize(glm::vec3(cx * dy, dr, sz * dy));
        m.vertices.push_back({ glm::vec3(cx * botR, -0.5f, sz * botR), n, { u, 0.0f } });
        m.vertices.push_back({ glm::vec3(cx * topR,  0.5f, sz * topR), n, { u, 1.0f } });
    }
    for (uint32_t i = 0; i < slices; ++i) {
        uint32_t a = i * 2;
        m.indices.push_back(a);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 3);
    }
    if (topR > 1e-4f) {
        uint32_t topCenter = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ { 0.0f, 0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.5f, 0.5f } });
        for (uint32_t i = 0; i <= slices; ++i) {
            float theta = (static_cast<float>(i) / static_cast<float>(slices)) * glm::two_pi<float>();
            float cx = std::cos(theta) * topR;
            float sz = std::sin(theta) * topR;
            m.vertices.push_back({ { cx, 0.5f, sz }, { 0.0f, 1.0f, 0.0f }, { cx + 0.5f, sz + 0.5f } });
        }
        for (uint32_t i = 0; i < slices; ++i) {
            m.indices.push_back(topCenter);
            m.indices.push_back(topCenter + 1 + i + 1);
            m.indices.push_back(topCenter + 1 + i);
        }
    }
    if (botR > 1e-4f) {
        uint32_t botCenter = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ { 0.0f, -0.5f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.5f, 0.5f } });
        for (uint32_t i = 0; i <= slices; ++i) {
            float theta = (static_cast<float>(i) / static_cast<float>(slices)) * glm::two_pi<float>();
            float cx = std::cos(theta) * botR;
            float sz = std::sin(theta) * botR;
            m.vertices.push_back({ { cx, -0.5f, sz }, { 0.0f, -1.0f, 0.0f }, { cx + 0.5f, sz + 0.5f } });
        }
        for (uint32_t i = 0; i < slices; ++i) {
            m.indices.push_back(botCenter);
            m.indices.push_back(botCenter + 1 + i);
            m.indices.push_back(botCenter + 1 + i + 1);
        }
    }
    return m;
}

inline MeshData makeCylinder(uint32_t slices = 16) {
    return makeFrustum(0.5f, 0.5f, slices);
}

inline MeshData makeFlatRing(float innerR, float outerR, uint32_t segs = 96) {
    MeshData m;
    for (uint32_t i = 0; i <= segs; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(segs);
        float theta = u * glm::two_pi<float>();
        float cx = std::cos(theta);
        float sz = std::sin(theta);
        m.vertices.push_back({ { cx * innerR, 0.0f, sz * innerR }, { 0.0f, 1.0f, 0.0f }, { u, 0.0f } });
        m.vertices.push_back({ { cx * outerR, 0.0f, sz * outerR }, { 0.0f, 1.0f, 0.0f }, { u, 1.0f } });
    }
    for (uint32_t i = 0; i < segs; ++i) {
        uint32_t a = i * 2;
        m.indices.push_back(a);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 3);
    }
    return m;
}

// Rugged volcanic basalt lava-tube cave vault arch
inline MeshData makeTunnelArch(float innerR = 4.2f, float outerR = 6.8f, float length = 4.6f, uint32_t segs = 20) {
    MeshData m;
    auto pushQuad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc, glm::vec2 ud) {
        glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ a, n, ua });
        m.vertices.push_back({ b, n, ub });
        m.vertices.push_back({ c, n, uc });
        m.vertices.push_back({ d, n, ud });
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 3);
    };

    float hz = length * 0.5f;
    for (uint32_t i = 0; i < segs; ++i) {
        float t0 = static_cast<float>(i) / static_cast<float>(segs);
        float t1 = static_cast<float>(i + 1) / static_cast<float>(segs);
        float a0 = -0.18f + t0 * (glm::pi<float>() + 0.36f);
        float a1 = -0.18f + t1 * (glm::pi<float>() + 0.36f);

        float crI0 = 1.0f + 0.08f * std::sin(a0 * 7.0f);
        float crI1 = 1.0f + 0.08f * std::sin(a1 * 7.0f);
        float crO0 = 1.0f + 0.16f * std::sin(a0 * 5.0f + 1.1f);
        float crO1 = 1.0f + 0.16f * std::sin(a1 * 5.0f + 1.1f);

        glm::vec3 i0f(std::cos(a0) * innerR * crI0, std::sin(a0) * innerR * crI0, hz);
        glm::vec3 i1f(std::cos(a1) * innerR * crI1, std::sin(a1) * innerR * crI1, hz);
        glm::vec3 i0b(i0f.x, i0f.y, -hz);
        glm::vec3 i1b(i1f.x, i1f.y, -hz);

        glm::vec3 o0f(std::cos(a0) * outerR * crO0, std::sin(a0) * outerR * crO0, hz);
        glm::vec3 o1f(std::cos(a1) * outerR * crO1, std::sin(a1) * outerR * crO1, hz);
        glm::vec3 o0b(o0f.x, o0f.y, -hz);
        glm::vec3 o1b(o1f.x, o1f.y, -hz);

        pushQuad(i0b, i1b, i1f, i0f, { t0, 0 }, { t1, 0 }, { t1, 1 }, { t0, 1 });
        pushQuad(o0f, o1f, o1b, o0b, { t0, 0 }, { t1, 0 }, { t1, 1 }, { t0, 1 });
        pushQuad(i0f, i1f, o1f, o0f, { t0, 0 }, { t1, 0 }, { t1, 1 }, { t0, 1 });
        pushQuad(o0b, o1b, i1b, i0b, { t0, 0 }, { t1, 0 }, { t1, 1 }, { t0, 1 });
    }
    return m;
}

inline MeshData makeShadowQuad() {
    MeshData m;
    m.vertices.push_back({ { -1.0f, 0.0f, -1.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f } });
    m.vertices.push_back({ {  1.0f, 0.0f, -1.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f } });
    m.vertices.push_back({ {  1.0f, 0.0f,  1.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f } });
    m.vertices.push_back({ { -1.0f, 0.0f,  1.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f } });
    m.indices = { 0, 1, 2, 0, 2, 3 };
    return m;
}

// High-detail natural multi-octave geological rock formation (no coarse 20-tri origami!)
inline MeshData makeBoulder(uint32_t seed, float stretchY = 0.85f, float cragginess = 0.34f) {
    MeshData base = makeSphere(11, 16);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> phaseD(0.0f, glm::two_pi<float>());
    float p1 = phaseD(rng), p2 = phaseD(rng), p3 = phaseD(rng), p4 = phaseD(rng);

    MeshData m;
    auto displace = [&](const glm::vec3& v) {
        float w1 = std::sin(v.x * 2.6f + p1) * std::cos(v.z * 2.4f + p2);
        float w2 = 0.50f * std::sin(v.y * 4.8f + v.x * 3.1f + p3);
        float w3 = 0.24f * std::cos(v.z * 7.5f - v.y * 6.2f + p4);
        float strata = 0.08f * std::sin(v.y * 12.0f + p1);
        float s = 1.0f + (w1 + w2 + w3) * cragginess + strata;
        glm::vec3 d = v * s;
        d.y *= stretchY;
        if (d.y < -0.35f) d.y = -0.35f;
        return d;
    };

    // Smooth vertex normals computed by accumulating adjacent face normals (crisp yet natural rock!)
    std::vector<glm::vec3> pos(base.vertices.size());
    std::vector<glm::vec3> accN(base.vertices.size(), glm::vec3(0.0f));
    for (size_t i = 0; i < base.vertices.size(); ++i) {
        pos[i] = displace(base.vertices[i].pos);
    }
    for (size_t i = 0; i + 2 < base.indices.size(); i += 3) {
        uint32_t i0 = base.indices[i];
        uint32_t i1 = base.indices[i + 1];
        uint32_t i2 = base.indices[i + 2];
        glm::vec3 cr = glm::cross(pos[i1] - pos[i0], pos[i2] - pos[i0]);
        accN[i0] += cr;
        accN[i1] += cr;
        accN[i2] += cr;
    }
    m.vertices.reserve(base.vertices.size());
    for (size_t i = 0; i < base.vertices.size(); ++i) {
        float l = glm::length(accN[i]);
        glm::vec3 n = (l > 1e-6f) ? (accN[i] / l) : base.vertices[i].normal;
        m.vertices.push_back({ pos[i], n, base.vertices[i].uv });
    }
    m.indices = std::move(base.indices);
    return m;
}

// Non-linearly focused heightmap grid: ultra-dense (~0.65m) in playable canyons & dunes, stretching to 155m horizon!
inline MeshData makeHeightmapMesh(
    float halfSize, uint32_t segs,
    const std::function<float(float, float)>& heightFn,
    const std::function<glm::vec3(float, float)>& normalFn,
    bool radialConcentrate = true)
{
    MeshData m;
    m.vertices.reserve(static_cast<size_t>(segs + 1) * static_cast<size_t>(segs + 1));
    m.indices.reserve(static_cast<size_t>(segs) * static_cast<size_t>(segs) * 6);

    auto warpCoord = [halfSize, radialConcentrate](float t) {
        if (!radialConcentrate) return t * halfSize;
        float s = (t < 0.0f) ? -1.0f : 1.0f;
        float a = std::abs(t);
        return s * halfSize * (0.48f * a + 0.52f * a * a * a);
    };

    for (uint32_t iz = 0; iz <= segs; ++iz) {
        float tz = (static_cast<float>(iz) / static_cast<float>(segs)) * 2.0f - 1.0f;
        float z = warpCoord(tz);
        for (uint32_t ix = 0; ix <= segs; ++ix) {
            float tx = (static_cast<float>(ix) / static_cast<float>(segs)) * 2.0f - 1.0f;
            float x = warpCoord(tx);
            float y = heightFn(x, z);
            glm::vec3 n = normalFn(x, z);
            m.vertices.push_back({ { x, y, z }, n, { x * 0.10f, z * 0.10f } });
        }
    }
    uint32_t stride = segs + 1;
    for (uint32_t iz = 0; iz < segs; ++iz) {
        for (uint32_t ix = 0; ix < segs; ++ix) {
            uint32_t a = iz * stride + ix;
            uint32_t b = a + stride;
            m.indices.push_back(a);
            m.indices.push_back(b);
            m.indices.push_back(a + 1);
            m.indices.push_back(a + 1);
            m.indices.push_back(b);
            m.indices.push_back(b + 1);
        }
    }
    return m;
}

inline MeshData makeFlatGridPlane(float halfSize, float yLevel, uint32_t segs = 32) {
    return makeHeightmapMesh(
        halfSize, segs,
        [yLevel](float, float) { return yLevel; },
        [](float, float) { return glm::vec3(0.0f, 1.0f, 0.0f); },
        false);
}

inline MeshData makeAsteroidBelt(float innerR, float outerR, uint32_t count = 260, uint32_t seed = 42) {
    MeshData m;
    MeshData baseRock = makeSphere(4, 6);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> angleD(0.0f, glm::two_pi<float>());
    std::uniform_real_distribution<float> radD(innerR, outerR);
    std::uniform_real_distribution<float> yD(-0.55f, 0.55f);
    std::uniform_real_distribution<float> sD(0.08f, 0.24f);
    std::uniform_real_distribution<float> stretchD(0.7f, 1.4f);

    for (uint32_t i = 0; i < count; ++i) {
        float a = angleD(rng);
        float r = radD(rng);
        glm::vec3 center(std::cos(a) * r, yD(rng), std::sin(a) * r);
        float baseS = sD(rng);
        glm::vec3 scale(baseS * stretchD(rng), baseS * stretchD(rng) * 0.7f, baseS * stretchD(rng));
        uint32_t baseIdx = static_cast<uint32_t>(m.vertices.size());
        for (const auto& v : baseRock.vertices) {
            m.vertices.push_back({ center + v.pos * scale, v.normal, v.uv });
        }
        for (uint32_t idx : baseRock.indices) {
            m.indices.push_back(baseIdx + idx);
        }
    }
    return m;
}

inline MeshData makeStarfield(float radius, uint32_t count, float minSize, float maxSize, uint32_t seed) {
    MeshData m;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uD(-1.0f, 1.0f);
    std::uniform_real_distribution<float> thD(0.0f, glm::two_pi<float>());
    std::uniform_real_distribution<float> sD(minSize, maxSize);

    for (uint32_t i = 0; i < count; ++i) {
        float z = uD(rng);
        float th = thD(rng);
        float xy = std::sqrt(std::max(0.0f, 1.0f - z * z));
        glm::vec3 dir(xy * std::cos(th), z, xy * std::sin(th));
        glm::vec3 center = dir * radius;
        glm::vec3 up = (std::abs(dir.y) > 0.92f) ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        glm::vec3 r = glm::normalize(glm::cross(up, dir)) * sD(rng);
        glm::vec3 u = glm::normalize(glm::cross(dir, r)) * glm::length(r);
        uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ center - r - u, -dir, { 0, 0 } });
        m.vertices.push_back({ center + r - u, -dir, { 1, 0 } });
        m.vertices.push_back({ center + r + u, -dir, { 1, 1 } });
        m.vertices.push_back({ center - r + u, -dir, { 0, 1 } });
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 3);
    }
    return m;
}

inline MeshData makeCircleLine(uint32_t segs = 112) {
    MeshData m;
    for (uint32_t i = 0; i < segs; ++i) {
        float t0 = (static_cast<float>(i) / static_cast<float>(segs)) * glm::two_pi<float>();
        float t1 = (static_cast<float>(i + 1) / static_cast<float>(segs)) * glm::two_pi<float>();
        m.vertices.push_back({ { std::cos(t0), 0.0f, std::sin(t0) }, { 0.0f, 1.0f, 0.0f }, { 0, 0 } });
        m.vertices.push_back({ { std::cos(t1), 0.0f, std::sin(t1) }, { 0.0f, 1.0f, 0.0f }, { 1, 0 } });
        m.indices.push_back(static_cast<uint32_t>(m.indices.size()));
        m.indices.push_back(static_cast<uint32_t>(m.indices.size()));
    }
    return m;
}

inline MeshData makeUnitLine() {
    MeshData m;
    m.vertices.push_back({ { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0, 0 } });
    m.vertices.push_back({ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 1, 0 } });
    m.indices.push_back(0);
    m.indices.push_back(1);
    return m;
}

} // namespace solar
