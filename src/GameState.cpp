#include "GameState.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace solar {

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

    // 0: Sun
    CelestialBody sun;
    sun.name = "Sol";
    sun.biome = "G-Type Star";
    sun.note = "System heart. Emits fierce solar wind and life-giving light.";
    sun.radius = 2.2f;
    sun.color = { 1.0f, 0.80f, 0.25f };
    sun.isSun = true;
    sun.landable = false;
    sun.state = BodyState::Scanned;
    bodies.push_back(sun);

    // 1: Mercury
    bodies.push_back({
        "Mercury", "Cratered Basalt",
        "Scorched, airless crust rich in heavy metals.",
        -1, 4.5f, 0.34f, 0.4f, 0.04f, 0.34f,
        { 0.65f, 0.62f, 0.58f }, { 0.38f, 0.36f, 0.34f }, { 0.03f, 0.03f, 0.04f }, { 0.9f, 0.5f, 0.2f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 20, 35, 45, {}
    });

    // 2: Venus
    bodies.push_back({
        "Venus", "Amber Sulfate",
        "Crushing golden haze concealing volcanic plains.",
        -1, 6.7f, 0.25f, 1.9f, 0.02f, 0.52f,
        { 0.88f, 0.68f, 0.36f }, { 0.62f, 0.43f, 0.20f }, { 0.22f, 0.14f, 0.05f }, { 0.4f, 0.9f, 0.3f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 30, 25, 50, {}
    });

    // 3: Earth (home outpost)
    bodies.push_back({
        "Earth", "Temperate Ocean",
        "Homeworld and primary deep-space expedition hub.",
        -1, 9.4f, 0.19f, 3.2f, 0.0f, 0.58f,
        { 0.24f, 0.56f, 0.88f }, { 0.24f, 0.45f, 0.26f }, { 0.12f, 0.24f, 0.42f }, { 0.5f, 0.9f, 0.4f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Outpost, false, 15, 15, 0, {}
    });

    // 4: Moon (orbits Earth #3)
    bodies.push_back({
        "Moon", "Lunar Regolith",
        "Quiet gray frontier. Ideal for first EVA surveys.",
        3, 1.15f, 0.85f, 0.8f, 0.08f, 0.18f,
        { 0.74f, 0.75f, 0.77f }, { 0.45f, 0.46f, 0.48f }, { 0.02f, 0.02f, 0.03f }, { 0.7f, 0.6f, 0.4f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 15, 15, 30, {}
    });

    // 5: Mars
    bodies.push_back({
        "Mars", "Rust Canyon",
        "Iron-oxide dunes hiding ancient sub-surface ice.",
        -1, 12.6f, 0.15f, 4.4f, 0.02f, 0.46f,
        { 0.82f, 0.36f, 0.22f }, { 0.58f, 0.24f, 0.14f }, { 0.22f, 0.09f, 0.06f }, { 0.6f, 0.7f, 0.5f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 30, 30, 40, {}
    });

    // 6: Jupiter
    bodies.push_back({
        "Jupiter", "Gas Giant Bands",
        "Colossal storm world; expeditions use sky-platforms.",
        -1, 19.6f, 0.09f, 0.9f, 0.01f, 1.38f,
        { 0.82f, 0.67f, 0.48f }, { 0.60f, 0.47f, 0.33f }, { 0.18f, 0.13f, 0.09f }, { 0.6f, 0.8f, 0.2f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 35, 30, 55, {}
    });

    // 7: Io (orbits Jupiter #6)
    bodies.push_back({
        "Io", "Volcanic Sulfur",
        "Tidally heated yellow plains erupting with minerals.",
        6, 2.05f, 0.72f, 2.2f, 0.05f, 0.22f,
        { 0.92f, 0.82f, 0.28f }, { 0.64f, 0.54f, 0.16f }, { 0.14f, 0.11f, 0.03f }, { 0.8f, 0.6f, 0.3f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 30, 40, 45, {}
    });

    // 8: Europa (orbits Jupiter #6)
    bodies.push_back({
        "Europa", "Fractured Ice",
        "Gleaming ice shell above a vast hidden ocean.",
        6, 2.95f, 0.48f, 4.9f, 0.04f, 0.24f,
        { 0.76f, 0.86f, 0.94f }, { 0.62f, 0.74f, 0.84f }, { 0.06f, 0.12f, 0.19f }, { 0.5f, 0.9f, 0.5f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 45, 25, 50, {}
    });

    // 9: Saturn
    bodies.push_back({
        "Saturn", "Ringed Gas Giant",
        "Pale gold giant ringed in crystalline water-ice.",
        -1, 26.8f, 0.065f, 2.6f, 0.02f, 1.15f,
        { 0.88f, 0.79f, 0.56f }, { 0.68f, 0.60f, 0.42f }, { 0.14f, 0.12f, 0.08f }, { 0.5f, 0.8f, 0.4f },
        true, 1.48f, 2.55f, { 0.84f, 0.76f, 0.58f }, false, true, BodyState::Unexplored, false, 40, 35, 60, {}
    });

    // 10: Uranus
    bodies.push_back({
        "Uranus", "Cyan Ice Giant",
        "Tilted methane world shrouded in pale blue frost.",
        -1, 33.4f, 0.045f, 5.1f, 0.03f, 0.80f,
        { 0.54f, 0.84f, 0.88f }, { 0.36f, 0.60f, 0.66f }, { 0.05f, 0.12f, 0.15f }, { 0.4f, 0.7f, 0.6f },
        true, 1.12f, 1.46f, { 0.62f, 0.78f, 0.82f }, false, true, BodyState::Unexplored, false, 45, 30, 60, {}
    });

    // 11: Neptune
    bodies.push_back({
        "Neptune", "Cobalt Storm",
        "Supersonic azure winds at the outer frontier.",
        -1, 38.8f, 0.035f, 1.3f, 0.02f, 0.76f,
        { 0.24f, 0.42f, 0.88f }, { 0.18f, 0.30f, 0.58f }, { 0.03f, 0.06f, 0.16f }, { 0.5f, 0.7f, 0.6f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 50, 35, 65, {}
    });

    // 12: Pluto
    bodies.push_back({
        "Pluto", "Nitrogen Frost",
        "Distant icy dwarf guarding deep-space relics.",
        -1, 44.0f, 0.026f, 3.8f, 0.14f, 0.28f,
        { 0.76f, 0.68f, 0.60f }, { 0.50f, 0.45f, 0.42f }, { 0.02f, 0.02f, 0.04f }, { 0.6f, 0.5f, 0.4f },
        false, 0.0f, 0.0f, {}, false, true, BodyState::Unexplored, false, 60, 45, 70, {}
    });

    selectedBody = 3; // Earth
    updateBodyPositions();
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

        // Passive outpost income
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

        // Ship transit
        if (ship.active && ship.targetIndex >= 0 && ship.targetIndex < static_cast<int>(bodies.size())) {
            ship.progress += (clampedDt * std::max(1, timeScale)) / ship.duration;
            glm::vec3 dst = bodies[ship.targetIndex].worldPos;
            float t = std::clamp(ship.progress, 0.0f, 1.0f);
            // Smooth arc above ecliptic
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
    for (const auto& b : bodies) {
        if (b.landable && b.state != BodyState::Unexplored) ++c;
    }
    return c;
}

int GameState::landableCount() const {
    int c = 0;
    for (const auto& b : bodies) {
        if (b.landable) ++c;
    }
    return c;
}

int GameState::outpostCount() const {
    int c = 0;
    for (const auto& b : bodies) {
        if (b.landable && b.state == BodyState::Outpost) ++c;
    }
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
    int best = 3; // Earth fallback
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
        lastLog = "Insufficient Fuel! Wait for outposts or press Emergency Refuel.";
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
        oss << "Scanned " << b.name << "! +" << b.scanRewardSci << " Science, +" << b.scanRewardMin << " Minerals.";
        lastLog = oss.str();

        // ~28% chance of pirate/rogue-drone encounter on arrival (never on Earth)
        std::uniform_real_distribution<float> chance(0.0f, 1.0f);
        if (idx != 3 && chance(rng) < 0.28f) {
            b.hasSignal = true;
            lastLog += " WARNING: Hostile drone signal detected! Engaging Tactical Mode.";
            launchTactical(idx, true);
        }
    } else {
        lastLog = "Exploration Ship reached " + b.name + ". Ready to Land & Explore.";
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
    lastLog = "Outpost constructed on " + b.name + "! Passive Fuel/Science/Minerals boosted.";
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
        bodyIdx = 5; // Mars
    }
    tacticalBody = bodyIdx;
    mode = GameMode::Tactical;
    tacticalConflict = withConflict;
    encounterBannerShown = withConflict;
    bodies[bodyIdx].hasSignal = false;

    std::mt19937 gen(static_cast<uint32_t>(bodyIdx * 977 + 1337));
    std::uniform_real_distribution<float> posD(-14.5f, 14.5f);
    std::uniform_real_distribution<float> scaleD(0.9f, 2.3f);
    std::uniform_real_distribution<float> yawD(0.0f, glm::two_pi<float>());

    // Friendly expedition team (4 units near south spawn)
    units.clear();
    const char* names[4] = { "Vanguard-1", "Surveyor-2", "GeoTech-3", "Rover-4" };
    for (int i = 0; i < 4; ++i) {
        Unit u;
        u.id = i;
        u.name = names[i];
        u.pos = glm::vec3(-4.5f + i * 3.0f, 0.0f, 11.5f);
        u.targetPos = u.pos;
        u.selected = (i == 0);
        units.push_back(u);
    }
    selectedUnit = 0;

    // Cover rocks & crater outcrops
    rocks.clear();
    for (int i = 0; i < 14; ++i) {
        glm::vec3 rp(posD(gen), 0.0f, posD(gen));
        // Keep spawn clear
        if (rp.z > 7.5f && std::abs(rp.x) < 7.5f) continue;
        CoverRock r;
        r.pos = rp;
        float s = scaleD(gen);
        r.scale = glm::vec3(s * 1.1f, s * 0.75f, s);
        r.yaw = yawD(gen);
        rocks.push_back(r);
    }

    // Golden Anomaly / Sample Beacons
    anomalies.clear();
    const char* aLabels[4] = { "Crystalline Core", "Thermal Vent", "Subsurface Relic", "Mineral Vein" };
    const glm::vec3 fixedOffsets[4] = {
        { -9.0f, 0.0f, 1.5f },
        { 8.5f, 0.0f, 2.5f },
        { -2.0f, 0.0f, -9.0f },
        { 10.0f, 0.0f, -10.5f }
    };
    for (int i = 0; i < 4; ++i) {
        AnomalyBeacon a;
        a.id = i;
        a.label = aLabels[i];
        a.pos = fixedOffsets[i] + glm::vec3((posD(gen) * 0.14f), 0.0f, (posD(gen) * 0.14f));
        a.sciReward = 20 + (i % 2) * 10;
        a.minReward = 15 + (i % 2) * 10;
        anomalies.push_back(a);
    }

    // Optional hostile drones
    drones.clear();
    if (withConflict) {
        spawnEncounterInTactical();
    } else {
        lastLog = "Peaceful landing on " + bodies[bodyIdx].name + ". Scan golden anomalies or press E for EVA.";
    }

    beams.clear();
    tacYaw = 0.45f;
    tacPitch = 0.85f;
    tacDist = 29.0f;
    tacTarget = glm::vec3(0.0f, 0.0f, 1.5f);
}

void GameState::spawnEncounterInTactical() {
    tacticalConflict = true;
    int startId = static_cast<int>(drones.size());
    const glm::vec3 spawns[3] = {
        { -10.5f, 1.4f, -11.5f },
        { 0.0f, 1.5f, -13.0f },
        { 10.5f, 1.4f, -9.5f }
    };
    for (int i = 0; i < 3; ++i) {
        HostileDrone d;
        d.id = startId + i;
        d.pos = spawns[i];
        d.homePos = spawns[i];
        d.hp = 60.0f;
        d.maxHp = 60.0f;
        d.bobPhase = i * 2.1f;
        d.fireCooldown = 0.8f + i * 0.35f;
        drones.push_back(d);
    }
    lastLog = "ALERT: Rogue pirate drones detected on " + bodies[tacticalBody].name + "!";
}

void GameState::returnToStrategic() {
    mode = GameMode::Strategic;
    beams.clear();
    lastLog = "Returned to Solar System Strategic View.";
}

void GameState::enterFirstPerson() {
    if (mode != GameMode::Tactical) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) {
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            if (units[i].alive) {
                selectedUnit = i;
                break;
            }
        }
    }
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    for (auto& u : units) u.selected = (u.id == selectedUnit);
    mode = GameMode::FirstPerson;
    evaYaw = 0.0f; // Looking toward -Z (into the arena)
    evaPitch = -0.05f;
    lastLog = "EVA active (" + units[selectedUnit].name + "). LMB: Scanner | RMB/F: Pulse | E/Tab: Tactical";
}

void GameState::exitFirstPerson() {
    if (mode != GameMode::FirstPerson) return;
    mode = GameMode::Tactical;
    evaScanActive = 0.0f;
    lastLog = "Returned to Tactical Command on " + bodies[tacticalBody].name + ".";
}

void GameState::updateTactical(float dt) {
    simTime += dt;

    // Fade laser/scanner beams
    for (auto& b : beams) b.ttl -= dt;
    beams.erase(std::remove_if(beams.begin(), beams.end(), [](const LaserBeam& b) { return b.ttl <= 0.0f; }), beams.end());

    if (evaScanActive > 0.0f) evaScanActive = std::max(0.0f, evaScanActive - dt);
    if (evaPulseCooldown > 0.0f) evaPulseCooldown = std::max(0.0f, evaPulseCooldown - dt);

    // Friendly units update
    for (auto& u : units) {
        if (!u.alive) continue;
        u.energy = std::min(100.0f, u.energy + dt * 10.0f);
        if (u.fireCooldown > 0.0f) u.fireCooldown -= dt;

        // Skip auto-movement for currently possessed unit in EVA
        bool isPossessed = (mode == GameMode::FirstPerson && u.id == selectedUnit);
        if (!isPossessed && u.moving) {
            glm::vec3 diff = u.targetPos - u.pos;
            diff.y = 0.0f;
            float dist = glm::length(diff);
            if (dist < 0.25f) {
                u.moving = false;
            } else {
                glm::vec3 step = (diff / dist) * std::min(dist, u.speed * dt);
                u.pos += step;
                u.pos.x = std::clamp(u.pos.x, -arenaHalfSize, arenaHalfSize);
                u.pos.z = std::clamp(u.pos.z, -arenaHalfSize, arenaHalfSize);
            }
        }

        // Auto-scan nearby anomaly beacons
        for (auto& a : anomalies) {
            if (a.scanned) continue;
            float d = glm::length(glm::vec2(u.pos.x - a.pos.x, u.pos.z - a.pos.z));
            if (d < 3.4f && !isPossessed) {
                a.scanProgress += dt * 0.55f;
                if (a.scanProgress >= 1.0f) {
                    a.scanned = true;
                    science += a.sciReward;
                    minerals += a.minReward;
                    lastLog = "Anomaly scanned: " + a.label + " (+" + std::to_string(a.sciReward) + " Sci, +" + std::to_string(a.minReward) + " Min)";
                }
            }
        }

        // Auto-defend against nearby hostiles (if not possessed in EVA)
        if (!isPossessed && u.fireCooldown <= 0.0f) {
            int nearest = -1;
            float bestD = 14.5f;
            for (int i = 0; i < static_cast<int>(drones.size()); ++i) {
                if (!drones[i].alive) continue;
                float d = glm::length(drones[i].pos - u.pos);
                if (d < bestD) {
                    bestD = d;
                    nearest = i;
                }
            }
            if (nearest >= 0) {
                u.fireCooldown = 0.72f;
                auto& dr = drones[nearest];
                dr.hp -= 16.0f;
                beams.push_back({ u.pos + glm::vec3(0.0f, 1.15f, 0.0f), dr.pos, { 0.25f, 0.75f, 1.0f }, 0.16f });
                if (dr.hp <= 0.0f) {
                    dr.alive = false;
                    minerals += 12;
                    science += 8;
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

    // Hostile drones AI
    for (auto& d : drones) {
        if (!d.alive) continue;
        d.bobPhase += dt * 2.4f;
        d.pos.y = 1.4f + std::sin(d.bobPhase) * 0.22f;
        if (d.fireCooldown > 0.0f) d.fireCooldown -= dt;

        // Target nearest alive blue unit
        int target = -1;
        float bestD = 999.0f;
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            if (!units[i].alive) continue;
            float dist = glm::length(glm::vec2(units[i].pos.x - d.pos.x, units[i].pos.z - d.pos.z));
            if (dist < bestD) {
                bestD = dist;
                target = i;
            }
        }
        if (target >= 0) {
            glm::vec3 toU = units[target].pos - d.pos;
            toU.y = 0.0f;
            float dist = glm::length(toU);
            if (dist > 7.5f) {
                d.pos += (toU / dist) * (3.2f * dt);
            }
            if (dist < 15.0f && d.fireCooldown <= 0.0f) {
                d.fireCooldown = 1.25f;
                units[target].hp -= 9.0f;
                beams.push_back({ d.pos, units[target].pos + glm::vec3(0.0f, 1.0f, 0.0f), { 1.0f, 0.22f, 0.18f }, 0.20f });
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
        if (intersectRaySphere(ray, c, 0.9f, t) && t < bestT) {
            bestT = t;
            bestIdx = i;
        }
    }
    if (bestIdx >= 0) {
        selectedUnit = bestIdx;
        for (auto& u : units) u.selected = (u.id == bestIdx);
        lastLog = "Selected " + units[bestIdx].name + ". Right-click ground/anomaly/drone or press E for EVA.";
    }
}

void GameState::handleTacticalRightClick(const Ray& ray) {
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    auto& u = units[selectedUnit];

    // Check hostile drone focus-fire
    for (auto& d : drones) {
        if (!d.alive) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, d.pos, d.radius * 1.4f, t)) {
            u.targetPos = d.pos;
            u.targetPos.y = 0.0f;
            if (glm::length(glm::vec2(d.pos.x - u.pos.x, d.pos.z - u.pos.z)) > 9.0f) {
                u.moving = true;
            }
            // Immediate tactical shot if ready
            if (u.fireCooldown <= 0.0f) {
                u.fireCooldown = 0.5f;
                d.hp -= 22.0f;
                beams.push_back({ u.pos + glm::vec3(0.0f, 1.15f, 0.0f), d.pos, { 0.3f, 0.85f, 1.0f }, 0.22f });
                if (d.hp <= 0.0f) {
                    d.alive = false;
                    minerals += 12;
                    science += 8;
                    lastLog = "Drone destroyed!";
                }
            }
            return;
        }
    }

    // Check anomaly beacon
    for (auto& a : anomalies) {
        if (a.scanned) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, a.pos + glm::vec3(0.0f, 0.8f, 0.0f), a.radius * 1.5f, t)) {
            u.targetPos = glm::vec3(a.pos.x, 0.0f, a.pos.z + 1.4f);
            u.moving = true;
            lastLog = u.name + " moving to scan " + a.label + ".";
            return;
        }
    }

    // Ground move
    glm::vec3 hit(0.0f);
    if (intersectRayPlaneY(ray, 0.0f, hit)) {
        hit.x = std::clamp(hit.x, -arenaHalfSize, arenaHalfSize);
        hit.z = std::clamp(hit.z, -arenaHalfSize, arenaHalfSize);
        u.targetPos = glm::vec3(hit.x, 0.0f, hit.z);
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
        move = glm::normalize(move) * (u.speed * 1.15f * dt);
        glm::vec3 next = u.pos + move;
        next.x = std::clamp(next.x, -arenaHalfSize, arenaHalfSize);
        next.z = std::clamp(next.z, -arenaHalfSize, arenaHalfSize);
        // Simple rock collision push-out
        bool blocked = false;
        for (const auto& r : rocks) {
            float rad = std::max(r.scale.x, r.scale.z) * 0.55f + 0.45f;
            if (glm::length(glm::vec2(next.x - r.pos.x, next.z - r.pos.z)) < rad) {
                blocked = true;
                break;
            }
        }
        if (!blocked) {
            u.pos = next;
            u.targetPos = next;
        }
    }
}

void GameState::fireEvaScanner(float dt, const Ray& ray) {
    if (mode != GameMode::FirstPerson) return;
    if (selectedUnit < 0 || selectedUnit >= static_cast<int>(units.size()) || !units[selectedUnit].alive) return;
    auto& u = units[selectedUnit];
    evaScanActive = 0.12f;

    glm::vec3 beamEnd = ray.origin + ray.dir * 12.0f;
    glm::vec3 beamStart = ray.origin + glm::cross(ray.dir, glm::vec3(0, 1, 0)) * 0.25f - glm::vec3(0, 0.22f, 0);

    // Scan anomaly beacon
    for (auto& a : anomalies) {
        if (a.scanned) continue;
        float t = 0.0f;
        if (intersectRaySphere(ray, a.pos + glm::vec3(0.0f, 1.0f, 0.0f), a.radius * 1.6f, t) && t < 16.0f) {
            beamEnd = ray.origin + ray.dir * t;
            a.scanProgress += dt * 0.85f;
            if (a.scanProgress >= 1.0f) {
                a.scanned = true;
                science += a.sciReward + 10;
                minerals += a.minReward;
                lastLog = "EVA Scan complete: " + a.label + " (+" + std::to_string(a.sciReward + 10) + " Sci bonus!)";
            }
            beams.push_back({ beamStart, beamEnd, { 0.15f, 0.95f, 0.85f }, 0.06f });
            return;
        }
    }

    // Scan rock outcrop up close for extra Science/Data
    for (auto& r : rocks) {
        if (r.scanned) continue;
        float t = 0.0f;
        glm::vec3 bmin = r.pos - glm::vec3(r.scale.x * 0.6f, 0.0f, r.scale.z * 0.6f);
        glm::vec3 bmax = r.pos + glm::vec3(r.scale.x * 0.6f, r.scale.y * 1.1f, r.scale.z * 0.6f);
        if (intersectRayAABB(ray, bmin, bmax, t) && t < 11.0f) {
            beamEnd = ray.origin + ray.dir * t;
            r.scanned = true;
            science += 6;
            minerals += 5;
            lastLog = "Sampled geological formation (+6 Science, +5 Minerals).";
            beams.push_back({ beamStart, beamEnd, { 0.35f, 1.0f, 0.65f }, 0.2f });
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
    glm::vec3 beamEnd = ray.origin + ray.dir * 28.0f;

    int hitIdx = -1;
    float bestT = 28.0f;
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
        if (drones[hitIdx].hp <= 0.0f) {
            drones[hitIdx].alive = false;
            minerals += 15;
            science += 10;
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
        return units[selectedUnit].pos + glm::vec3(0.0f, 1.48f, 0.0f);
    }
    return glm::vec3(0.0f, 1.48f, 10.0f);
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
    return tacTarget + glm::vec3(
        std::sin(tacYaw) * cp * tacDist,
        std::sin(tacPitch) * tacDist,
        std::cos(tacYaw) * cp * tacDist);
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
    float znear = (mode == GameMode::FirstPerson) ? 0.12f : 0.4f;
    float zfar = (mode == GameMode::Strategic) ? 320.0f : 160.0f;
    glm::mat4 proj = glm::perspective(glm::radians(fov), std::max(aspect, 0.1f), znear, zfar);
    proj[1][1] *= -1.0f; // Vulkan NDC Y-flip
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
