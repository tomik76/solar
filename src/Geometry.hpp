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
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

inline MeshData makeSphere(uint32_t stacks = 16, uint32_t slices = 26) {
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
            m.vertices.push_back({ n, n });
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

// Curved front visor strip spanning front of unit helmet (-Z)
inline MeshData makeVisorArc(uint32_t stacks = 4, uint32_t slices = 10) {
    MeshData m;
    float phiMin = glm::radians(68.0f);
    float phiMax = glm::radians(102.0f);
    float thMin = glm::radians(-140.0f);
    float thMax = glm::radians(-40.0f);
    for (uint32_t i = 0; i <= stacks; ++i) {
        float phi = glm::mix(phiMin, phiMax, static_cast<float>(i) / static_cast<float>(stacks));
        float sy = std::cos(phi);
        float sr = std::sin(phi);
        for (uint32_t j = 0; j <= slices; ++j) {
            float theta = glm::mix(thMin, thMax, static_cast<float>(j) / static_cast<float>(slices));
            glm::vec3 n(sr * std::cos(theta), sy, sr * std::sin(theta));
            m.vertices.push_back({ n * 1.06f, n });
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
        m.vertices.push_back({ c - u - v, n[f] });
        m.vertices.push_back({ c + u - v, n[f] });
        m.vertices.push_back({ c + u + v, n[f] });
        m.vertices.push_back({ c - u + v, n[f] });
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
        m.vertices.push_back({ a, fn });
        m.vertices.push_back({ b, fn });
        m.vertices.push_back({ c, fn });
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
    }
    return m;
}

inline MeshData makeCylinder(uint32_t slices = 12) {
    MeshData m;
    for (uint32_t i = 0; i <= slices; ++i) {
        float theta = (static_cast<float>(i) / static_cast<float>(slices)) * glm::two_pi<float>();
        float cx = std::cos(theta);
        float sz = std::sin(theta);
        glm::vec3 n(cx, 0.0f, sz);
        m.vertices.push_back({ glm::vec3(cx * 0.5f, -0.5f, sz * 0.5f), n });
        m.vertices.push_back({ glm::vec3(cx * 0.5f,  0.5f, sz * 0.5f), n });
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
    uint32_t topCenter = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back({ { 0.0f, 0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f } });
    for (uint32_t i = 0; i <= slices; ++i) {
        float theta = (static_cast<float>(i) / static_cast<float>(slices)) * glm::two_pi<float>();
        m.vertices.push_back({ { std::cos(theta) * 0.5f, 0.5f, std::sin(theta) * 0.5f }, { 0.0f, 1.0f, 0.0f } });
    }
    for (uint32_t i = 0; i < slices; ++i) {
        m.indices.push_back(topCenter);
        m.indices.push_back(topCenter + 1 + i + 1);
        m.indices.push_back(topCenter + 1 + i);
    }
    uint32_t botCenter = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back({ { 0.0f, -0.5f, 0.0f }, { 0.0f, -1.0f, 0.0f } });
    for (uint32_t i = 0; i <= slices; ++i) {
        float theta = (static_cast<float>(i) / static_cast<float>(slices)) * glm::two_pi<float>();
        m.vertices.push_back({ { std::cos(theta) * 0.5f, -0.5f, std::sin(theta) * 0.5f }, { 0.0f, -1.0f, 0.0f } });
    }
    for (uint32_t i = 0; i < slices; ++i) {
        m.indices.push_back(botCenter);
        m.indices.push_back(botCenter + 1 + i);
        m.indices.push_back(botCenter + 1 + i + 1);
    }
    return m;
}

inline MeshData makeFlatRing(float innerR, float outerR, uint32_t segs = 72) {
    MeshData m;
    for (uint32_t i = 0; i <= segs; ++i) {
        float theta = (static_cast<float>(i) / static_cast<float>(segs)) * glm::two_pi<float>();
        float cx = std::cos(theta);
        float sz = std::sin(theta);
        m.vertices.push_back({ { cx * innerR, 0.0f, sz * innerR }, { 0.0f, 1.0f, 0.0f } });
        m.vertices.push_back({ { cx * outerR, 0.0f, sz * outerR }, { 0.0f, 1.0f, 0.0f } });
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

// Flat XZ disc quad for radial contact shadows (inObjPos.xz in [-1, 1])
inline MeshData makeShadowQuad() {
    MeshData m;
    m.vertices.push_back({ { -1.0f, 0.0f, -1.0f }, { 0.0f, 1.0f, 0.0f } });
    m.vertices.push_back({ {  1.0f, 0.0f, -1.0f }, { 0.0f, 1.0f, 0.0f } });
    m.vertices.push_back({ {  1.0f, 0.0f,  1.0f }, { 0.0f, 1.0f, 0.0f } });
    m.vertices.push_back({ { -1.0f, 0.0f,  1.0f }, { 0.0f, 1.0f, 0.0f } });
    m.indices = { 0, 1, 2, 0, 2, 3 };
    return m;
}

// Organic displaced rocky boulder / spire (flat faceted normals)
inline MeshData makeBoulder(uint32_t seed, float stretchY = 0.85f, float cragginess = 0.32f) {
    MeshData base = makeSphere(5, 8);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> phaseD(0.0f, glm::two_pi<float>());
    float p1 = phaseD(rng), p2 = phaseD(rng), p3 = phaseD(rng);

    MeshData m;
    auto displace = [&](const glm::vec3& v) {
        float wave = std::sin(v.x * 3.1f + p1) * std::cos(v.z * 2.7f + p2)
                   + 0.55f * std::sin(v.y * 4.3f + v.x * 2.1f + p3);
        float s = 1.0f + wave * cragginess;
        glm::vec3 d = v * s;
        d.y *= stretchY;
        if (d.y < -0.35f) d.y = -0.35f; // Flat planted bottom
        return d;
    };

    for (size_t i = 0; i + 2 < base.indices.size(); i += 3) {
        glm::vec3 a = displace(base.vertices[base.indices[i]].pos);
        glm::vec3 b = displace(base.vertices[base.indices[i + 1]].pos);
        glm::vec3 c = displace(base.vertices[base.indices[i + 2]].pos);
        glm::vec3 cr = glm::cross(b - a, c - a);
        float len = glm::length(cr);
        if (len < 1e-5f) continue;
        glm::vec3 fn = cr / len;
        uint32_t idx = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ a, fn });
        m.vertices.push_back({ b, fn });
        m.vertices.push_back({ c, fn });
        m.indices.push_back(idx + 0);
        m.indices.push_back(idx + 1);
        m.indices.push_back(idx + 2);
    }
    return m;
}

// Continuous heightmap mesh built from a single-source-of-truth height & normal callback
inline MeshData makeHeightmapMesh(
    float halfSize, uint32_t segs,
    const std::function<float(float, float)>& heightFn,
    const std::function<glm::vec3(float, float)>& normalFn)
{
    MeshData m;
    m.vertices.reserve(static_cast<size_t>(segs + 1) * static_cast<size_t>(segs + 1));
    m.indices.reserve(static_cast<size_t>(segs) * static_cast<size_t>(segs) * 6);

    float step = (halfSize * 2.0f) / static_cast<float>(segs);
    for (uint32_t iz = 0; iz <= segs; ++iz) {
        float z = -halfSize + static_cast<float>(iz) * step;
        for (uint32_t ix = 0; ix <= segs; ++ix) {
            float x = -halfSize + static_cast<float>(ix) * step;
            float y = heightFn(x, z);
            glm::vec3 n = normalFn(x, z);
            m.vertices.push_back({ { x, y, z }, n });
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
        [](float, float) { return glm::vec3(0.0f, 1.0f, 0.0f); });
}

inline MeshData makeAsteroidBelt(float innerR, float outerR, uint32_t count = 260, uint32_t seed = 42) {
    MeshData m;
    MeshData baseRock = makeSphere(3, 5);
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
            m.vertices.push_back({ center + v.pos * scale, v.normal });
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
        m.vertices.push_back({ center - r - u, -dir });
        m.vertices.push_back({ center + r - u, -dir });
        m.vertices.push_back({ center + r + u, -dir });
        m.vertices.push_back({ center - r + u, -dir });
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
        m.vertices.push_back({ { std::cos(t0), 0.0f, std::sin(t0) }, { 0.0f, 1.0f, 0.0f } });
        m.vertices.push_back({ { std::cos(t1), 0.0f, std::sin(t1) }, { 0.0f, 1.0f, 0.0f } });
        m.indices.push_back(static_cast<uint32_t>(m.indices.size()));
        m.indices.push_back(static_cast<uint32_t>(m.indices.size()));
    }
    return m;
}

inline MeshData makeUnitLine() {
    MeshData m;
    m.vertices.push_back({ { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } });
    m.vertices.push_back({ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } });
    m.indices.push_back(0);
    m.indices.push_back(1);
    return m;
}

} // namespace solar
