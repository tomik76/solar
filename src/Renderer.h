#pragma once

#include "vulkanexamplebase.h"
#include "GameState.h"
#include "Geometry.hpp"

#include <array>
#include <random>
#include <vector>

struct GpuMesh {
    vks::Buffer vertexBuffer{};
    vks::Buffer indexBuffer{};
    uint32_t indexCount = 0;

    void destroy() {
        vertexBuffer.destroy();
        indexBuffer.destroy();
        indexCount = 0;
    }
};

struct SolarUBO {
    glm::mat4 view;
    glm::mat4 proj;
    glm::mat4 lightSpaceVP;
    glm::vec4 lightDir;     // xyz = dir toward light, w = 1 Strategic / 0 Surface
    glm::vec4 fogColor;     // rgb = fog color, w = fog density
    glm::vec4 params;       // x=simTime, y=planetSeed, z=focusX, w=focusZ
    glm::vec4 params2;      // x=showTacGrid, y=glowScale, z=lightningFlash, w=graphicsPreset
    glm::vec4 spotPos;      // xyz=EVA/Rover lamp pos, w=intensity (0 if off)
    glm::vec4 spotDir;      // xyz=lamp dir, w=cosCutoff
    glm::vec4 anomalyPos[4];// xyz=site pos, w=active glow power
};

struct SolarPushConstants {
    glm::mat4 model;
    glm::vec4 color;
    glm::vec4 matParams; // x=texLayer (<0 untextured), y=uvScale, z=roughness, w=renderClass
};
static_assert(sizeof(SolarPushConstants) <= 128, "Push constant must be <= 128 bytes for Vulkan 1.0");

struct Particle {
    glm::vec3 pos{ 0.0f };
    glm::vec3 vel{ 0.0f };
    float life = 0.0f;
    float maxLife = 1.0f;
    float size = 0.2f;
    int group = 0;
};

class SolarSystemApp : public VulkanExampleBase {
public:
    SolarSystemApp();
    ~SolarSystemApp() override;

    void prepare() override;
    void render() override;
    void keyPressed(uint32_t key) override;
    void mouseMoved(double x, double y, bool& handled) override;
    void OnUpdateUIOverlay(vks::UIOverlay* overlay) override;
#if defined(_WIN32)
    void OnHandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) override;
#endif

private:
    solar::GameState game;

    std::array<vks::Buffer, maxConcurrentFrames> uniformBuffers{};
    std::array<VkDescriptorSet, maxConcurrentFrames> descriptorSets{};
    VkDescriptorSetLayout descriptorSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout pipelineLayout{ VK_NULL_HANDLE };
    VkPipeline triPipeline{ VK_NULL_HANDLE };
    VkPipeline alphaPipeline{ VK_NULL_HANDLE };
    VkPipeline additivePipeline{ VK_NULL_HANDLE };
    VkPipeline linePipeline{ VK_NULL_HANDLE };

    VkImage albedoImage{ VK_NULL_HANDLE };
    VkDeviceMemory albedoMemory{ VK_NULL_HANDLE };
    VkImageView albedoView{ VK_NULL_HANDLE };
    VkImage normalImage{ VK_NULL_HANDLE };
    VkDeviceMemory normalMemory{ VK_NULL_HANDLE };
    VkImageView normalView{ VK_NULL_HANDLE };
    VkSampler texSampler{ VK_NULL_HANDLE };

    // Focused 2048x2048 Shadow Map (crisp zero-staircase shadows)
    static constexpr uint32_t kShadowRes = 2048;
    VkFormat shadowFormat{ VK_FORMAT_D32_SFLOAT };
    VkImage shadowImage{ VK_NULL_HANDLE };
    VkDeviceMemory shadowMemory{ VK_NULL_HANDLE };
    VkImageView shadowView{ VK_NULL_HANDLE };
    VkSampler shadowSampler{ VK_NULL_HANDLE };
    VkRenderPass shadowRenderPass{ VK_NULL_HANDLE };
    VkFramebuffer shadowFramebuffer{ VK_NULL_HANDLE };
    VkPipeline shadowPipeline{ VK_NULL_HANDLE };
    glm::mat4 currentLightSpaceVP{ 1.0f };

    GpuMesh meshSphere;
    GpuMesh meshVisor;
    GpuMesh meshCube;
    GpuMesh meshOcta;
    GpuMesh meshCylinder;
    GpuMesh meshCone;
    GpuMesh meshPlumeCone;
    GpuMesh meshBoulderA;
    GpuMesh meshBoulderB;
    GpuMesh meshSpire;
    GpuMesh meshArch;
    GpuMesh meshTerrain;
    GpuMesh meshCloudSea;
    GpuMesh meshLiquidSea;
    GpuMesh meshShadowQuad;
    GpuMesh meshSaturnRing;
    GpuMesh meshUranusRing;
    GpuMesh meshSelRing;
    GpuMesh meshBelt;
    GpuMesh meshStarsWhite;
    GpuMesh meshStarsBlue;
    GpuMesh meshStarsAmber;
    GpuMesh meshCircleLine;
    GpuMesh meshUnitLine;

    static constexpr uint32_t kMaxParticles = 520;
    static constexpr uint32_t kMaxTracks = 1100;
    std::vector<Particle> particles;
    float spawnTimer = 0.0f;
    std::array<vks::Buffer, maxConcurrentFrames> particleVB{};
    std::array<vks::Buffer, maxConcurrentFrames> particleIB{};
    uint32_t warmIndexCount = 0;
    uint32_t coolIndexOffset = 0;
    uint32_t coolIndexCount = 0;
    std::vector<solar::Vertex> scratchVerts;
    std::vector<uint32_t> scratchIndices;
    std::mt19937 pRng{ 99123u };

    std::array<vks::Buffer, maxConcurrentFrames> trackVB{};
    std::array<vks::Buffer, maxConcurrentFrames> trackIB{};
    uint32_t trackIndexCount = 0;
    std::vector<solar::Vertex> trackScratchVerts;
    std::vector<uint32_t> trackScratchIndices;

    bool prevLeftDown = false;
    bool prevRightDown = false;
    glm::vec2 leftPressPos{ 0.0f };
    glm::vec2 rightPressPos{ 0.0f };
    glm::vec2 lastMousePos{ 0.0f };
    bool mouseInitialized = false;
    bool leftDragging = false;
    bool rightDragging = false;

    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;
    uint32_t findGraphicsQueueFamily() const;
    GpuMesh uploadMesh(const solar::MeshData& data);
    void createTextureArrays();
    void createShadowResources();
    void createMeshes();
    void rebuildTerrainMesh();
    void createParticleBuffers();
    void createTrackBuffers();
    void updateParticles(float dt);
    void updateTrackBuffers();
    void createUniformBuffers();
    void setupDescriptors();
    void createPipelines();
    void applySciFiTheme();
    void updateUniforms();
    float glowScale() const;
    void drawMesh(VkCommandBuffer cmd, const GpuMesh& mesh, const glm::mat4& model, const glm::vec4& color,
                  const glm::vec4& matParams = glm::vec4(-1.0f, 1.0f, 0.72f, 0.0f));
    void drawLineSeg(VkCommandBuffer cmd, const glm::vec3& a, const glm::vec3& b, const glm::vec3& color);
    void drawContactShadow(VkCommandBuffer cmd, const glm::vec3& pos, float radius);
    void drawAstronaut(VkCommandBuffer cmd, const solar::Unit& u);
    void drawRover(VkCommandBuffer cmd, const solar::Unit& u);
    void drawResearchSite(VkCommandBuffer cmd, const solar::ResearchSite& s, bool shadowPass);
    void drawPlatformStructure(VkCommandBuffer cmd, const solar::CelestialBody& body);
    void drawWorldLandmarks(VkCommandBuffer cmd, const solar::CelestialBody& body, bool shadowPass);
    void drawTracks(VkCommandBuffer cmd);
    void drawParticles(VkCommandBuffer cmd);
    void renderShadowPass(VkCommandBuffer cmd);
    void buildCommandBuffer(VkCommandBuffer cmd);
    void renderStrategic(VkCommandBuffer cmd);
    void renderTacticalOrEva(VkCommandBuffer cmd);
    void processInput(float dt);
};
