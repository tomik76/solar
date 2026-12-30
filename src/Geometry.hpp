#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <cstdint>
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

inline MeshData makeSphere(uint32_t stacks = 12, uint32_t slices = 18) {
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

// Unit cylinder centered on origin, axis Y, height 1 ([-0.5, 0.5]), radius 0.5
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
    // Top cap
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
    // Bottom cap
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

// Double-sided flat ring in XZ plane
inline MeshData makeFlatRing(float innerR, float outerR, uint32_t segs = 64) {
    MeshData m;
    // Top face
    uint32_t topBase = 0;
    for (uint32_t i = 0; i <= segs; ++i) {
        float theta = (static_cast<float>(i) / static_cast<float>(segs)) * glm::two_pi<float>();
        float cx = std::cos(theta);
        float sz = std::sin(theta);
        m.vertices.push_back({ { cx * innerR, 0.0f, sz * innerR }, { 0.0f, 1.0f, 0.0f } });
        m.vertices.push_back({ { cx * outerR, 0.0f, sz * outerR }, { 0.0f, 1.0f, 0.0f } });
    }
    for (uint32_t i = 0; i < segs; ++i) {
        uint32_t a = topBase + i * 2;
        m.indices.push_back(a);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 3);
    }
    // Bottom face
    uint32_t botBase = static_cast<uint32_t>(m.vertices.size());
    for (uint32_t i = 0; i <= segs; ++i) {
        float theta = (static_cast<float>(i) / static_cast<float>(segs)) * glm::two_pi<float>();
        float cx = std::cos(theta);
        float sz = std::sin(theta);
        m.vertices.push_back({ { cx * innerR, 0.0f, sz * innerR }, { 0.0f, -1.0f, 0.0f } });
        m.vertices.push_back({ { cx * outerR, 0.0f, sz * outerR }, { 0.0f, -1.0f, 0.0f } });
    }
    for (uint32_t i = 0; i < segs; ++i) {
        uint32_t a = botBase + i * 2;
        m.indices.push_back(a);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 2);
        m.indices.push_back(a + 1);
        m.indices.push_back(a + 3);
        m.indices.push_back(a + 2);
    }
    return m;
}

// Low-poly rock (craggy icosa-like octahedron)
inline MeshData makeRock(uint32_t seed = 1) {
    MeshData m = makeSphere(4, 6);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> dist(0.72f, 1.18f);
    for (auto& v : m.vertices) {
        float s = dist(rng);
        v.pos *= s;
        v.pos.y *= 0.8f;
    }
    // Flat-shade triangles by recomputing normals? Keep vertex-indexed smooth-lowpoly for compactness
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        glm::vec3& a = m.vertices[m.indices[i]].pos;
        glm::vec3& b = m.vertices[m.indices[i + 1]].pos;
        glm::vec3& c = m.vertices[m.indices[i + 2]].pos;
        glm::vec3 fn = glm::normalize(glm::cross(b - a, c - a));
        m.vertices[m.indices[i]].normal = fn;
        m.vertices[m.indices[i + 1]].normal = fn;
        m.vertices[m.indices[i + 2]].normal = fn;
    }
    return m;
}

// Seeded low-poly asteroid belt merged into one vertex/index buffer
inline MeshData makeAsteroidBelt(float innerR, float outerR, uint32_t count = 220, uint32_t seed = 42) {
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

// Line list unit circle in XZ plane (radius 1)
inline MeshData makeCircleLine(uint32_t segs = 96) {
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

// Line list tactical ground grid centered on origin, size S x S
inline MeshData makeGridLines(float halfSize = 20.0f, int divisions = 20) {
    MeshData m;
    float step = (halfSize * 2.0f) / static_cast<float>(divisions);
    for (int i = 0; i <= divisions; ++i) {
        float p = -halfSize + step * static_cast<float>(i);
        uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({ { p, 0.02f, -halfSize }, { 0.0f, 1.0f, 0.0f } });
        m.vertices.push_back({ { p, 0.02f,  halfSize }, { 0.0f, 1.0f, 0.0f } });
        m.vertices.push_back({ { -halfSize, 0.02f, p }, { 0.0f, 1.0f, 0.0f } });
        m.vertices.push_back({ {  halfSize, 0.02f, p }, { 0.0f, 1.0f, 0.0f } });
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 3);
    }
    return m;
}

// Unit line segment from (0,0,0) to (1,0,0)
inline MeshData makeUnitLine() {
    MeshData m;
    m.vertices.push_back({ { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } });
    m.vertices.push_back({ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } });
    m.indices.push_back(0);
    m.indices.push_back(1);
    return m;
}

} // namespace solar
