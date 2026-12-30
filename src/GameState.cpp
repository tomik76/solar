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
    bodies.reserve(14);

    auto makeB = [](const char* name, const char* biome, const char* note,
                    int parent, float orbR, float orbSpd, float orbAng, float incl, float rad,
                    glm::vec3 col, glm::vec3 terr, glm::vec3 sky, glm::vec3 hor, glm::vec3 atmo,
                    glm::vec3 ldir, float matId, bool gas,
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
        b.radius = rad;
        b.color = col;
        b.terrainColor = terr;
        b.skyColor = sky;
        b.horizonColor = hor;
        b.atmoColor = atmo;
        b.lightDir = ldir;
        b.matId = matId;
        b.hasRing = hasRing;
        b.ringInner = rIn;
        b.ringOuter = rOut;
        b.ringColor = rCol;
        b.isSun = (matId == 2.0f);
        b.isGasGiant = gas;
        b.landable = !b.isSun;
        b.state = st;
        b.scanRewardSci = sci;
        b.scanRewardMin = min;
        b.outpostCostMin = opCost;
        return b;
    };

    bodies.push_back(makeB(
        "Sol", "G-Type Star", "System heart. Boiling plasma sphere driving solar weather.",
        -1, 0.0f, 0.0f, 0.0f, 0.0f, 2.25f,
        { 1.0f, 0.80f, 0.25f }, { 0.8f, 0.6f, 0.2f }, { 0.02f, 0.02f, 0.03f }, { 0.08f, 0.05f, 0.02f }, { 1.0f, 0.66f, 0.22f },
        { 0.0f, 1.0f, 0.0f }, 2.0f, false, false, 0.0f, 0.0f, {}, 0, 0, 0, BodyState::Scanned));

    bodies.push_back(makeB(
        "Mercury", "Cratered Basalt", "Scorched airless crust rich in heavy iron deposits.",
        -1, 4.6f, 0.34f, 0.4f, 0.04f, 0.34f,
        { 0.66f, 0.63f, 0.59f }, { 0.44f, 0.41f, 0.38f }, { 0.02f, 0.02f, 0.04f }, { 0.24f, 0.21f, 0.19f }, { 0.72f, 0.68f, 0.62f },
        { 0.85f, 0.42f, 0.26f }, 3.0f, false, false, 0.0f, 0.0f, {}, 20, 35, 45));

    bodies.push_back(makeB(
        "Venus", "Amber Sulfate", "Dense golden cloud decks over ancient volcanic plains.",
        -1, 6.8f, 0.25f, 1.9f, 0.02f, 0.54f,
        { 0.90f, 0.70f, 0.36f }, { 0.66f, 0.46f, 0.22f }, { 0.34f, 0.20f, 0.08f }, { 0.82f, 0.56f, 0.26f }, { 1.0f, 0.78f, 0.36f },
        { 0.42f, 0.68f, 0.58f }, 7.0f, false, false, 0.0f, 0.0f, {}, 30, 25, 50));

    bodies.push_back(makeB(
        "Earth", "Temperate Ocean", "Homeworld and primary deep-space expedition hub.",
        -1, 9.6f, 0.19f, 3.2f, 0.0f, 0.60f,
        { 0.24f, 0.56f, 0.88f }, { 0.26f, 0.46f, 0.28f }, { 0.10f, 0.28f, 0.62f }, { 0.58f, 0.76f, 0.90f }, { 0.32f, 0.68f, 1.0f },
        { 0.52f, 0.66f, 0.54f }, 4.0f, false, false, 0.0f, 0.0f, {}, 15, 15, 0, BodyState::Outpost));

    bodies.push_back(makeB(
        "Moon", "Lunar Regolith", "Quiet cratered frontier with Earth looming overhead.",
        3, 1.25f, 0.82f, 0.8f, 0.08f, 0.19f,
        { 0.76f, 0.77f, 0.80f }, { 0.48f, 0.50f, 0.53f }, { 0.006f, 0.009f, 0.022f }, { 0.055f, 0.068f, 0.105f }, { 0.72f, 0.76f, 0.84f },
        { 0.72f, 0.52f, 0.45f }, 3.0f, false, false, 0.0f, 0.0f, {}, 15, 15, 30));

    bodies.push_back(makeB(
        "Mars", "Rust Canyon", "Iron-oxide dunes hiding ancient subsurface ice.",
        -1, 12.8f, 0.15f, 4.4f, 0.02f, 0.48f,
        { 0.84f, 0.38f, 0.22f }, { 0.62f, 0.27f, 0.15f }, { 0.26f, 0.12f, 0.08f }, { 0.74f, 0.40f, 0.26f }, { 0.94f, 0.52f, 0.32f },
        { 0.58f, 0.55f, 0.60f }, 3.0f, false, false, 0.0f, 0.0f, {}, 30, 30, 40));

    bodies.push_back(makeB(
        "Jupiter", "Upper-Atmosphere Research Platform", "Colossal banded giant; teams deploy on orbital sky-decks.",
        -1, 19.8f, 0.09f, 0.9f, 0.01f, 1.40f,
        { 0.84f, 0.68f, 0.48f }, { 0.22f, 0.25f, 0.30f }, { 0.32f, 0.20f, 0.12f }, { 0.78f, 0.58f, 0.38f }, { 0.95f, 0.78f, 0.56f },
        { 0.62f, 0.48f, 0.62f }, 5.0f, true, false, 0.0f, 0.0f, {}, 35, 30, 55));

    bodies.push_back(makeB(
        "Io", "Volcanic Sulfur", "Tidally heated sulfur plains under Jupiter's giant bands.",
        6, 2.15f, 0.70f, 2.2f, 0.05f, 0.23f,
        { 0.92f, 0.82f, 0.28f }, { 0.68f, 0.56f, 0.18f }, { 0.14f, 0.09f, 0.03f }, { 0.54f, 0.38f, 0.16f }, { 0.98f, 0.82f, 0.34f },
        { 0.75f, 0.48f, 0.46f }, 3.0f, false, false, 0.0f, 0.0f, {}, 30, 40, 45));

    bodies.push_back(makeB(
        "Europa", "Fractured Ice", "Gleaming ice shell above a vast subsurface ocean.",
        6, 3.05f, 0.48f, 4.9f, 0.04f, 0.25f,
        { 0.78f, 0.88f, 0.96f }, { 0.68f, 0.80f, 0.90f }, { 0.03f, 0.08f, 0.18f }, { 0.38f, 0.54f, 0.70f }, { 0.62f, 0.86f, 1.0f },
        { 0.48f, 0.58f, 0.66f }, 6.0f, false, false, 0.0f, 0.0f, {}, 45, 25, 50));

    bodies.push_back(makeB(
        "Saturn", "Upper-Atmosphere Research Platform", "Pale gold giant ringed in crystalline ice arcs.",
        -1, 27.0f, 0.065f, 2.6f, 0.02f, 1.18f,
        { 0.88f, 0.80f, 0.56f }, { 0.20f, 0.24f, 0.29f }, { 0.28f, 0.24f, 0.16f }, { 0.76f, 0.66f, 0.46f }, { 0.96f, 0.86f, 0.62f },
        { 0.55f, 0.50f, 0.66f }, 5.0f, true, true, 1.48f, 2.55f, { 0.86f, 0.78f, 0.60f }, 40, 35, 60));

    bodies.push_back(makeB(
        "Uranus", "Upper-Atmosphere Research Platform", "Tilted cyan ice giant with delicate pale rings.",
        -1, 33.6f, 0.045f, 5.1f, 0.03f, 0.82f,
        { 0.54f, 0.84f, 0.88f }, { 0.18f, 0.24f, 0.30f }, { 0.08f, 0.22f, 0.28f }, { 0.36f, 0.68f, 0.74f }, { 0.54f, 0.90f, 0.96f },
        { 0.44f, 0.56f, 0.70f }, 5.0f, true, true, 1.12f, 1.46f, { 0.64f, 0.84f, 0.88f }, 45, 30, 60));

    bodies.push_back(makeB(
        "Neptune", "Upper-Atmosphere Research Platform", "Supersonic azure storm world at the outer frontier.",
        -1, 39.0f, 0.035f, 1.3f, 0.02f, 0.78f,
        { 0.24f, 0.44f, 0.90f }, { 0.16f, 0.22f, 0.30f }, { 0.04f, 0.10f, 0.28f }, { 0.24f, 0.42f, 0.76f }, { 0.34f, 0.58f, 1.0f },
        { 0.48f, 0.52f, 0.70f }, 5.0f, true, false, 0.0f, 0.0f, {}, 50, 35, 65));

    bodies.push_back(makeB(
        "Pluto", "Nitrogen Frost", "Distant icy dwarf guarding silent deep-space relics.",
        -1, 44.2f, 0.026f, 3.8f, 0.14f, 0.29f,
        { 0.76f, 0.68f, 0.60f }, { 0.54f, 0.48f, 0.44f }, { 0.01f, 0.02f, 0.05f }, { 0.18f, 0.16f, 0.22f }, { 0.70f, 0.68f, 0.78f },
        { 0.60f, 0.42f, 0.68f }, 3.0f, false, false, 0.0f, 0.0f, {}, 60, 45, 70));

    selectedBody = 3;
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
    if (b.isGasGiant) {
        return 0.0f; // Elevated flat research deck above the cloud sea
    }

    float seed = static_cast<float>(bodyIdx + 1) * 7.3f;
    float baseAmp = (bodyIdx == 8) ? 2.4f : (bodyIdx == 5) ? 4.4f : (bodyIdx == 3) ? 3.2f : 3.6f;

    float h = fbm2(x * 0.022f, z * 0.022f, seed) * baseAmp * 1.4f
            + fbm2(x * 0.068f, z * 0.068f, seed + 19.1f) * (baseAmp * 0.45f);

    // Subtle playable crater flatness right under spawn
    float spawnD = glm::length(glm::vec2(x, z - 12.0f));
    float spawnFlat = std::clamp((spawnD - 6.0f) / 10.0f, 0.0f, 1.0f);
    h *= 0.25f + 0.75f * spawnFlat;

    // 10 deterministic rimmed impact craters
    for (int i = 0; i < 10; ++i) {
        float fi = static_cast<float>(i);
        float cx = (hash21(fi, 1.7f, seed) - 0.5f) * 140.0f;
        float cz = (hash21(fi, 4.3f, seed) - 0.5f) * 140.0f;
        float cr = 7.5f + hash21(fi, 9.1f, seed) * 14.0f;
        float cd = 1.0f + hash21(fi, 12.5f, seed) * 2.1f;
        if (glm::length(glm::vec2(cx, cz - 12.0f)) < cr + 7.0f) continue;
        float d = glm::length(glm::vec2(x - cx, z - cz));
        h += craterProfile(d, cr, cd);
    }

    // Distant surrounding ridges rising gracefully beyond playable basin
    float r = std::sqrt(x * x + z * z);
    float rimT = std::clamp((r - 44.0f) / 56.0f, 0.0f, 1.0f);
    float ridgeNoise = std::abs(fbm2(x * 0.032f, z * 0.032f, seed + 41.2f)) * 2.2f + 0.5f;
    h += rimT * rimT * (14.0f * ridgeNoise + 6.0f);

    return h;
}

glm::vec3 GameState::sampleTerrainNormal(float x, float z, int bodyIdx) const {
    const float eps = 0.65f;
    float hL = sampleTerrainHeight(x - eps, z, bodyIdx);
    float hR = sampleTerrainHeight(x + eps, z, bodyIdx);
    float hD = sampleTerrainHeight(x, z - eps, bodyIdx);
    float hU = sampleTerrainHeight(x, z + eps, bodyIdx);
    return glm::normalize(glm::vec3(hL - hR, 2.0f * eps, hD - hU));
}

bool GameState::intersectRayTerrain(const Ray& ray, int bodyIdx, glm::vec3& outHit) const {
    if (bodyIdx >= 0 && bodyIdx < static_cast<int>(bodies.size()) && bodies[bodyIdx].isGasGiant) {
        return intersectRayPlaneY(ray, 0.0f, outHit);
    }
    const float maxDist = 140.0f;
    const float step = 2.0f;
    float prevT = 0.0f;
    float prevDiff = ray.origin.y - sampleTerrainHeight(ray.origin.x, ray.origin.z, bodyIdx);

    for (float t = step; t <= maxDist; t += step) {
        glm::vec3 p = ray.origin + ray.dir * t;
        float diff = p.y - sampleTerrainHeight(p.x, p.z, bodyIdx);
        if (diff <= 0.0f && prevDiff >= 0.0f) {
            float lo = prevT;
            float hi = t;
            for (int i = 0; i < 7; ++i) {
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
            if (!b.isSun) {
                b.orbitAngle += b.orbitSpeed * scaled * 0.65f;
            }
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
    for (const auto& b : bodies) if (b.landable && b.state == BodyState::Outpost) ++c;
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

int GameState::scannedAnomalyCount() const {
    int c = 0;
    for (const auto& a : anomalies) if (a.scanned) ++c;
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
        lastLog = "Cannot land an exploration vessel on this object.";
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
        if (idx != 3 && chance(rng) < 0.28f) {
            b.hasSignal = true;
            lastLog += " Hostile signal detected — engaging Tactical Mode.";
            launchTactical(idx, true);
        }
    } else {
        lastLog = "Ship reached " + b.name + ". Ready to Land & Explore.";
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
        bodyIdx = (selectedBody >= 0 && bodies[selectedBody].landable) ? selectedBody : 5;
    }
    bodies[bodyIdx].hasSignal = true;
    if (bodies[bodyIdx].state == BodyState::Unexplored) {
        bodies[bodyIdx].state = BodyState::Scanned;
    }
    launchTactical(bodyIdx, true);
}

void GameState::launchTactical(int bodyIdx, bool withConflict) {
    if (bodyIdx < 0 || bodyIdx >= static_cast<int>(bodies.size()) || !bodies[bodyIdx].landable) {
        bodyIdx = 5;
    }
    tacticalBody = bodyIdx;
    terrainDirty = true;
    mode = GameMode::Tactical;
    tacticalConflict = withConflict;
    encounterBannerShown = withConflict;
    bodies[bodyIdx].hasSignal = false;
    arenaHalfSize = bodies[bodyIdx].isGasGiant ? 21.0f : 38.0f;

    std::mt19937 gen(static_cast<uint32_t>(bodyIdx * 977 + 1337));
    float spread = bodies[bodyIdx].isGasGiant ? 17.5f : 30.0f;
    std::uniform_real_distribution<float> posD(-spread, spread);
    std::uniform_real_distribution<float> scaleD(0.95f, 2.55f);
    std::uniform_real_distribution<float> yawD(0.0f, glm::two_pi<float>());
    std::uniform_int_distribution<int> varD(0, 2);

    // Friendly expedition team (snapped to heightfield)
    units.clear();
    const char* names[4] = { "Vanguard-1", "Surveyor-2", "GeoTech-3", "Rover-4" };
    for (int i = 0; i < 4; ++i) {
        Unit u;
        u.id = i;
        u.name = names[i];
        float ux = -4.5f + static_cast<float>(i) * 3.0f;
        float uz = 12.0f;
        u.pos = glm::vec3(ux, sampleTerrainHeight(ux, uz, bodyIdx), uz);
        u.targetPos = u.pos;
        u.selected = (i == 0);
        u.isRover = (i == 3);
        units.push_back(u);
    }
    selectedUnit = 0;

    // Golden Anomaly Beacons FIRST (snapped to heightfield)
    anomalies.clear();
    const char* aLabels[4] = { "Crystalline Core", "Thermal Vent", "Subsurface Relic", "Mineral Vein" };
    const float sc = bodies[bodyIdx].isGasGiant ? 0.72f : 1.0f;
    const glm::vec2 fixedOffsets[4] = {
        { -13.0f * sc,   1.5f * sc },
        {  12.5f * sc,   2.5f * sc },
        {  -4.0f * sc, -13.5f * sc },
        {  14.0f * sc, -15.0f * sc }
    };
    for (int i = 0; i < 4; ++i) {
        AnomalyBeacon a;
        a.id = i;
        a.label = aLabels[i];
        float ax = fixedOffsets[i].x + posD(gen) * 0.08f;
        float az = fixedOffsets[i].y + posD(gen) * 0.08f;
        a.pos = glm::vec3(ax, sampleTerrainHeight(ax, az, bodyIdx), az);
        a.sciReward = 20 + (i % 2) * 10;
        a.minReward = 15 + (i % 2) * 10;
        anomalies.push_back(a);
    }

    // Organic boulders/spires (or sci-fi props on gas-giant deck) with strict clearance
    rocks.clear();
    int rockTarget = bodies[bodyIdx].isGasGiant ? 8 : 26;
    for (int attempt = 0; attempt < 180 && static_cast<int>(rocks.size()) < rockTarget; ++attempt) {
        float rx = posD(gen);
        float rz = posD(gen);
        if (rz > 6.5f && std::abs(rx) < 9.5f) continue;

        bool blocked = false;
        for (const auto& a : anomalies) {
            if (glm::length(glm::vec2(rx - a.pos.x, rz - a.pos.z)) < 5.2f) {
                blocked = true;
                break;
            }
        }
        if (blocked) continue;
        for (const auto& o : rocks) {
            if (glm::length(glm::vec2(rx - o.pos.x, rz - o.pos.z)) < 3.4f) {
                blocked = true;
                break;
            }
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
                + bodies[bodyIdx].name + ". Scan anomalies or press E for EVA.";
    }

    beams.clear();
    pendingSparks.clear();
    tacYaw = 0.45f;
    tacPitch = 0.66f;
    tacDist = bodies[bodyIdx].isGasGiant ? 32.0f : 38.0f;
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
    evaYaw = 0.0f;
    evaPitch = -0.04f;
    lastLog = "EVA active (" + units[selectedUnit].name + "). LMB: Scanner | RMB/F: Pulse | Esc/E/Tab: Tactical";
}

void GameState::exitFirstPerson() {
    if (mode != GameMode::FirstPerson) return;
    mode = GameMode::Tactical;
    evaScanActive = 0.0f;
    lastLog = "Returned to Tactical Command on " + bodies[tacticalBody].name + ".";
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
        if (!isPossessed && u.moving) {
            glm::vec3 diff = u.targetPos - u.pos;
            diff.y = 0.0f;
            float dist = glm::length(diff);
            if (dist < 0.25f) {
                u.moving = false;
            } else {
                glm::vec3 step = (diff / dist) * std::min(dist, u.speed * dt);
                u.pos.x = std::clamp(u.pos.x + step.x, -arenaHalfSize, arenaHalfSize);
                u.pos.z = std::clamp(u.pos.z + step.z, -arenaHalfSize, arenaHalfSize);
                u.walkPhase += dt * 10.0f;
            }
        }
        // Always snap cleanly to procedural terrain height
        u.pos.y = sampleTerrainHeight(u.pos.x, u.pos.z, tacticalBody);

        for (auto& a : anomalies) {
            if (a.scanned) continue;
            float d = glm::length(glm::vec2(u.pos.x - a.pos.x, u.pos.z - a.pos.z));
            if (d < 3.6f && !isPossessed) {
                a.scanProgress += dt * 0.55f;
                if (a.scanProgress >= 1.0f) {
                    a.scanned = true;
                    science += a.sciReward;
                    minerals += a.minReward;
                    pendingSparks.push_back({ a.pos + glm::vec3(0.0f, 1.4f, 0.0f), { 1.0f, 0.88f, 0.26f }, 16 });
                    lastLog = "Anomaly scanned: " + a.label + " (+" + std::to_string(a.sciReward) + " Sci, +" + std::to_string(a.minReward) + " Min)";
                }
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
                    if (mode == GameMode::FirstPerson && selectedUnit == target) {
                        exitFirstPerson();
                    }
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
        if (intersectRaySphere(ray, c, 0.95f, t) && t < bestT) {
            bestT = t;
            bestIdx = i;
        }
    }
    if (bestIdx >= 0) {
        selectedUnit = bestIdx;
        for (auto& u : units) u.selected = (u.id == bestIdx);
        lastLog = "Selected " + units[bestIdx].name + ". Right-click terrain/anomaly/drone or press E for EVA.";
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
            if (glm::length(glm::vec2(d.pos.x - u.pos.x, d.pos.z - u.pos.z)) > 10.0f) u.moving = true;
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

    for (auto& a : anomalies) {
        if (a.scanned) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, a.pos + glm::vec3(0.0f, 1.0f, 0.0f), a.radius * 1.6f, t)) {
            float tx = a.pos.x;
            float tz = a.pos.z + 1.8f;
            u.targetPos = glm::vec3(tx, sampleTerrainHeight(tx, tz, tacticalBody), tz);
            u.moving = true;
            lastLog = u.name + " moving to scan " + a.label + ".";
            return;
        }
    }

    glm::vec3 hit(0.0f);
    if (intersectRayTerrain(ray, tacticalBody, hit)) {
        hit.x = std::clamp(hit.x, -arenaHalfSize, arenaHalfSize);
        hit.z = std::clamp(hit.z, -arenaHalfSize, arenaHalfSize);
        hit.y = sampleTerrainHeight(hit.x, hit.z, tacticalBody);
        u.targetPos = hit;
        u.moving = true;
    }
}

void GameState::updateEvaMovement(float dt, float forward, float right) {
    if (mode != GameMode::FirstPerson) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    auto& u = units[selectedUnit];

    glm::vec3 fwd(-std::sin(evaYaw), 0.0f, -std::cos(evaYaw));
    glm::vec3 rgt(std::cos(evaYaw), 0.0f, -std::sin(evaYaw));
    glm::vec3 move = fwd * forward + rgt * right;
    if (glm::length(move) > 1e-4f) {
        move = glm::normalize(move) * (u.speed * 1.25f * dt);
        float nx = std::clamp(u.pos.x + move.x, -arenaHalfSize, arenaHalfSize);
        float nz = std::clamp(u.pos.z + move.z, -arenaHalfSize, arenaHalfSize);
        bool blocked = false;
        for (const auto& r : rocks) {
            float rad = std::max(r.scale.x, r.scale.z) * 0.55f + 0.50f;
            if (glm::length(glm::vec2(nx - r.pos.x, nz - r.pos.z)) < rad) {
                blocked = true;
                break;
            }
        }
        if (!blocked) {
            u.pos.x = nx;
            u.pos.z = nz;
            u.pos.y = sampleTerrainHeight(nx, nz, tacticalBody);
            u.targetPos = u.pos;
            u.walkPhase += dt * 10.0f;
        }
    }
}

void GameState::fireEvaScanner(float dt, const Ray& ray) {
    if (mode != GameMode::FirstPerson) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    evaScanActive = 0.12f;

    glm::vec3 beamEnd = ray.origin + ray.dir * 13.0f;
    glm::vec3 beamStart = ray.origin + glm::cross(ray.dir, glm::vec3(0, 1, 0)) * 0.25f - glm::vec3(0, 0.22f, 0);

    for (auto& a : anomalies) {
        if (a.scanned) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, a.pos + glm::vec3(0.0f, 1.15f, 0.0f), a.radius * 1.65f, t) && t < 18.0f) {
            beamEnd = ray.origin + ray.dir * t;
            a.scanProgress += dt * 0.85f;
            pendingSparks.push_back({ beamEnd, { 0.25f, 1.0f, 0.86f }, 2 });
            if (a.scanProgress >= 1.0f) {
                a.scanned = true;
                science += a.sciReward + 10;
                minerals += a.minReward;
                pendingSparks.push_back({ beamEnd, { 1.0f, 0.88f, 0.26f }, 16 });
                lastLog = "EVA Scan complete: " + a.label + " (+" + std::to_string(a.sciReward + 10) + " Sci bonus!)";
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

float GameState::nearestAnomalyDistance() const {
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size())) return 0.0f;
    glm::vec3 up = units[selectedUnit].pos;
    float best = -1.0f;
    for (const auto& a : anomalies) {
        if (a.scanned) continue;
        float d = glm::length(glm::vec2(a.pos.x - up.x, a.pos.z - up.z));
        if (best < 0.0f || d < best) best = d;
    }
    return best;
}

glm::vec3 GameState::getEvaEyePos() const {
    if (selectedUnit >= 0 && selectedUnit < static_cast<int>(units.size())) {
        const auto& u = units[selectedUnit];
        float ty = sampleTerrainHeight(u.pos.x, u.pos.z, tacticalBody);
        return glm::vec3(u.pos.x, ty + 1.56f, u.pos.z);
    }
    return glm::vec3(0.0f, 1.56f, 12.0f);
}

glm::vec3 GameState::getEvaForward() const {
    float cp = std::cos(evaPitch);
    return glm::normalize(glm::vec3(-std::sin(evaYaw) * cp, std::sin(evaPitch), -std::cos(evaYaw) * cp));
}

glm::vec3 GameState::getCameraPos() const {
    if (mode == GameMode::FirstPerson) {
        return getEvaEyePos();
    }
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
    float zfar = (mode == GameMode::Strategic) ? 360.0f : 260.0f;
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
