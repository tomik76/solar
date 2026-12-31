#include "GameState.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace solar {

namespace {

float hash21(float x, float z, float seed) {
    float p = std::sin(x * 127.1f + z * 311.7f + seed * 74.7f) * 43758.5453123f;
    return p - std::floor(p);
}

float smoothNoise2(float x, float z, float seed) {
    float ix = std::floor(x);
    float iz = std::floor(z);
    float fx = x - ix;
    float fz = z - iz;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);

    float a = hash21(ix, iz, seed);
    float b = hash21(ix + 1.0f, iz, seed);
    float c = hash21(ix, iz + 1.0f, seed);
    float d = hash21(ix + 1.0f, iz + 1.0f, seed);
    return (a + (b - a) * fx) + ((c - a) + (a - b - c + d) * fx) * fz;
}

float fbm2(float x, float z, float seed) {
    float v = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int i = 0; i < 4; ++i) {
        v += amp * (smoothNoise2(x * freq, z * freq, seed + static_cast<float>(i) * 13.7f) - 0.5f);
        freq *= 2.04f;
        amp *= 0.5f;
    }
    return v;
}

float craterProfile(float d, float r, float depth) {
    if (d >= r * 1.45f) return 0.0f;
    float u = d / r;
    if (u < 0.78f) {
        float t = u / 0.78f;
        return -depth * (1.0f - t * t);
    }
    float t = (u - 0.78f) / 0.67f;
    float rim = std::sin(t * glm::pi<float>());
    return depth * 0.34f * rim * rim;
}

float smoothstepf(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / std::max(e1 - e0, 1e-6f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float wrapAngle(float a) {
    while (a > glm::pi<float>()) a -= glm::two_pi<float>();
    while (a < -glm::pi<float>()) a += glm::two_pi<float>();
    return a;
}

} // namespace

bool intersectRaySphere(const Ray& ray, const glm::vec3& center, float radius, float& outT) {
    glm::vec3 oc = ray.origin - center;
    float b = glm::dot(oc, ray.dir);
    float c = glm::dot(oc, oc) - radius * radius;
    float h = b * b - c;
    if (h < 0.0f) return false;
    h = std::sqrt(h);
    float t = -b - h;
    if (t < 0.0f) t = -b + h;
    if (t < 0.0f) return false;
    outT = t;
    return true;
}

bool intersectRayAABB(const Ray& ray, const glm::vec3& bmin, const glm::vec3& bmax, float& outT) {
    float tmin = 0.0f;
    float tmax = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.dir[i]) < 1e-6f) {
            if (ray.origin[i] < bmin[i] || ray.origin[i] > bmax[i]) return false;
        } else {
            float invD = 1.0f / ray.dir[i];
            float t0 = (bmin[i] - ray.origin[i]) * invD;
            float t1 = (bmax[i] - ray.origin[i]) * invD;
            if (t0 > t1) std::swap(t0, t1);
            tmin = std::max(tmin, t0);
            tmax = std::min(tmax, t1);
            if (tmin > tmax) return false;
        }
    }
    outT = tmin;
    return true;
}

bool intersectRayPlaneY(const Ray& ray, float planeY, glm::vec3& outHit) {
    if (std::abs(ray.dir.y) < 1e-5f) return false;
    float t = (planeY - ray.origin.y) / ray.dir.y;
    if (t < 0.0f) return false;
    outHit = ray.origin + ray.dir * t;
    return true;
}

GameState::GameState() {
    initSolarSystem();
}

void GameState::initSolarSystem() {
    bodies.clear();
    bodies.reserve(15);

    auto makeB = [](const char* name, const char* biome, const char* note,
                    int parent, float orbR, float orbSpd, float orbAng, float incl, float au, float rad,
                    glm::vec3 col, glm::vec3 terr, glm::vec3 sky, glm::vec3 hor, glm::vec3 atmo,
                    glm::vec3 ldir, int globeTex, int terrTex, bool gas, bool venusAero, bool land,
                    bool hasRing, float rIn, float rOut, glm::vec3 rCol,
                    int sci, int min, int opCost, BodyState st = BodyState::Unexplored) {
        CelestialBody b;
        b.name = name;
        b.biome = biome;
        b.note = note;
        b.parentIndex = parent;
        b.orbitRadius = orbR;
        b.orbitSpeed = orbSpd;
        b.orbitAngle = orbAng;
        b.orbitInclination = incl;
        b.auDistance = au;
        b.radius = rad;
        b.color = col;
        b.terrainColor = terr;
        b.skyColor = sky;
        b.horizonColor = hor;
        b.atmoColor = atmo;
        b.lightDir = ldir;
        b.globeTexLayer = globeTex;
        b.terrainTexLayer = terrTex;
        b.hasRing = hasRing;
        b.ringInner = rIn;
        b.ringOuter = rOut;
        b.ringColor = rCol;
        b.isSun = (globeTex == 0);
        b.isGasGiant = gas;
        b.isVenusAerostat = venusAero;
        b.landable = land;
        b.state = st;
        b.scanRewardSci = sci;
        b.scanRewardMin = min;
        b.outpostCostMin = opCost;
        return b;
    };

    // 0: Sol
    bodies.push_back(makeB(
        "Sol", "G2V Yellow Dwarf", "System gravitational & thermal center.",
        -1, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f, 2.25f,
        { 1.0f, 0.80f, 0.25f }, { 0.8f, 0.6f, 0.2f }, { 0.02f, 0.02f, 0.03f }, { 0.08f, 0.05f, 0.02f }, { 1.0f, 0.66f, 0.22f },
        { 0.0f, 1.0f, 0.0f }, 0, 22, false, false, false, false, 0, 0, {}, 0, 0, 0, BodyState::Scanned));

    // 1: Mercury (0.39 AU)
    bodies.push_back(makeB(
        "Mercury", "Discovery Rupes Lobate Scarp", "Giant 2 km-scale thrust-fault cliff under a blistering 6.6x solar glare.",
        -1, 4.6f, 0.34f, 0.4f, 0.04f, 0.39f, 0.34f,
        { 0.66f, 0.63f, 0.59f }, { 0.46f, 0.43f, 0.40f }, { 0.005f, 0.005f, 0.01f }, { 0.06f, 0.05f, 0.05f }, { 0.72f, 0.68f, 0.62f },
        { 0.86f, 0.38f, 0.24f }, 1, 22, false, false, true, false, 0, 0, {}, 25, 40, 45));

    // 2: Venus (0.72 AU)
    bodies.push_back(makeB(
        "Venus", "HAVOC Aerostat Cloud-City", "Suspended 55 km balloon station drifting in sulfuric clouds & lightning.",
        -1, 6.8f, 0.25f, 1.9f, 0.02f, 0.72f, 0.54f,
        { 0.90f, 0.70f, 0.36f }, { 0.22f, 0.24f, 0.29f }, { 0.40f, 0.22f, 0.07f }, { 0.84f, 0.54f, 0.20f }, { 1.0f, 0.78f, 0.36f },
        { 0.42f, 0.68f, 0.58f }, 2, 23, true, true, true, false, 0, 0, {}, 35, 25, 50));

    // 3: Earth (1.00 AU — Launch Hub only)
    bodies.push_back(makeB(
        "Earth", "Homeworld Launch Hub", "Mission Control & orbital deep-space staging hub (non-surface target).",
        -1, 9.6f, 0.19f, 3.2f, 0.0f, 1.00f, 0.60f,
        { 0.24f, 0.56f, 0.88f }, { 0.26f, 0.46f, 0.28f }, { 0.10f, 0.28f, 0.62f }, { 0.58f, 0.76f, 0.90f }, { 0.32f, 0.68f, 1.0f },
        { 0.52f, 0.66f, 0.54f }, 3, 16, false, false, false, false, 0, 0, {}, 0, 0, 0, BodyState::Outpost));

    // 4: Moon (1.00 AU)
    bodies.push_back(makeB(
        "Moon", "Marius Hills Lava Tube", "Collapsed basalt skylight opening into a shadowed lunar lava tube cave.",
        3, 1.30f, 0.82f, 0.8f, 0.08f, 1.00f, 0.19f,
        { 0.76f, 0.77f, 0.80f }, { 0.52f, 0.53f, 0.56f }, { 0.004f, 0.006f, 0.014f }, { 0.025f, 0.032f, 0.055f }, { 0.72f, 0.76f, 0.84f },
        { 0.72f, 0.46f, 0.45f }, 4, 15, false, false, true, false, 0, 0, {}, 20, 20, 30));

    // 5: Mars (1.52 AU)
    bodies.push_back(makeB(
        "Mars", "Valles Marineris & Olympus Mons", "Multi-tiered tectonic rift canyon beneath the shield flank of Olympus Mons.",
        -1, 12.8f, 0.15f, 4.4f, 0.02f, 1.52f, 0.48f,
        { 0.84f, 0.38f, 0.22f }, { 0.68f, 0.30f, 0.16f }, { 0.30f, 0.14f, 0.09f }, { 0.76f, 0.44f, 0.29f }, { 0.94f, 0.52f, 0.32f },
        { 0.62f, 0.48f, 0.58f }, 5, 16, false, false, true, false, 0, 0, {}, 35, 30, 40));

    // 6: Jupiter (5.20 AU)
    bodies.push_back(makeB(
        "Jupiter", "Upper-Atmosphere Skimmer", "Floating probe deck above turbulent ammonia jet-streams.",
        -1, 20.2f, 0.09f, 0.9f, 0.01f, 5.20f, 1.40f,
        { 0.84f, 0.68f, 0.48f }, { 0.22f, 0.25f, 0.30f }, { 0.32f, 0.20f, 0.12f }, { 0.78f, 0.58f, 0.38f }, { 0.95f, 0.78f, 0.56f },
        { 0.62f, 0.48f, 0.62f }, 6, 23, true, false, true, false, 0, 0, {}, 35, 30, 55));

    // 7: Io (5.20 AU)
    bodies.push_back(makeB(
        "Io", "Loki Patera Lava Calderas", "Molten silicate magma lakes boiling inside fractured sulfur calderas.",
        6, 2.15f, 0.70f, 2.2f, 0.05f, 5.20f, 0.23f,
        { 0.92f, 0.82f, 0.28f }, { 0.76f, 0.58f, 0.20f }, { 0.10f, 0.05f, 0.02f }, { 0.34f, 0.18f, 0.07f }, { 0.98f, 0.62f, 0.24f },
        { 0.75f, 0.44f, 0.46f }, 7, 18, false, false, true, false, 0, 0, {}, 35, 45, 45));

    // 8: Europa (5.20 AU)
    bodies.push_back(makeB(
        "Europa", "Conamara Chaos & Cryo-Geysers", "Erupting 200 km-scale cryo-plumes above chaos ice blocks under Jupiter.",
        6, 3.05f, 0.48f, 4.9f, 0.04f, 5.20f, 0.25f,
        { 0.78f, 0.88f, 0.96f }, { 0.78f, 0.88f, 0.94f }, { 0.01f, 0.03f, 0.09f }, { 0.22f, 0.36f, 0.52f }, { 0.62f, 0.86f, 1.0f },
        { 0.48f, 0.55f, 0.66f }, 8, 17, false, false, true, false, 0, 0, {}, 45, 25, 50));

    // 9: Saturn (9.54 AU)
    bodies.push_back(makeB(
        "Saturn", "Ring-Grazing Sky Platform", "Orbital skimmer platform overlooking Cassini-banded ice rings.",
        -1, 27.8f, 0.065f, 2.6f, 0.02f, 9.54f, 1.18f,
        { 0.88f, 0.80f, 0.56f }, { 0.20f, 0.24f, 0.29f }, { 0.24f, 0.20f, 0.14f }, { 0.68f, 0.58f, 0.40f }, { 0.96f, 0.86f, 0.62f },
        { 0.55f, 0.50f, 0.66f }, 9, 23, true, false, true, true, 1.48f, 2.55f, { 0.86f, 0.78f, 0.60f }, 40, 35, 60));

    // 10: Titan (9.54 AU)
    bodies.push_back(makeB(
        "Titan", "Kraken Mare Hydrocarbon Sea", "Dense orange nitrogen smog overlooking liquid methane/ethane bays.",
        9, 3.85f, 0.36f, 1.1f, 0.03f, 9.54f, 0.30f,
        { 0.86f, 0.58f, 0.22f }, { 0.44f, 0.30f, 0.16f }, { 0.36f, 0.20f, 0.06f }, { 0.76f, 0.46f, 0.16f }, { 0.96f, 0.66f, 0.24f },
        { 0.48f, 0.58f, 0.62f }, 10, 19, false, false, true, false, 0, 0, {}, 55, 35, 55));

    // 11: Uranus (19.2 AU)
    bodies.push_back(makeB(
        "Uranus", "Ice-Giant Skimmer Deck", "Tilted cyan ice giant with delicate pale rings.",
        -1, 34.8f, 0.045f, 5.1f, 0.03f, 19.20f, 0.82f,
        { 0.54f, 0.84f, 0.88f }, { 0.18f, 0.24f, 0.30f }, { 0.08f, 0.22f, 0.28f }, { 0.36f, 0.68f, 0.74f }, { 0.54f, 0.90f, 0.96f },
        { 0.44f, 0.56f, 0.70f }, 11, 23, true, false, true, true, 1.12f, 1.46f, { 0.64f, 0.84f, 0.88f }, 45, 30, 60));

    // 12: Neptune (30.1 AU)
    bodies.push_back(makeB(
        "Neptune", "Supersonic Storm Deck", "Deep azure storm world at the outer planetary rim.",
        -1, 40.4f, 0.035f, 1.3f, 0.02f, 30.06f, 0.78f,
        { 0.24f, 0.44f, 0.90f }, { 0.16f, 0.22f, 0.30f }, { 0.04f, 0.10f, 0.28f }, { 0.24f, 0.42f, 0.76f }, { 0.34f, 0.58f, 1.0f },
        { 0.48f, 0.52f, 0.70f }, 12, 23, true, false, true, false, 0, 0, {}, 50, 35, 65));

    // 13: Pluto (39.5 AU)
    bodies.push_back(makeB(
        "Pluto", "Sputnik Planitia & Norgay Montes", "Convective nitrogen frost polygons meeting towering New Horizons water-ice peaks.",
        -1, 45.8f, 0.026f, 3.8f, 0.14f, 39.50f, 0.29f,
        { 0.76f, 0.68f, 0.60f }, { 0.76f, 0.72f, 0.68f }, { 0.008f, 0.020f, 0.055f }, { 0.12f, 0.18f, 0.28f }, { 0.58f, 0.78f, 0.98f },
        { 0.68f, 0.38f, 0.62f }, 13, 20, false, false, true, false, 0, 0, {}, 65, 45, 70));

    // 14: Charon (39.5 AU)
    bodies.push_back(makeB(
        "Charon", "Serenity Chasma (Great Chasm)", "Colossal stepped tectonic graben rift slicing icy crust beneath Pluto.",
        13, 1.05f, 0.54f, 0.4f, 0.05f, 39.50f, 0.15f,
        { 0.64f, 0.62f, 0.62f }, { 0.56f, 0.56f, 0.58f }, { 0.003f, 0.004f, 0.010f }, { 0.03f, 0.035f, 0.06f }, { 0.64f, 0.52f, 0.50f },
        { 0.60f, 0.45f, 0.66f }, 14, 21, false, false, true, false, 0, 0, {}, 70, 50, 75));

    selectedBody = 4;
    tacticalBody = 4;
    updateBodyPositions();
}

void GameState::cycleGraphicsPreset() {
    graphicsPreset = (graphicsPreset + 1) % 3;
    lastLog = std::string("Graphics Preset: ") + graphicsPresetName();
}

const char* GameState::graphicsPresetName() const {
    if (graphicsPreset == 0) return "LOW";
    if (graphicsPreset == 1) return "MED";
    return "HIGH";
}

float GameState::sampleTerrainHeight(float x, float z, int bodyIdx) const {
    if (bodyIdx < 0 || bodyIdx >= static_cast<int>(bodies.size())) return 0.0f;
    const auto& b = bodies[bodyIdx];
    if (b.isGasGiant) return 0.0f;

    float seed = static_cast<float>(bodyIdx + 1) * 7.3f;
    float r = std::sqrt(x * x + z * z);
    float spawnD = glm::length(glm::vec2(x, z - 16.0f));
    float spawnFlat = smoothstepf(4.0f, 14.0f, spawnD);

    // --- 4: MOON (Marius Hills Skylight & Continuous Basalt Lava Tube) ---
    if (bodyIdx == 4) {
        float h = fbm2(x * 0.025f, z * 0.025f, seed) * 2.8f + fbm2(x * 0.08f, z * 0.08f, seed + 5.1f) * 0.8f;
        h *= 0.25f + 0.75f * spawnFlat;
        // Recessed basalt floor inside the Lava Tube corridor (x ~ -10, z in [-24 .. +4])
        float tubeFloor = 1.0f - smoothstepf(4.8f, 11.0f, glm::length(glm::vec2(x + 10.0f, (z + 8.0f) * 0.45f)));
        h = glm::mix(h, -1.1f, tubeFloor * 0.90f);
        for (int i = 0; i < 8; ++i) {
            float fi = static_cast<float>(i);
            float cx = (hash21(fi, 1.7f, seed) - 0.5f) * 130.0f;
            float cz = (hash21(fi, 4.3f, seed) - 0.5f) * 130.0f;
            if (glm::length(glm::vec2(cx + 10.0f, cz + 8.0f)) < 18.0f) continue;
            if (glm::length(glm::vec2(cx, cz - 16.0f)) < 14.0f) continue;
            float cr = 7.0f + hash21(fi, 9.1f, seed) * 13.0f;
            h += craterProfile(glm::length(glm::vec2(x - cx, z - cz)), cr, 1.2f + hash21(fi, 12.5f, seed) * 1.8f);
        }
        float rimT = std::clamp((r - 48.0f) / 52.0f, 0.0f, 1.0f);
        h += rimT * rimT * (14.0f * std::abs(fbm2(x * 0.03f, z * 0.03f, seed + 31.0f)) + 6.0f);
        return h;
    }

    // --- 5: MARS (Real Layered Valles Marineris Rift + Olympus Mons Shield Flank) ---
    if (bodyIdx == 5) {
        float n = fbm2(x * 0.024f, z * 0.024f, seed) * 2.8f + fbm2(x * 0.075f, z * 0.075f, seed + 9.0f) * 0.9f;
        float axis = z + 9.0f - 0.25f * x + fbm2(x * 0.022f, z * 0.022f, 88.0f) * 5.2f;
        float ad = std::abs(axis);
        // Wide asymmetric stepped rift (flat floor ~14m wide, stepped terraces out to 24m)
        float floorCut = 1.0f - smoothstepf(6.5f, 12.5f, ad);
        float benchCut = 1.0f - smoothstepf(12.5f, 19.5f, ad);
        float stepDrop = -6.0f * floorCut - 3.6f * benchCut;
        // Access ramp on east side (x ~ 16, z ~ -4)
        float ramp = 1.0f - smoothstepf(4.0f, 14.0f, glm::length(glm::vec2(x - 16.0f, z + 5.0f)));
        stepDrop *= (1.0f - ramp * 0.42f);
        // Massive Olympus Mons basalt flank rising across northern horizon (z < -30)
        float olympus = smoothstepf(-24.0f, -95.0f, z - x * 0.2f) * 34.0f;
        float h = n * (0.30f + 0.70f * spawnFlat) * (1.0f - benchCut * 0.55f) + stepDrop + olympus;
        float rimT = std::clamp((r - 56.0f) / 56.0f, 0.0f, 1.0f);
        h += rimT * rimT * 10.0f;
        return h;
    }

    // --- 7: IO (Volcanic Sulfur Plains + Molten Loki Patera Caldera) ---
    if (bodyIdx == 7) {
        float n = fbm2(x * 0.028f, z * 0.028f, seed) * 2.6f + fbm2(x * 0.08f, z * 0.08f, seed + 4.0f) * 0.75f;
        float dCal = glm::length(glm::vec2(x - 8.0f, z + 9.0f));
        float calProfile = craterProfile(dCal, 14.5f, 3.4f); // Floor sinks down to -2.2 below lava y = -1.35
        float rimT = std::clamp((r - 48.0f) / 52.0f, 0.0f, 1.0f);
        return n * (0.30f + 0.70f * spawnFlat) + calProfile + rimT * rimT * (14.0f * std::abs(fbm2(x * 0.04f, z * 0.04f, 77.0f)) + 5.0f);
    }

    // --- 8: EUROPA (Conamara Chaos Ice Plates & Front Cryo-Geyser Crater) ---
    if (bodyIdx == 8) {
        float n = fbm2(x * 0.028f, z * 0.028f, seed) * 2.4f + fbm2(x * 0.08f, z * 0.08f, seed + 7.0f) * 0.7f;
        // Prominent cryo-geyser basin right in front of landing view at (-2, -8)
        float dGey = glm::length(glm::vec2(x + 2.0f, z + 8.0f));
        float geyserCrater = craterProfile(dGey, 6.5f, 1.6f);
        float rimT = std::clamp((r - 48.0f) / 54.0f, 0.0f, 1.0f);
        return n * (0.28f + 0.72f * spawnFlat) + geyserCrater + rimT * rimT * (13.0f * std::abs(fbm2(x * 0.035f, z * 0.035f, 117.0f)) + 5.0f);
    }

    // --- 10: TITAN (Dry Solid Shoreline z >= +2, Kraken Mare Hydrocarbon Basin z < -3!) ---
    if (bodyIdx == 10) {
        float n = fbm2(x * 0.024f, z * 0.024f, seed) * 2.4f + fbm2(x * 0.07f, z * 0.07f, seed + 12.0f) * 0.75f;
        // Guaranteed dry coastal bluff at z > +2 (landing zone z = +16 sits solidly at +2.0..+3.5m!)
        float shoreSlope = smoothstepf(3.0f, -14.0f, z + std::sin(x * 0.08f) * 3.5f);
        float baseH = 2.6f * (1.0f - shoreSlope) - 4.2f * shoreSlope;
        // Offshore rocky hydrocarbon island at (-14, -18)
        float islandD = glm::length(glm::vec2(x + 14.0f, z + 18.0f));
        float island = std::exp(-islandD * islandD / 44.0f) * 4.4f;
        float dryN = n * (0.35f + 0.65f * spawnFlat);
        // Prevent random noise from dipping the dry deployment shelf below water level!
        float h = baseH + dryN + island;
        if (z > 2.5f) h = std::max(h, 0.95f);
        return h;
    }

    // --- 13: PLUTO (Mirror-Flat Sputnik Planitia Nitrogen Ice + Towering Norgay Montes Peaks!) ---
    if (bodyIdx == 13) {
        float edge = x + fbm2(x * 0.04f, z * 0.04f, 133.0f) * 4.5f;
        float mtnMask = smoothstepf(2.0f, 11.0f, edge);
        float sputnik = -0.35f + fbm2(x * 0.05f, z * 0.05f, seed) * 0.22f;
        float ridge1 = 1.0f - std::abs(fbm2(x * 0.055f, z * 0.055f, seed + 21.0f) * 2.0f);
        float ridge2 = std::abs(fbm2(x * 0.12f, z * 0.12f, seed + 44.0f));
        float peaks = (ridge1 * ridge1 * 16.0f + ridge2 * 7.0f) * (0.45f + 0.55f * smoothstepf(10.0f, 45.0f, edge));
        return glm::mix(sputnik, sputnik + peaks, mtnMask);
    }

    // --- 14: CHARON (Massive Stepped Tectonic Rift — Real Serenity Chasma, NOT a small ditch!) ---
    if (bodyIdx == 14) {
        float n = fbm2(x * 0.025f, z * 0.025f, seed) * 2.4f + fbm2(x * 0.08f, z * 0.08f, seed + 7.0f) * 0.8f;
        // Asymmetric colossal graben: z from +3 down through stepped fault benches to floor at z = -12..-24, rising steep far wall z < -28!
        float zShift = z + fbm2(x * 0.022f, z * 0.022f, 219.0f) * 3.8f;
        // South plateau (landing overlook at z > +4): height ~ +6.5m
        // First fault scarp drop (+4 -> -2), intermediate fault terrace (-2 -> -8), deep rift floor (-8 -> -24), steep north wall (-24 -> -36)
        float southTerrace = smoothstepf(5.0f, -1.5f, zShift) * -7.5f;
        float mainFloor    = smoothstepf(-5.0f, -11.5f, zShift) * -8.5f;
        float northWall    = smoothstepf(-24.0f, -35.0f, zShift) * 21.0f;
        float graben = 6.5f + southTerrace + mainFloor + northWall;
        // Western fault ramp descending cleanly so rover & astronauts can drive all the way to the canyon floor!
        float ramp = 1.0f - smoothstepf(4.0f, 13.0f, glm::length(glm::vec2(x + 15.0f, zShift + 4.0f)));
        graben = glm::mix(graben, -3.5f, ramp * 0.45f);
        float h = graben + n * (0.28f + 0.72f * spawnFlat);
        float rimT = std::clamp((r - 58.0f) / 52.0f, 0.0f, 1.0f);
        return h + rimT * rimT * 9.0f;
    }

    // --- 1: MERCURY (Discovery Rupes Lobate Thrust Scarp + Heavy Craters) ---
    float h = fbm2(x * 0.024f, z * 0.024f, seed) * 3.6f + fbm2(x * 0.072f, z * 0.072f, seed + 19.1f) * 1.4f;
    h *= 0.25f + 0.75f * spawnFlat;
    h += smoothstepf(-1.0f, -11.0f, z + x * 0.22f) * 9.2f; // Towering 9m lobate thrust scarp!
    for (int i = 0; i < 9; ++i) {
        float fi = static_cast<float>(i);
        float cx = (hash21(fi, 1.7f, seed) - 0.5f) * 135.0f;
        float cz = (hash21(fi, 4.3f, seed) - 0.5f) * 135.0f;
        if (glm::length(glm::vec2(cx, cz - 16.0f)) < 14.0f) continue;
        float cr = 7.5f + hash21(fi, 9.1f, seed) * 13.0f;
        h += craterProfile(glm::length(glm::vec2(x - cx, z - cz)), cr, 1.2f + hash21(fi, 12.5f, seed) * 2.0f);
    }
    float rimT = std::clamp((r - 48.0f) / 54.0f, 0.0f, 1.0f);
    return h + rimT * rimT * (14.0f * std::abs(fbm2(x * 0.032f, z * 0.032f, seed + 41.2f)) + 6.0f);
}

glm::vec3 GameState::sampleTerrainNormal(float x, float z, int bodyIdx) const {
    const float eps = 0.50f;
    float hL = sampleTerrainHeight(x - eps, z, bodyIdx);
    float hR = sampleTerrainHeight(x + eps, z, bodyIdx);
    float hD = sampleTerrainHeight(x, z - eps, bodyIdx);
    float hU = sampleTerrainHeight(x, z + eps, bodyIdx);
    return glm::normalize(glm::vec3(hL - hR, 2.0f * eps, hD - hU));
}

bool GameState::isHazardWaterOrLava(float x, float z, int bodyIdx) const {
    if (bodyIdx == 10) {
        return sampleTerrainHeight(x, z, bodyIdx) < -0.50f; // Deep Titan Kraken Mare liquid methane!
    }
    if (bodyIdx == 7) {
        return sampleTerrainHeight(x, z, bodyIdx) < -1.15f; // Molten Io lava lake!
    }
    return false;
}

bool GameState::intersectRayTerrain(const Ray& ray, int bodyIdx, glm::vec3& outHit) const {
    if (bodyIdx >= 0 && bodyIdx < static_cast<int>(bodies.size()) && bodies[bodyIdx].isGasGiant) {
        return intersectRayPlaneY(ray, 0.0f, outHit);
    }
    const float maxDist = 160.0f;
    const float step = 1.6f;
    float prevT = 0.0f;
    float prevDiff = ray.origin.y - sampleTerrainHeight(ray.origin.x, ray.origin.z, bodyIdx);

    for (float t = step; t <= maxDist; t += step) {
        glm::vec3 p = ray.origin + ray.dir * t;
        float diff = p.y - sampleTerrainHeight(p.x, p.z, bodyIdx);
        if (diff <= 0.0f && prevDiff >= 0.0f) {
            float lo = prevT;
            float hi = t;
            for (int i = 0; i < 8; ++i) {
                float mid = (lo + hi) * 0.5f;
                glm::vec3 mp = ray.origin + ray.dir * mid;
                if (mp.y - sampleTerrainHeight(mp.x, mp.z, bodyIdx) > 0.0f) lo = mid;
                else hi = mid;
            }
            outHit = ray.origin + ray.dir * ((lo + hi) * 0.5f);
            outHit.y = sampleTerrainHeight(outHit.x, outHit.z, bodyIdx);
            return true;
        }
        prevT = t;
        prevDiff = diff;
    }
    return intersectRayPlaneY(ray, 0.0f, outHit);
}

void GameState::updateBodyPositions() {
    for (size_t i = 0; i < bodies.size(); ++i) {
        auto& b = bodies[i];
        if (b.isSun) {
            b.worldPos = glm::vec3(0.0f);
            continue;
        }
        glm::vec3 parentPos(0.0f);
        if (b.parentIndex >= 0 && b.parentIndex < static_cast<int>(bodies.size())) {
            parentPos = bodies[b.parentIndex].worldPos;
        }
        float x = std::cos(b.orbitAngle) * b.orbitRadius;
        float z = std::sin(b.orbitAngle) * b.orbitRadius;
        float y = std::sin(b.orbitAngle) * b.orbitRadius * std::sin(b.orbitInclination);
        b.worldPos = parentPos + glm::vec3(x, y, z);
    }
}

void GameState::update(float dt) {
    float clampedDt = std::min(dt, 0.05f);

    if (mode == GameMode::Strategic) {
        float scaled = clampedDt * static_cast<float>(timeScale);
        simTime += scaled;
        for (auto& b : bodies) {
            if (!b.isSun) b.orbitAngle += b.orbitSpeed * scaled * 0.65f;
        }
        updateBodyPositions();

        if (timeScale > 0) {
            passiveTimer += scaled;
            if (passiveTimer >= 5.0f) {
                passiveTimer -= 5.0f;
                int ops = outpostCount();
                fuel += 4 * ops;
                science += 2 * ops;
                minerals += 3 * ops;
            }
        }

        if (ship.active && ship.targetIndex >= 0 && ship.targetIndex < static_cast<int>(bodies.size())) {
            ship.progress += (clampedDt * std::max(1, timeScale)) / ship.duration;
            glm::vec3 dst = bodies[ship.targetIndex].worldPos;
            float t = std::clamp(ship.progress, 0.0f, 1.0f);
            glm::vec3 linearPos = glm::mix(ship.startPos, dst, t);
            linearPos.y += std::sin(t * glm::pi<float>()) * 2.2f;
            ship.pos = linearPos;
            if (ship.progress >= 1.0f) {
                ship.active = false;
                onShipArrived();
            }
        }
    } else {
        updateTactical(clampedDt);
    }
}

int GameState::discoveredCount() const {
    int c = 0;
    for (const auto& b : bodies) if (b.landable && b.state != BodyState::Unexplored) ++c;
    return c;
}

int GameState::landableCount() const {
    int c = 0;
    for (const auto& b : bodies) if (b.landable) ++c;
    return c;
}

int GameState::outpostCount() const {
    int c = 0;
    for (const auto& b : bodies) if (b.state == BodyState::Outpost) ++c;
    return c;
}

int GameState::aliveUnitCount() const {
    int c = 0;
    for (const auto& u : units) if (u.alive) ++c;
    return c;
}

int GameState::aliveDroneCount() const {
    int c = 0;
    for (const auto& d : drones) if (d.alive) ++c;
    return c;
}

int GameState::scannedSiteCount() const {
    int c = 0;
    for (const auto& s : sites) if (s.scanned) ++c;
    return c;
}

int GameState::nearestOutpostTo(int targetIdx) const {
    if (targetIdx < 0 || targetIdx >= static_cast<int>(bodies.size())) return 3;
    int best = 3;
    float bestDist = std::numeric_limits<float>::max();
    for (int i = 0; i < static_cast<int>(bodies.size()); ++i) {
        if (bodies[i].state == BodyState::Outpost) {
            float d = glm::length(bodies[i].worldPos - bodies[targetIdx].worldPos);
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
    }
    return best;
}

int GameState::fuelCostTo(int targetIdx) const {
    if (targetIdx < 0 || targetIdx >= static_cast<int>(bodies.size())) return 0;
    int from = nearestOutpostTo(targetIdx);
    if (from == targetIdx) return 0;
    float d = glm::length(bodies[from].worldPos - bodies[targetIdx].worldPos);
    return std::max(5, static_cast<int>(std::round(d * 0.65f)));
}

bool GameState::dispatchShip(int targetIdx) {
    if (ship.active) {
        lastLog = "Exploration Ship already in transit.";
        return false;
    }
    if (targetIdx < 0 || targetIdx >= static_cast<int>(bodies.size()) || !bodies[targetIdx].landable) {
        lastLog = (targetIdx == 3)
            ? "Earth is your Homeworld Launch Hub — select another world to explore!"
            : "Cannot dispatch an exploration vessel to this star.";
        return false;
    }
    int cost = fuelCostTo(targetIdx);
    if (fuel < cost) {
        lastLog = "Insufficient Fuel! Wait for outposts or press Refuel +40.";
        return false;
    }
    int from = nearestOutpostTo(targetIdx);
    fuel -= cost;
    ship.active = true;
    ship.fromIndex = from;
    ship.targetIndex = targetIdx;
    ship.startPos = bodies[from].worldPos;
    ship.pos = ship.startPos;
    ship.progress = 0.0f;
    float dist = glm::length(bodies[targetIdx].worldPos - ship.startPos);
    ship.duration = std::clamp(1.6f + dist * 0.07f, 1.6f, 4.2f);
    if (timeScale == 0) timeScale = 1;
    lastLog = "Ship dispatched from " + bodies[from].name + " to " + bodies[targetIdx].name + ".";
    return true;
}

void GameState::onShipArrived() {
    int idx = ship.targetIndex;
    if (idx < 0 || idx >= static_cast<int>(bodies.size())) return;
    auto& b = bodies[idx];
    selectedBody = idx;

    if (b.state == BodyState::Unexplored) {
        b.state = BodyState::Scanned;
        science += b.scanRewardSci;
        minerals += b.scanRewardMin;
        std::ostringstream oss;
        oss << "Scanned " << b.name << "! +" << b.scanRewardSci << " Sci, +" << b.scanRewardMin << " Min.";
        lastLog = oss.str();

        std::uniform_real_distribution<float> chance(0.0f, 1.0f);
        if (b.landable && chance(rng) < 0.28f) {
            b.hasSignal = true;
            lastLog += " Hostile signal detected — engaging Tactical Mode.";
            launchTactical(idx, true);
        }
    } else {
        lastLog = "Ship reached " + b.name + ". Ready to deploy surface team.";
    }
}

bool GameState::buildOutpost(int bodyIdx) {
    if (bodyIdx < 0 || bodyIdx >= static_cast<int>(bodies.size())) return false;
    auto& b = bodies[bodyIdx];
    if (!b.landable || b.state != BodyState::Scanned) return false;
    if (minerals < b.outpostCostMin) {
        lastLog = "Not enough Minerals to build outpost on " + b.name + ".";
        return false;
    }
    minerals -= b.outpostCostMin;
    b.state = BodyState::Outpost;
    fuel += 15;
    lastLog = "Outpost constructed on " + b.name + "! Passive income boosted.";
    return true;
}

void GameState::triggerSignalEncounter(int bodyIdx) {
    if (bodyIdx < 0 || bodyIdx >= static_cast<int>(bodies.size()) || !bodies[bodyIdx].landable) {
        bodyIdx = 4;
    }
    bodies[bodyIdx].hasSignal = true;
    if (bodies[bodyIdx].state == BodyState::Unexplored) {
        bodies[bodyIdx].state = BodyState::Scanned;
    }
    launchTactical(bodyIdx, true);
}

void GameState::launchTactical(int bodyIdx, bool withConflict) {
    if (bodyIdx < 0 || bodyIdx >= static_cast<int>(bodies.size()) || !bodies[bodyIdx].landable) {
        bodyIdx = 4;
    }
    tacticalBody = bodyIdx;
    terrainDirty = true;
    mode = GameMode::Tactical;
    tacticalConflict = withConflict;
    bodies[bodyIdx].hasSignal = false;
    arenaHalfSize = bodies[bodyIdx].isGasGiant ? 21.0f : 40.0f;
    tracks.clear();
    tracksDirty = true;

    std::mt19937 gen(static_cast<uint32_t>(bodyIdx * 977 + 1337));
    float spread = bodies[bodyIdx].isGasGiant ? 17.5f : 32.0f;
    std::uniform_real_distribution<float> posD(-spread, spread);
    std::uniform_real_distribution<float> scaleD(0.95f, 2.45f);
    std::uniform_real_distribution<float> yawD(0.0f, glm::two_pi<float>());
    std::uniform_int_distribution<int> varD(0, 2);

    // Friendly expedition team spaced cleanly on dry launch zone
    units.clear();
    const char* names[4] = { "Vanguard-1", "Surveyor-2", "GeoTech-3", "Perseverance-R4" };
    for (int i = 0; i < 4; ++i) {
        Unit u;
        u.id = i;
        u.name = names[i];
        float ux = -5.4f + static_cast<float>(i) * 3.6f;
        float uz = 16.0f;
        u.pos = glm::vec3(ux, sampleTerrainHeight(ux, uz, bodyIdx), uz);
        u.targetPos = u.pos;
        u.lastTrackPos = u.pos;
        u.selected = (i == 0);
        u.isRover = (i == 3);
        if (u.isRover) u.speed = 8.4f;
        u.aiTimer = 0.25f + i * 0.35f;
        units.push_back(u);
    }
    selectedUnit = 0;

    // World-specific realistic Research Sites (Core Drills, Seismic Tripods, Masts, Kraken Buoy, Outcrops)
    sites.clear();
    auto addSite = [&](int id, const char* lbl, const char* find, SiteKind kind, float sx, float sz, int sci, int min) {
        ResearchSite rs;
        rs.id = id;
        rs.label = lbl;
        rs.finding = find;
        rs.kind = kind;
        float sy = (kind == SiteKind::OceanBuoy) ? -0.70f : sampleTerrainHeight(sx, sz, bodyIdx);
        rs.pos = glm::vec3(sx, sy, sz);
        rs.sciReward = sci;
        rs.minReward = min;
        sites.push_back(rs);
    };

    if (bodyIdx == 1) { // Mercury Discovery Rupes
        addSite(0, "Thrust Scarp Core", "Contracting iron core buckled crust by ~2 km.", SiteKind::CoreDrill, -12.0f, 3.0f, 25, 25);
        addSite(1, "Solar Wind Magnetometer", "Weak dipolar magnetosphere compressed by solar wind.", SiteKind::SeismicArray, 11.0f, 5.0f, 25, 15);
        addSite(2, "Polar Shadow Ice Trap", "Water-ice trapped inside permanently shadowed crater wall.", SiteKind::GeoOutcrop, -6.0f, -12.0f, 35, 20);
        addSite(3, "Caloris Ejecta Mast", "Silicate-poor pyroclastic glass beads analyzed.", SiteKind::AtmoMast, 13.0f, -11.0f, 25, 20);
    } else if (bodyIdx == 2) { // Venus Aerostat
        addSite(0, "H2SO4 Aerosol Sampler", "75% sulfuric acid cloud droplets at 55 km altitude.", SiteKind::AtmoMast, -11.0f, 2.0f, 30, 15);
        addSite(1, "Aerostat Gondola Winch", "Super-rotation wind speed measured at 360 km/h.", SiteKind::SeismicArray, 11.0f, 2.0f, 25, 20);
        addSite(2, "VLF Lightning Sensor", "Electrostatic cloud discharge bursts detected below.", SiteKind::AtmoMast, -8.0f, -11.0f, 35, 20);
        addSite(3, "UV Absorber Probe", "Unknown UV-absorbing sulfur allotropes logged.", SiteKind::CoreDrill, 9.0f, -11.0f, 30, 20);
    } else if (bodyIdx == 4) { // Moon Marius Hills Lava Tube
        addSite(0, "Lava Tube Roof Core", "Solid mare basalt ceiling 14 m thick — habitat viable.", SiteKind::CoreDrill, -10.0f, -2.0f, 30, 25);
        addSite(1, "Deep Cave Ilmenite Vein", "High-TiO2 basalt seam shielded from cosmic radiation.", SiteKind::GeoOutcrop, -10.0f, -14.0f, 35, 30);
        addSite(2, "Apollo Seismic Geophone", "Shallow moonquake wave speed recorded in regolith.", SiteKind::SeismicArray, 11.0f, 3.0f, 25, 15);
        addSite(3, "Mare Regolith Mast", "Solar-wind implanted He-3 volatiles detected.", SiteKind::AtmoMast, 14.0f, -10.0f, 25, 20);
    } else if (bodyIdx == 5) { // Mars Valles Marineris & Olympus Mons
        addSite(0, "Valles Canyon Strata", "Hydrated sulfate layers match ancient riverbeds.", SiteKind::GeoOutcrop, -2.0f, -9.0f, 35, 25);
        addSite(1, "Canyon Rim Core Drill", "Perchlorate soil & buried water-ice matrix found.", SiteKind::CoreDrill, 11.0f, 3.0f, 30, 25);
        addSite(2, "Dust Devil Barometer", "610 Pa CO2 pressure drop + red hematite dust.", SiteKind::AtmoMast, -14.0f, 6.0f, 25, 15);
        addSite(3, "Olympus Basalt Seismograph", "Shield volcano flank mantle depth calibrated.", SiteKind::SeismicArray, 12.0f, -16.0f, 35, 25);
    } else if (bodyIdx == 7) { // Io Loki Patera
        addSite(0, "Patera Sulfur Fumarole", "SO2 frost venting at 1400 K beside silicate magma.", SiteKind::GeoOutcrop, -4.0f, 3.0f, 35, 30);
        addSite(1, "Tidal Flex Seismometer", "Jovian Laplace resonance flexing crust by ~100 m.", SiteKind::SeismicArray, 14.0f, 6.0f, 35, 25);
        addSite(2, "Pele Ash Core Drill", "Magnesium-rich ultramafic komatiite lava confirmed.", SiteKind::CoreDrill, -13.0f, -8.0f, 35, 30);
        addSite(3, "Io Plasma Torus Mast", "Ionized sulfur flux sweeping 1 ton/sec into space.", SiteKind::AtmoMast, -2.0f, -15.0f, 30, 20);
    } else if (bodyIdx == 8) { // Europa Conamara Chaos
        addSite(0, "Cryo-Geyser Plume Mast", "H2O vapor, NaCl & organic plumes sampled at vent!", SiteKind::AtmoMast, -2.0f, -3.5f, 45, 20);
        addSite(1, "Chaos Ice Core Drill", "Saline brine pockets 12 m beneath fractured crust.", SiteKind::CoreDrill, 12.0f, 4.0f, 40, 25);
        addSite(2, "Ocean Ice-Penetrating Array", "100 km global liquid ocean echo confirmed below!", SiteKind::SeismicArray, -13.0f, 5.0f, 45, 20);
        addSite(3, "Hydrated Salt Ridge", "Irradiated NaCl / MgSO4 reddish lineae analyzed.", SiteKind::GeoOutcrop, 10.0f, -12.0f, 35, 20);
    } else if (bodyIdx == 10) { // Titan Kraken Mare (shore targets DRY, buoy OFFSHORE in methane sea!)
        addSite(0, "Kraken Mare Offshore Buoy", "Bathymetry sonar reads 160 m liquid CH4/C2H6 depth!", SiteKind::OceanBuoy, -4.0f, -11.0f, 50, 20);
        addSite(1, "Hydrocarbon Shore Core", "Cryogenic water-ice bedrock coated in tholin silt.", SiteKind::CoreDrill, 10.0f, 8.0f, 40, 30);
        addSite(2, "Nitrogen Haze Met Mast", "1.45 bar N2/CH4 atmosphere at -179 C; methane rain.", SiteKind::AtmoMast, -11.0f, 9.0f, 40, 20);
        addSite(3, "Tholin Dune Outcrop", "Complex prebiotic nitrile chains detected on shore.", SiteKind::GeoOutcrop, 14.0f, 2.0f, 45, 25);
    } else if (bodyIdx == 13) { // Pluto Sputnik Planitia & Norgay Montes
        addSite(0, "Sputnik Nitrogen Drill", "Convecting solid N2/CO glacier overturning every 500 kyr.", SiteKind::CoreDrill, -12.0f, 2.0f, 50, 30);
        addSite(1, "Norgay Montes Ice Peak", "Water-ice bedrock strong enough at 40 K to form mountains.", SiteKind::GeoOutcrop, 10.0f, 4.0f, 55, 35);
        addSite(2, "Backlit Haze Photometer", "Layered nitrogen-methane photochemical haze bands.", SiteKind::AtmoMast, -8.0f, -11.0f, 45, 20);
        addSite(3, "Glacial Seismic Thumper", "Subsurface liquid ocean interface hint at 150 km.", SiteKind::SeismicArray, 6.0f, -9.0f, 55, 25);
    } else if (bodyIdx == 14) { // Charon Serenity Chasma (Great Chasm!)
        addSite(0, "South Fault Overlook Rig", "Upper water-ice plate pulled apart by frozen ocean expansion.", SiteKind::CoreDrill, -7.0f, 9.0f, 55, 35);
        addSite(1, "Serenity Chasma Floor", "7 km-scale graben cliff wall exposes ammonia hydrates!", SiteKind::GeoOutcrop, 3.0f, -14.0f, 65, 40);
        addSite(2, "Tectonic Scarp Geophone", "Stepped normal-fault block slip displacement logged.", SiteKind::SeismicArray, -13.0f, -8.0f, 50, 30);
        addSite(3, "Mordor Tholin Sensor", "Cold-trapped methane escaping Pluto dyed cap dark red.", SiteKind::AtmoMast, 12.0f, 8.0f, 55, 30);
    } else { // Gas giant platforms (Jupiter, Saturn, Uranus, Neptune)
        addSite(0, "Atmospheric Dropsonde", "Deep pressure & ammonia/methane wind shear logged.", SiteKind::AtmoMast, -10.0f, 2.0f, 35, 20);
        addSite(1, "Deck Magnetometer Array", "Intense planetary radiation belt flux mapped.", SiteKind::SeismicArray, 11.0f, 2.0f, 35, 20);
        addSite(2, "Gas Skimmer Intake", "Deuterium / Helium-3 isotopic ratio sampled.", SiteKind::CoreDrill, -7.0f, -10.0f, 40, 25);
        addSite(3, "Ring Dust Spectrometer", "Micron-sized crystalline ice particles collected.", SiteKind::GeoOutcrop, 9.0f, -10.0f, 35, 25);
    }

    // Geological rocks / spires (clear of launch zone, lava tube, Kraken Mare water, Io lava)
    rocks.clear();
    int rockTarget = bodies[bodyIdx].isGasGiant ? 8 : 30;
    for (int attempt = 0; attempt < 260 && static_cast<int>(rocks.size()) < rockTarget; ++attempt) {
        float rx = posD(gen);
        float rz = posD(gen);
        if (rz > 9.5f && std::abs(rx) < 11.5f) continue;
        if (bodyIdx == 4 && rx > -17.5f && rx < -2.5f && rz > -24.0f && rz < 6.0f) continue;
        if (isHazardWaterOrLava(rx, rz, bodyIdx)) continue;

        bool blocked = false;
        for (const auto& s : sites) {
            if (glm::length(glm::vec2(rx - s.pos.x, rz - s.pos.z)) < 5.0f) { blocked = true; break; }
        }
        if (blocked) continue;
        for (const auto& o : rocks) {
            if (glm::length(glm::vec2(rx - o.pos.x, rz - o.pos.z)) < 3.4f) { blocked = true; break; }
        }
        if (blocked) continue;

        CoverRock r;
        r.pos = glm::vec3(rx, sampleTerrainHeight(rx, rz, bodyIdx), rz);
        float s = scaleD(gen);
        r.variant = varD(gen);
        r.scale = (r.variant == 2) ? glm::vec3(s * 0.9f, s * 1.65f, s * 0.9f)
                                   : glm::vec3(s * 1.25f, s * 0.85f, s * 1.1f);
        r.yaw = yawD(gen);
        rocks.push_back(r);
    }

    drones.clear();
    if (withConflict) {
        spawnEncounterInTactical();
    } else {
        lastLog = (bodies[bodyIdx].isGasGiant ? "Deployed to " : "Landed on ")
                + bodies[bodyIdx].name + " — crew autonomously beginning field survey!";
    }

    beams.clear();
    pendingSparks.clear();
    tacYaw = 0.40f;
    tacPitch = 0.56f;
    tacDist = bodies[bodyIdx].isGasGiant ? 32.0f : 40.0f;
    tacTarget = glm::vec3(0.0f, sampleTerrainHeight(0.0f, 0.0f, bodyIdx), 1.5f);
}

void GameState::spawnEncounterInTactical() {
    tacticalConflict = true;
    int startId = static_cast<int>(drones.size());
    const float sc = bodies[tacticalBody].isGasGiant ? 0.65f : 1.0f;
    const glm::vec2 spawns[3] = {
        { -16.0f * sc, -17.0f * sc },
        {   0.0f,      -19.5f * sc },
        {  16.0f * sc, -14.5f * sc }
    };
    for (int i = 0; i < 3; ++i) {
        HostileDrone d;
        d.id = startId + i;
        float ty = sampleTerrainHeight(spawns[i].x, spawns[i].y, tacticalBody);
        d.pos = glm::vec3(spawns[i].x, ty + 1.65f, spawns[i].y);
        d.homePos = d.pos;
        d.hp = 60.0f;
        d.maxHp = 60.0f;
        d.bobPhase = i * 2.1f;
        d.fireCooldown = 0.85f + i * 0.35f;
        drones.push_back(d);
    }
    lastLog = "ALERT: Rogue pirate drones detected on " + bodies[tacticalBody].name + "!";
}

void GameState::returnToStrategic() {
    mode = GameMode::Strategic;
    beams.clear();
    pendingSparks.clear();
    lastLog = "Returned to Solar System Strategic View.";
}

void GameState::enterFirstPerson() {
    if (mode != GameMode::Tactical) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) {
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            if (units[i].alive) { selectedUnit = i; break; }
        }
    }
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    for (auto& u : units) u.selected = (u.id == selectedUnit);
    mode = GameMode::FirstPerson;
    evaYaw = units[selectedUnit].yaw;
    evaPitch = -0.04f;
    lastLog = "EVA active (" + units[selectedUnit].name + "). LMB: Scan | RMB/F: Pulse | L: Lamp | Esc: Tactical";
}

void GameState::exitFirstPerson() {
    if (mode != GameMode::FirstPerson) return;
    mode = GameMode::Tactical;
    evaScanActive = 0.0f;
    lastLog = "Returned to Tactical Command on " + bodies[tacticalBody].name + ".";
}

void GameState::stampUnitTrack(Unit& u) {
    glm::vec2 delta(u.pos.x - u.lastTrackPos.x, u.pos.z - u.lastTrackPos.z);
    float d = glm::length(delta);
    float stepThresh = u.isRover ? 0.42f : 0.68f;
    if (d < stepThresh) return;

    u.lastTrackPos = u.pos;
    glm::vec3 right(std::cos(u.yaw), 0.0f, -std::sin(u.yaw));

    auto pushTrack = [&](const glm::vec3& p, float hw, float hl, bool boot) {
        if (isHazardWaterOrLava(p.x, p.z, tacticalBody)) return;
        if (tracks.size() >= 1100) tracks.erase(tracks.begin(), tracks.begin() + 100);
        TrackMark tm;
        tm.pos = glm::vec3(p.x, sampleTerrainHeight(p.x, p.z, tacticalBody) + 0.035f, p.z);
        tm.normal = sampleTerrainNormal(p.x, p.z, tacticalBody);
        tm.yaw = u.yaw;
        tm.halfWidth = hw;
        tm.halfLength = hl;
        tm.isBoot = boot;
        tracks.push_back(tm);
        tracksDirty = true;
    };

    if (u.isRover) {
        pushTrack(u.pos - right * 0.56f, 0.14f, 0.30f, false);
        pushTrack(u.pos + right * 0.56f, 0.14f, 0.30f, false);
    } else {
        float side = u.leftStep ? -0.15f : 0.15f;
        u.leftStep = !u.leftStep;
        pushTrack(u.pos + right * side, 0.10f, 0.16f, true);
    }
}

void GameState::updateUnitAutonomy(Unit& u, float dt) {
    if (u.manualOrder) {
        if (!u.moving) u.manualOrder = false;
        return;
    }

    u.aiTimer -= dt;
    if (u.libsCooldown > 0.0f) u.libsCooldown -= dt;

    // Rover patrols & shoots LIBS spectroscopy laser bursts at rocks/sites!
    if (u.isRover) {
        if (!u.moving && u.aiTimer <= 0.0f) {
            u.aiTimer = 2.6f;
            // Pick nearest unscanned site or dry rock/waypoint
            int bestS = -1;
            float bestD = 999.0f;
            for (int i = 0; i < static_cast<int>(sites.size()); ++i) {
                if (sites[i].scanned) continue;
                float d = glm::length(glm::vec2(sites[i].pos.x - u.pos.x, sites[i].pos.z - u.pos.z));
                if (d < bestD) { bestD = d; bestS = i; }
            }
            if (bestS >= 0) {
                glm::vec3 sp = sites[bestS].pos;
                glm::vec2 dir(u.pos.x - sp.x, u.pos.z - sp.z);
                float len = std::max(glm::length(dir), 0.1f);
                dir /= len;
                float standOff = (sites[bestS].kind == SiteKind::OceanBuoy) ? 6.5f : 2.8f;
                float tx = std::clamp(sp.x + dir.x * standOff, -arenaHalfSize, arenaHalfSize);
                float tz = std::clamp(sp.z + dir.y * standOff, -arenaHalfSize, arenaHalfSize);
                if (sites[bestS].kind == SiteKind::OceanBuoy || isHazardWaterOrLava(tx, tz, tacticalBody)) {
                    tx = sp.x;
                    tz = 3.5f; // Dry shoreline vantage!
                }
                u.targetPos = glm::vec3(tx, sampleTerrainHeight(tx, tz, tacticalBody), tz);
                u.moving = true;
            } else if (!rocks.empty()) {
                int ri = (static_cast<int>(simTime * 10.0f) + u.id) % static_cast<int>(rocks.size());
                glm::vec3 rp = rocks[ri].pos;
                u.targetPos = glm::vec3(rp.x + 2.4f, sampleTerrainHeight(rp.x + 2.4f, rp.z + 2.4f, tacticalBody), rp.z + 2.4f);
                u.moving = true;
            }
        }

        // LIBS laser sampling of nearby geological formations!
        if (!u.moving && u.libsCooldown <= 0.0f) {
            u.libsCooldown = 3.2f;
            int bestR = -1;
            float bestD = 9.5f;
            for (int i = 0; i < static_cast<int>(rocks.size()); ++i) {
                float d = glm::length(rocks[i].pos - u.pos);
                if (d < bestD && (!rocks[i].scanned || bestR < 0)) {
                    bestD = d;
                    bestR = i;
                }
            }
            if (bestR >= 0) {
                glm::vec3 mastOrigin = u.pos + glm::vec3(0.0f, 1.50f, 0.0f);
                glm::vec3 tgt = rocks[bestR].pos + glm::vec3(0.0f, 0.45f, 0.0f);
                u.yaw = std::atan2(-(tgt.x - u.pos.x), -(tgt.z - u.pos.z));
                beams.push_back({ mastOrigin, tgt, { 0.18f, 0.96f, 0.90f }, 0.25f });
                pendingSparks.push_back({ tgt, { 0.35f, 1.0f, 0.90f }, 5 });
                if (!rocks[bestR].scanned) {
                    rocks[bestR].scanned = true;
                    science += 4;
                    minerals += 3;
                    lastLog = u.name + " LIBS laser analyzed outcrop (+4 Sci, +3 Min).";
                }
            }
        }
        return;
    }

    // Astronaut autonomous field research assignment
    if (u.assignedSite < 0 || u.assignedSite >= static_cast<int>(sites.size()) || sites[u.assignedSite].scanned) {
        int pick = -1;
        float bestScore = 9999.0f;
        for (int i = 0; i < static_cast<int>(sites.size()); ++i) {
            if (sites[i].scanned) continue;
            bool taken = false;
            for (const auto& o : units) {
                if (o.id != u.id && o.alive && !o.isRover && o.assignedSite == i) { taken = true; break; }
            }
            float d = glm::length(sites[i].pos - u.pos) + (taken ? 30.0f : 0.0f);
            if (d < bestScore) { bestScore = d; pick = i; }
        }
        u.assignedSite = pick;
        if (pick >= 0 && u.aiTimer <= 0.0f) {
            const auto& rs = sites[pick];
            float angle = u.id * 1.4f;
            float standOff = (rs.kind == SiteKind::OceanBuoy) ? 8.0f : 2.6f;
            float tx = rs.pos.x + std::cos(angle) * standOff;
            float tz = (rs.kind == SiteKind::OceanBuoy) ? 3.8f : (rs.pos.z + std::sin(angle) * standOff);
            tx = std::clamp(tx, -arenaHalfSize, arenaHalfSize);
            tz = std::clamp(tz, -arenaHalfSize, arenaHalfSize);
            if (isHazardWaterOrLava(tx, tz, tacticalBody)) tz = std::max(tz, 4.0f);
            u.targetPos = glm::vec3(tx, sampleTerrainHeight(tx, tz, tacticalBody), tz);
            u.moving = true;
            u.aiTimer = 1.2f;
        }
    }
}

void GameState::updateTactical(float dt) {
    simTime += dt;

    for (auto& b : beams) b.ttl -= dt;
    beams.erase(std::remove_if(beams.begin(), beams.end(), [](const LaserBeam& b) { return b.ttl <= 0.0f; }), beams.end());

    if (evaScanActive > 0.0f) evaScanActive = std::max(0.0f, evaScanActive - dt);
    if (evaPulseCooldown > 0.0f) evaPulseCooldown = std::max(0.0f, evaPulseCooldown - dt);

    for (auto& u : units) {
        if (!u.alive) continue;
        u.energy = std::min(100.0f, u.energy + dt * 10.0f);
        if (u.fireCooldown > 0.0f) u.fireCooldown -= dt;

        bool isPossessed = (mode == GameMode::FirstPerson && u.id == selectedUnit);
        if (!isPossessed) {
            updateUnitAutonomy(u, dt);
        }

        if (!isPossessed && u.moving) {
            glm::vec3 diff = u.targetPos - u.pos;
            diff.y = 0.0f;
            float dist = glm::length(diff);
            if (dist < 0.30f) {
                u.moving = false;
                u.steerAngle *= 0.8f;
            } else {
                float desiredYaw = std::atan2(-diff.x, -diff.z);
                float yawDiff = wrapAngle(desiredYaw - u.yaw);
                float maxTurn = (u.isRover ? 3.2f : 7.5f) * dt;
                float turn = std::clamp(yawDiff, -maxTurn, maxTurn);
                u.yaw = wrapAngle(u.yaw + turn);
                u.steerAngle = std::clamp(yawDiff * 0.65f, -0.42f, 0.42f);

                float stepLen = std::min(dist, u.speed * dt);
                glm::vec3 dir = diff / dist;
                float nx = std::clamp(u.pos.x + dir.x * stepLen, -arenaHalfSize, arenaHalfSize);
                float nz = std::clamp(u.pos.z + dir.z * stepLen, -arenaHalfSize, arenaHalfSize);

                if (!isHazardWaterOrLava(nx, nz, tacticalBody)) {
                    u.pos.x = nx;
                    u.pos.z = nz;
                    u.walkPhase += dt * 10.0f;
                    u.wheelRot += stepLen / 0.24f;
                    stampUnitTrack(u);
                } else {
                    u.moving = false; // Stop cleanly at water/lava edge!
                    u.manualOrder = false;
                }
            }
        } else if (!isPossessed) {
            u.steerAngle *= std::max(0.0f, 1.0f - dt * 6.0f);
        }

        // Prevent stacking
        for (const auto& other : units) {
            if (other.id == u.id || !other.alive) continue;
            glm::vec2 sep(u.pos.x - other.pos.x, u.pos.z - other.pos.z);
            float minDist = (u.isRover || other.isRover) ? 1.75f : 1.25f;
            float d = glm::length(sep);
            if (d < minDist && d > 1e-4f) {
                glm::vec2 push = (sep / d) * ((minDist - d) * 0.5f);
                float nx = std::clamp(u.pos.x + push.x, -arenaHalfSize, arenaHalfSize);
                float nz = std::clamp(u.pos.z + push.y, -arenaHalfSize, arenaHalfSize);
                if (!isHazardWaterOrLava(nx, nz, tacticalBody)) {
                    u.pos.x = nx;
                    u.pos.z = nz;
                }
            }
        }

        u.pos.y = sampleTerrainHeight(u.pos.x, u.pos.z, tacticalBody);

        // Active scientific scanning with real laser-spectroscopy beam when near ResearchSite!
        for (auto& s : sites) {
            if (s.scanned) continue;
            float maxScanDist = (s.kind == SiteKind::OceanBuoy) ? 17.5f : 4.6f;
            float d = glm::length(glm::vec2(u.pos.x - s.pos.x, u.pos.z - s.pos.z));
            if (d < maxScanDist && !isPossessed) {
                if (!u.moving) {
                    u.yaw = std::atan2(-(s.pos.x - u.pos.x), -(s.pos.z - u.pos.z));
                }
                s.scanProgress += dt * 0.34f;
                if (u.libsCooldown <= 0.0f && !u.isRover) {
                    u.libsCooldown = 0.22f;
                    glm::vec3 hand = u.pos + glm::vec3(0.0f, 1.05f, 0.0f);
                    glm::vec3 tgt = s.pos + glm::vec3(0.0f, 0.85f, 0.0f);
                    beams.push_back({ hand, tgt, { 0.16f, 0.94f, 0.88f }, 0.14f });
                    pendingSparks.push_back({ tgt, { 0.25f, 1.0f, 0.88f }, 1 });
                }
                if (s.scanProgress >= 1.0f) {
                    s.scanned = true;
                    science += s.sciReward;
                    minerals += s.minReward;
                    pendingSparks.push_back({ s.pos + glm::vec3(0.0f, 1.2f, 0.0f), { 0.30f, 1.0f, 0.80f }, 14 });
                    lastLog = s.label + ": " + s.finding + " (+" + std::to_string(s.sciReward) + " Sci)";
                }
                break;
            }
        }

        if (!isPossessed && u.fireCooldown <= 0.0f) {
            int nearest = -1;
            float bestD = 16.0f;
            for (int i = 0; i < static_cast<int>(drones.size()); ++i) {
                if (!drones[i].alive) continue;
                float d = glm::length(drones[i].pos - u.pos);
                if (d < bestD) { bestD = d; nearest = i; }
            }
            if (nearest >= 0) {
                u.fireCooldown = 0.72f;
                auto& dr = drones[nearest];
                dr.hp -= 16.0f;
                beams.push_back({ u.pos + glm::vec3(0.0f, 1.15f, 0.0f), dr.pos, { 0.25f, 0.82f, 1.0f }, 0.16f });
                pendingSparks.push_back({ dr.pos, { 0.40f, 0.90f, 1.0f }, 6 });
                if (dr.hp <= 0.0f) {
                    dr.alive = false;
                    minerals += 12;
                    science += 8;
                    pendingSparks.push_back({ dr.pos, { 1.0f, 0.55f, 0.16f }, 18 });
                    if (aliveDroneCount() == 0) {
                        minerals += 25;
                        science += 15;
                        tacticalConflict = false;
                        lastLog = "All hostile drones neutralized! +25 Minerals, +15 Science bonus.";
                    }
                }
            }
        }
    }

    for (auto& d : drones) {
        if (!d.alive) continue;
        d.bobPhase += dt * 2.4f;
        if (d.fireCooldown > 0.0f) d.fireCooldown -= dt;

        int target = -1;
        float bestD = 999.0f;
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            if (!units[i].alive) continue;
            float dist = glm::length(glm::vec2(units[i].pos.x - d.pos.x, units[i].pos.z - d.pos.z));
            if (dist < bestD) { bestD = dist; target = i; }
        }
        if (target >= 0) {
            glm::vec3 toU = units[target].pos - d.pos;
            toU.y = 0.0f;
            float dist = glm::length(toU);
            if (dist > 8.0f) {
                d.pos.x += (toU.x / dist) * (3.4f * dt);
                d.pos.z += (toU.z / dist) * (3.4f * dt);
            }
            float ty = sampleTerrainHeight(d.pos.x, d.pos.z, tacticalBody);
            d.pos.y = ty + 1.65f + std::sin(d.bobPhase) * 0.25f;

            if (dist < 16.0f && d.fireCooldown <= 0.0f) {
                d.fireCooldown = 1.25f;
                units[target].hp -= 9.0f;
                beams.push_back({ d.pos, units[target].pos + glm::vec3(0.0f, 1.0f, 0.0f), { 1.0f, 0.24f, 0.18f }, 0.20f });
                pendingSparks.push_back({ units[target].pos + glm::vec3(0.0f, 1.0f, 0.0f), { 1.0f, 0.32f, 0.18f }, 5 });
                if (units[target].hp <= 0.0f) {
                    units[target].hp = 0.0f;
                    units[target].alive = false;
                    units[target].selected = false;
                    lastLog = units[target].name + " was disabled by drone fire!";
                    if (mode == GameMode::FirstPerson && selectedUnit == target) exitFirstPerson();
                }
            }
        }
    }
}

void GameState::handleStrategicClick(const Ray& ray) {
    int bestIdx = -1;
    float bestT = std::numeric_limits<float>::max();
    for (int i = 0; i < static_cast<int>(bodies.size()); ++i) {
        float t = 0.0f;
        float pickR = std::max(bodies[i].radius * 1.45f, 0.65f);
        if (intersectRaySphere(ray, bodies[i].worldPos, pickR, t) && t < bestT) {
            bestT = t;
            bestIdx = i;
        }
    }
    if (bestIdx >= 0) {
        selectedBody = bestIdx;
        lastLog = bodies[bestIdx].name + " selected — " + bodies[bestIdx].biome + ".";
    }
}

void GameState::handleTacticalLeftClick(const Ray& ray) {
    int bestIdx = -1;
    float bestT = std::numeric_limits<float>::max();
    for (int i = 0; i < static_cast<int>(units.size()); ++i) {
        if (!units[i].alive) continue;
        float t = 0.0f;
        glm::vec3 c = units[i].pos + glm::vec3(0.0f, 0.85f, 0.0f);
        if (intersectRaySphere(ray, c, 1.15f, t) && t < bestT) {
            bestT = t;
            bestIdx = i;
        }
    }
    if (bestIdx >= 0) {
        selectedUnit = bestIdx;
        for (auto& u : units) u.selected = (u.id == bestIdx);
        lastLog = "Selected " + units[bestIdx].name + ". Right-click target or press E for EVA.";
    }
}

void GameState::handleTacticalRightClick(const Ray& ray) {
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    auto& u = units[selectedUnit];

    for (auto& d : drones) {
        if (!d.alive) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, d.pos, d.radius * 1.45f, t)) {
            u.targetPos = glm::vec3(d.pos.x, sampleTerrainHeight(d.pos.x, d.pos.z, tacticalBody), d.pos.z);
            if (glm::length(glm::vec2(d.pos.x - u.pos.x, d.pos.z - u.pos.z)) > 10.0f) {
                u.moving = true;
                u.manualOrder = true;
            }
            if (u.fireCooldown <= 0.0f) {
                u.fireCooldown = 0.5f;
                d.hp -= 22.0f;
                beams.push_back({ u.pos + glm::vec3(0.0f, 1.15f, 0.0f), d.pos, { 0.30f, 0.88f, 1.0f }, 0.22f });
                pendingSparks.push_back({ d.pos, { 0.45f, 0.92f, 1.0f }, 8 });
                if (d.hp <= 0.0f) {
                    d.alive = false;
                    minerals += 12;
                    science += 8;
                    pendingSparks.push_back({ d.pos, { 1.0f, 0.55f, 0.16f }, 18 });
                    lastLog = "Drone destroyed!";
                }
            }
            return;
        }
    }

    for (auto& s : sites) {
        if (s.scanned) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, s.pos + glm::vec3(0.0f, 1.0f, 0.0f), s.radius * 1.6f, t)) {
            float tx = s.pos.x;
            float tz = (s.kind == SiteKind::OceanBuoy) ? 3.5f : (s.pos.z + 2.0f);
            if (isHazardWaterOrLava(tx, tz, tacticalBody)) tz = 4.0f;
            u.targetPos = glm::vec3(tx, sampleTerrainHeight(tx, tz, tacticalBody), tz);
            u.moving = true;
            u.manualOrder = true;
            u.assignedSite = s.id;
            lastLog = u.name + " moving to study " + s.label + ".";
            return;
        }
    }

    glm::vec3 hit(0.0f);
    if (intersectRayTerrain(ray, tacticalBody, hit)) {
        hit.x = std::clamp(hit.x, -arenaHalfSize, arenaHalfSize);
        hit.z = std::clamp(hit.z, -arenaHalfSize, arenaHalfSize);
        if (isHazardWaterOrLava(hit.x, hit.z, tacticalBody)) {
            lastLog = "Hazardous liquid terrain — stopping at shoreline!";
            return;
        }
        hit.y = sampleTerrainHeight(hit.x, hit.z, tacticalBody);
        u.targetPos = hit;
        u.moving = true;
        u.manualOrder = true;
    }
}

void GameState::updateEvaMovement(float dt, float forward, float right) {
    if (mode != GameMode::FirstPerson) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    auto& u = units[selectedUnit];

    u.yaw = evaYaw;
    u.steerAngle = std::clamp(-right * 0.35f, -0.40f, 0.40f);
    glm::vec3 fwd(-std::sin(evaYaw), 0.0f, -std::cos(evaYaw));
    glm::vec3 rgt(std::cos(evaYaw), 0.0f, -std::sin(evaYaw));
    glm::vec3 move = fwd * forward + rgt * right;
    if (glm::length(move) > 1e-4f) {
        float stepLen = u.speed * 1.25f * dt;
        move = glm::normalize(move) * stepLen;
        float nx = std::clamp(u.pos.x + move.x, -arenaHalfSize, arenaHalfSize);
        float nz = std::clamp(u.pos.z + move.z, -arenaHalfSize, arenaHalfSize);
        bool blocked = isHazardWaterOrLava(nx, nz, tacticalBody);
        if (!blocked) {
            for (const auto& r : rocks) {
                float rad = std::max(r.scale.x, r.scale.z) * 0.55f + 0.50f;
                if (glm::length(glm::vec2(nx - r.pos.x, nz - r.pos.z)) < rad) {
                    blocked = true;
                    break;
                }
            }
        }
        if (!blocked) {
            u.pos.x = nx;
            u.pos.z = nz;
            u.pos.y = sampleTerrainHeight(nx, nz, tacticalBody);
            u.targetPos = u.pos;
            u.walkPhase += dt * 10.0f;
            u.wheelRot += stepLen / 0.24f;
            stampUnitTrack(u);
        }
    }
}

void GameState::fireEvaScanner(float dt, const Ray& ray) {
    if (mode != GameMode::FirstPerson) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    evaScanActive = 0.12f;

    glm::vec3 beamEnd = ray.origin + ray.dir * 16.0f;
    glm::vec3 beamStart = ray.origin + glm::cross(ray.dir, glm::vec3(0, 1, 0)) * 0.25f - glm::vec3(0, 0.22f, 0);

    for (auto& s : sites) {
        if (s.scanned) continue;
        float t = 0.0f;
        float maxRange = (s.kind == SiteKind::OceanBuoy) ? 26.0f : 18.0f;
        if (intersectRaySphere(ray, s.pos + glm::vec3(0.0f, 1.15f, 0.0f), s.radius * 1.75f, t) && t < maxRange) {
            beamEnd = ray.origin + ray.dir * t;
            s.scanProgress += dt * 0.85f;
            pendingSparks.push_back({ beamEnd, { 0.25f, 1.0f, 0.86f }, 2 });
            if (s.scanProgress >= 1.0f) {
                s.scanned = true;
                science += s.sciReward + 10;
                minerals += s.minReward;
                pendingSparks.push_back({ beamEnd, { 0.30f, 1.0f, 0.80f }, 16 });
                lastLog = s.label + ": " + s.finding + " (+" + std::to_string(s.sciReward + 10) + " Sci)";
            }
            beams.push_back({ beamStart, beamEnd, { 0.15f, 0.96f, 0.86f }, 0.06f });
            return;
        }
    }

    for (auto& r : rocks) {
        if (r.scanned) continue;
        float t = 0.0f;
        glm::vec3 bmin = r.pos - glm::vec3(r.scale.x * 0.65f, 0.1f, r.scale.z * 0.65f);
        glm::vec3 bmax = r.pos + glm::vec3(r.scale.x * 0.65f, r.scale.y * 1.15f, r.scale.z * 0.65f);
        if (intersectRayAABB(ray, bmin, bmax, t) && t < 12.0f) {
            beamEnd = ray.origin + ray.dir * t;
            r.scanned = true;
            science += 6;
            minerals += 5;
            pendingSparks.push_back({ beamEnd, { 0.35f, 1.0f, 0.72f }, 10 });
            lastLog = "Sampled geological formation (+6 Science, +5 Minerals).";
            beams.push_back({ beamStart, beamEnd, { 0.35f, 1.0f, 0.65f }, 0.20f });
            return;
        }
    }

    beams.push_back({ beamStart, beamEnd, { 0.20f, 0.88f, 0.98f }, 0.05f });
}

void GameState::fireEvaPulse(const Ray& ray) {
    if (mode != GameMode::FirstPerson || evaPulseCooldown > 0.0f) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    auto& u = units[selectedUnit];
    if (u.energy < 12.0f) {
        lastLog = "Low suit energy!";
        return;
    }
    u.energy -= 12.0f;
    evaPulseCooldown = 0.28f;

    glm::vec3 beamStart = ray.origin + glm::cross(ray.dir, glm::vec3(0, 1, 0)) * 0.25f - glm::vec3(0, 0.22f, 0);
    glm::vec3 beamEnd = ray.origin + ray.dir * 30.0f;

    int hitIdx = -1;
    float bestT = 30.0f;
    for (int i = 0; i < static_cast<int>(drones.size()); ++i) {
        if (!drones[i].alive) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, drones[i].pos, drones[i].radius * 1.45f, t) && t < bestT) {
            bestT = t;
            hitIdx = i;
        }
    }
    if (hitIdx >= 0) {
        beamEnd = ray.origin + ray.dir * bestT;
        drones[hitIdx].hp -= 28.0f;
        pendingSparks.push_back({ beamEnd, { 1.0f, 0.58f, 0.16f }, 10 });
        if (drones[hitIdx].hp <= 0.0f) {
            drones[hitIdx].alive = false;
            minerals += 15;
            science += 10;
            pendingSparks.push_back({ beamEnd, { 1.0f, 0.40f, 0.12f }, 20 });
            lastLog = "Hostile drone disabled with Defense Pulse!";
            if (aliveDroneCount() == 0) {
                tacticalConflict = false;
                minerals += 25;
                science += 15;
                lastLog = "Perimeter cleared! +25 Minerals, +15 Science.";
            }
        }
    }
    beams.push_back({ beamStart, beamEnd, { 1.0f, 0.55f, 0.15f }, 0.14f });
}

float GameState::nearestSiteDistance() const {
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size())) return 0.0f;
    glm::vec3 up = units[selectedUnit].pos;
    float best = -1.0f;
    for (const auto& s : sites) {
        if (s.scanned) continue;
        float d = glm::length(glm::vec2(s.pos.x - up.x, s.pos.z - up.z));
        if (best < 0.0f || d < best) best = d;
    }
    return best;
}

glm::vec3 GameState::getEvaEyePos() const {
    if (selectedUnit >= 0 && selectedUnit < static_cast<int>(units.size())) {
        const auto& u = units[selectedUnit];
        float ty = sampleTerrainHeight(u.pos.x, u.pos.z, tacticalBody);
        float eyeH = u.isRover ? 1.52f : 1.58f;
        return glm::vec3(u.pos.x, ty + eyeH, u.pos.z);
    }
    return glm::vec3(0.0f, 1.58f, 16.0f);
}

glm::vec3 GameState::getEvaForward() const {
    float cp = std::cos(evaPitch);
    return glm::normalize(glm::vec3(-std::sin(evaYaw) * cp, std::sin(evaPitch), -std::cos(evaYaw) * cp));
}

glm::vec3 GameState::getCameraPos() const {
    if (mode == GameMode::FirstPerson) return getEvaEyePos();
    if (mode == GameMode::Strategic) {
        float cp = std::cos(stratPitch);
        return stratTarget + glm::vec3(
            std::sin(stratYaw) * cp * stratDist,
            std::sin(stratPitch) * stratDist,
            std::cos(stratYaw) * cp * stratDist);
    }
    float cp = std::cos(tacPitch);
    glm::vec3 eye = tacTarget + glm::vec3(
        std::sin(tacYaw) * cp * tacDist,
        std::sin(tacPitch) * tacDist,
        std::cos(tacYaw) * cp * tacDist);
    float groundY = sampleTerrainHeight(eye.x, eye.z, tacticalBody);
    eye.y = std::max(eye.y, groundY + 2.2f);
    return eye;
}

glm::mat4 GameState::getViewMatrix() const {
    glm::vec3 eye = getCameraPos();
    if (mode == GameMode::FirstPerson) {
        return glm::lookAt(eye, eye + getEvaForward(), glm::vec3(0.0f, 1.0f, 0.0f));
    }
    glm::vec3 tgt = (mode == GameMode::Strategic) ? stratTarget : tacTarget;
    return glm::lookAt(eye, tgt, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 GameState::getProjMatrix(float aspect) const {
    float fov = (mode == GameMode::FirstPerson) ? 68.0f : 48.0f;
    float znear = (mode == GameMode::FirstPerson) ? 0.14f : 0.45f;
    float zfar = (mode == GameMode::Strategic) ? 360.0f : 270.0f;
    glm::mat4 proj = glm::perspective(glm::radians(fov), std::max(aspect, 0.1f), znear, zfar);
    proj[1][1] *= -1.0f;
    return proj;
}

Ray GameState::screenToRay(float mx, float my, float width, float height) const {
    float aspect = width / std::max(height, 1.0f);
    float ndcX = (2.0f * mx) / std::max(width, 1.0f) - 1.0f;
    float ndcY = (2.0f * my) / std::max(height, 1.0f) - 1.0f;
    glm::mat4 invVP = glm::inverse(getProjMatrix(aspect) * getViewMatrix());
    glm::vec4 pNear = invVP * glm::vec4(ndcX, ndcY, 0.0f, 1.0f);
    glm::vec4 pFar = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
    pNear /= pNear.w;
    pFar /= pFar.w;
    return { glm::vec3(pNear), glm::normalize(glm::vec3(pFar - pNear)) };
}

} // namespace solar
