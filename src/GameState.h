#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace solar {

enum class GameMode {
    Strategic = 0,
    Tactical = 1,
    FirstPerson = 2
};

enum class BodyState {
    Unexplored = 0,
    Scanned = 1,
    Outpost = 2
};

struct CelestialBody {
    std::string name;
    std::string biome;
    std::string note;
    int parentIndex = -1; // -1 = orbits Sun
    float orbitRadius = 0.0f;
    float orbitSpeed = 0.0f;
    float orbitAngle = 0.0f;
    float orbitInclination = 0.0f; // radians
    float radius = 1.0f;
    glm::vec3 color{ 1.0f };
    glm::vec3 terrainColor{ 0.4f };
    glm::vec3 skyColor{ 0.04f, 0.05f, 0.08f };
    glm::vec3 lightDir{ 0.6f, 0.8f, 0.4f };
    bool hasRing = false;
    float ringInner = 1.3f;
    float ringOuter = 2.1f;
    glm::vec3 ringColor{ 0.8f, 0.72f, 0.56f };
    bool isSun = false;
    bool landable = true;
    BodyState state = BodyState::Unexplored;
    bool hasSignal = false; // Pending hostile pirate/drone encounter
    int scanRewardSci = 25;
    int scanRewardMin = 20;
    int outpostCostMin = 40;
    glm::vec3 worldPos{ 0.0f };
};

struct ShipTransit {
    bool active = false;
    int fromIndex = -1;
    int targetIndex = -1;
    float progress = 0.0f;
    float duration = 2.5f;
    glm::vec3 pos{ 0.0f };
    glm::vec3 startPos{ 0.0f };
};

struct Unit {
    int id = 0;
    std::string name;
    glm::vec3 pos{ 0.0f };
    glm::vec3 targetPos{ 0.0f };
    bool moving = false;
    bool selected = false;
    bool alive = true;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float energy = 100.0f;
    float speed = 6.2f;
    float radius = 0.55f;
    float fireCooldown = 0.0f;
    float scanTargetId = -1.0f;
};

struct HostileDrone {
    int id = 0;
    glm::vec3 pos{ 0.0f };
    glm::vec3 homePos{ 0.0f };
    bool alive = true;
    float hp = 60.0f;
    float maxHp = 60.0f;
    float radius = 0.65f;
    float fireCooldown = 0.8f;
    float bobPhase = 0.0f;
};

struct AnomalyBeacon {
    int id = 0;
    std::string label;
    glm::vec3 pos{ 0.0f };
    bool scanned = false;
    float scanProgress = 0.0f; // 0..1
    int sciReward = 25;
    int minReward = 15;
    float radius = 0.85f;
};

struct CoverRock {
    glm::vec3 pos{ 0.0f };
    glm::vec3 scale{ 1.0f };
    float yaw = 0.0f;
    bool scanned = false;
};

struct LaserBeam {
    glm::vec3 start{ 0.0f };
    glm::vec3 end{ 0.0f };
    glm::vec3 color{ 1.0f };
    float ttl = 0.0f;
};

struct Ray {
    glm::vec3 origin{ 0.0f };
    glm::vec3 dir{ 0.0f, 0.0f, -1.0f };
};

bool intersectRaySphere(const Ray& ray, const glm::vec3& center, float radius, float& outT);
bool intersectRayAABB(const Ray& ray, const glm::vec3& bmin, const glm::vec3& bmax, float& outT);
bool intersectRayPlaneY(const Ray& ray, float planeY, glm::vec3& outHit);

class GameState {
public:
    GameMode mode = GameMode::Strategic;
    std::vector<CelestialBody> bodies;
    int selectedBody = 3; // Earth
    int tacticalBody = 4; // Mars default fallback
    int timeScale = 1;    // 0 = pause, 1 = 1x, 5 = 5x
    float simTime = 0.0f;

    // Resources
    int science = 20;
    int fuel = 120;
    int minerals = 60;
    float passiveTimer = 0.0f;

    ShipTransit ship;
    std::string lastLog = "Select any world to inspect and dispatch your Exploration Ship.";

    // Tactical / EVA state
    std::vector<Unit> units;
    std::vector<HostileDrone> drones;
    std::vector<AnomalyBeacon> anomalies;
    std::vector<CoverRock> rocks;
    std::vector<LaserBeam> beams;
    int selectedUnit = 0;
    bool tacticalConflict = false;
    bool encounterBannerShown = false;
    float arenaHalfSize = 19.0f;

    // FPS EVA state
    float evaYaw = 0.0f;   // radians
    float evaPitch = 0.0f; // radians
    float evaScanActive = 0.0f;
    float evaPulseCooldown = 0.0f;

    // Strategic camera params
    float stratYaw = 0.65f;
    float stratPitch = 0.58f;
    float stratDist = 56.0f;
    glm::vec3 stratTarget{ 0.0f, 0.0f, 0.0f };

    // Tactical camera params
    float tacYaw = 0.45f;
    float tacPitch = 0.85f;
    float tacDist = 30.0f;
    glm::vec3 tacTarget{ 0.0f, 0.0f, 0.0f };

    // Helpers
    GameState();
    void initSolarSystem();
    void update(float dt);
    void updateBodyPositions();

    int discoveredCount() const;
    int landableCount() const;
    int outpostCount() const;
    int aliveUnitCount() const;
    int aliveDroneCount() const;
    int scannedAnomalyCount() const;

    int fuelCostTo(int targetIdx) const;
    int nearestOutpostTo(int targetIdx) const;
    bool dispatchShip(int targetIdx);
    bool buildOutpost(int bodyIdx);
    void triggerSignalEncounter(int bodyIdx);
    void launchTactical(int bodyIdx, bool withConflict);
    void returnToStrategic();
    void enterFirstPerson();
    void exitFirstPerson();
    void spawnEncounterInTactical();

    void handleStrategicClick(const Ray& ray);
    void handleTacticalLeftClick(const Ray& ray);
    void handleTacticalRightClick(const Ray& ray);

    void updateEvaMovement(float dt, float forward, float right);
    void fireEvaScanner(float dt, const Ray& ray);
    void fireEvaPulse(const Ray& ray);
    float nearestAnomalyDistance() const;

    glm::vec3 getEvaEyePos() const;
    glm::vec3 getEvaForward() const;
    glm::vec3 getCameraPos() const;
    glm::mat4 getViewMatrix() const;
    glm::mat4 getProjMatrix(float aspect) const;
    Ray screenToRay(float mx, float my, float width, float height) const;

private:
    std::mt19937 rng{ 20260719u };
    void onShipArrived();
    void updateTactical(float dt);
};

} // namespace solar
