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

enum class SiteKind {
    CoreDrill = 0,
    SeismicArray = 1,
    AtmoMast = 2,
    OceanBuoy = 3,
    GeoOutcrop = 4
};

struct CelestialBody {
    std::string name;
    std::string biome;
    std::string note;
    int parentIndex = -1;
    float orbitRadius = 0.0f;
    float orbitSpeed = 0.0f;
    float orbitAngle = 0.0f;
    float orbitInclination = 0.0f;
    float auDistance = 1.0f;
    float radius = 1.0f;
    glm::vec3 color{ 1.0f };
    glm::vec3 terrainColor{ 0.4f };
    glm::vec3 skyColor{ 0.04f, 0.05f, 0.08f };
    glm::vec3 horizonColor{ 0.14f, 0.18f, 0.28f };
    glm::vec3 atmoColor{ 0.45f, 0.72f, 1.0f };
    glm::vec3 lightDir{ 0.6f, 0.8f, 0.4f };
    int globeTexLayer = 3;
    int terrainTexLayer = 15;
    bool hasRing = false;
    float ringInner = 1.3f;
    float ringOuter = 2.1f;
    glm::vec3 ringColor{ 0.8f, 0.72f, 0.56f };
    bool isSun = false;
    bool isGasGiant = false;
    bool isVenusAerostat = false;
    bool landable = true;
    BodyState state = BodyState::Unexplored;
    bool hasSignal = false;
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
    float yaw = 0.0f;
    float wheelRot = 0.0f;
    float steerAngle = 0.0f;
    glm::vec3 lastTrackPos{ 0.0f };
    bool leftStep = false;
    bool moving = false;
    bool selected = false;
    bool alive = true;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float energy = 100.0f;
    float speed = 6.2f;
    float radius = 0.60f;
    float fireCooldown = 0.0f;
    float walkPhase = 0.0f;
    bool isRover = false;

    // Autonomous exploration AI
    int assignedSite = -1;
    bool manualOrder = false;
    float aiTimer = 0.0f;
    float libsCooldown = 1.5f;
};

struct TrackMark {
    glm::vec3 pos{ 0.0f };
    glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
    float yaw = 0.0f;
    float halfWidth = 0.16f;
    float halfLength = 0.30f;
    bool isBoot = false;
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

struct ResearchSite {
    int id = 0;
    std::string label;
    std::string finding;
    SiteKind kind = SiteKind::CoreDrill;
    glm::vec3 pos{ 0.0f };
    bool scanned = false;
    float scanProgress = 0.0f;
    int sciReward = 25;
    int minReward = 15;
    float radius = 1.05f;
};

struct CoverRock {
    glm::vec3 pos{ 0.0f };
    glm::vec3 scale{ 1.0f };
    float yaw = 0.0f;
    int variant = 0;
    bool scanned = false;
};

struct LaserBeam {
    glm::vec3 start{ 0.0f };
    glm::vec3 end{ 0.0f };
    glm::vec3 color{ 1.0f };
    float ttl = 0.0f;
};

struct SparkEvent {
    glm::vec3 pos{ 0.0f };
    glm::vec3 color{ 1.0f };
    int count = 6;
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
    int selectedBody = 4; // Moon ready from Earth Launch Hub
    int tacticalBody = 4;
    int timeScale = 1;
    float simTime = 0.0f;
    int graphicsPreset = 2; // 0=LOW, 1=MED, 2=HIGH

    int science = 20;
    int fuel = 120;
    int minerals = 60;
    float passiveTimer = 0.0f;

    ShipTransit ship;
    std::string lastLog = "Earth Hub ready. Dispatch to Moon, Mars, Titan, Europa, Pluto or Charon!";

    std::vector<Unit> units;
    std::vector<HostileDrone> drones;
    std::vector<ResearchSite> sites;
    std::vector<CoverRock> rocks;
    std::vector<TrackMark> tracks;
    std::vector<LaserBeam> beams;
    std::vector<SparkEvent> pendingSparks;
    int selectedUnit = 0;
    bool tacticalConflict = false;
    bool terrainDirty = true;
    bool tracksDirty = false;
    float arenaHalfSize = 40.0f;

    float evaYaw = 0.0f;
    float evaPitch = 0.0f;
    float evaScanActive = 0.0f;
    float evaPulseCooldown = 0.0f;
    bool evaFlashlight = true;

    float stratYaw = 0.65f;
    float stratPitch = 0.56f;
    float stratDist = 58.0f;
    glm::vec3 stratTarget{ 0.0f, 0.0f, 0.0f };

    float tacYaw = 0.45f;
    float tacPitch = 0.62f;
    float tacDist = 38.0f;
    glm::vec3 tacTarget{ 0.0f, 0.0f, 0.0f };

    GameState();
    void initSolarSystem();
    void update(float dt);
    void updateBodyPositions();
    void cycleGraphicsPreset();
    const char* graphicsPresetName() const;

    float sampleTerrainHeight(float x, float z, int bodyIdx) const;
    glm::vec3 sampleTerrainNormal(float x, float z, int bodyIdx) const;
    bool isHazardWaterOrLava(float x, float z, int bodyIdx) const;
    bool intersectRayTerrain(const Ray& ray, int bodyIdx, glm::vec3& outHit) const;

    int discoveredCount() const;
    int landableCount() const;
    int outpostCount() const;
    int aliveUnitCount() const;
    int aliveDroneCount() const;
    int scannedSiteCount() const;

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
    float nearestSiteDistance() const;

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
    void updateUnitAutonomy(Unit& u, float dt);
    void stampUnitTrack(Unit& u);
};

} // namespace solar
