#pragma once

#include "vulkanexamplebase.h"
#include "GameState.h"
#include "Geometry.hpp"

#include <array>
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
    glm::mat4 view;         // 0..63
    glm::mat4 proj;         // 64..127
    glm::vec4 lightDir;     // 128..143 (w = 1 Strategic, 0 Surface/EVA)
    glm::vec4 fogColor;     // 144..159 (w = fog density)
    glm::vec4 params;       // 160..175 (x=simTime, y=planetSeed, z=focusX, w=focusZ)
    glm::vec4 params2;      // 176..191 (x=showTacGrid, y=glowScale, z=gasGiant, w=graphicsPreset)
    glm::vec4 anomalyPos[4];// 192..255 (xyz=pos, w=intensity)
};

struct SolarPushConstants {
    glm::mat4 model;
    glm::vec4 color;
};
static_assert(sizeof(SolarPushConstants) <= 128, "Push constant must be <= 128 bytes for Vulkan 1.0");

struct Particle {
    glm::vec3 pos{ 0.0f };
    glm::vec3 vel{ 0.0f };
    float life = 0.0f;
    float maxLife = 1.0f;
    float size = 0.2f;
    int group = 0; // 0 = warm (amber/gold/dust), 1 = cool (cyan/ice/exhaust)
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

    // Vulkan 1.0 resources
    std::array<vks::Buffer, maxConcurrentFrames> uniformBuffers{};
    std::array<VkDescriptorSet, maxConcurrentFrames> descriptorSets{};
    VkDescriptorSetLayout descriptorSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout pipelineLayout{ VK_NULL_HANDLE };
    VkPipeline triPipeline{ VK_NULL_HANDLE };
    VkPipeline alphaPipeline{ VK_NULL_HANDLE };
    VkPipeline additivePipeline{ VK_NULL_HANDLE };
    VkPipeline linePipeline{ VK_NULL_HANDLE };

    // Procedural meshes
    GpuMesh meshSphere;
    GpuMesh meshVisor;
    GpuMesh meshCube;
    GpuMesh meshOcta;
    GpuMesh meshCylinder;
    GpuMesh meshBoulderA;
    GpuMesh meshBoulderB;
    GpuMesh meshSpire;
    GpuMesh meshTerrain;
    GpuMesh meshCloudSea;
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

    // Dynamic batched billboard particle buffers (2 draw calls: warm + cool)
    static constexpr uint32_t kMaxParticles = 320;
    std::vector<Particle> particles;
    float spawnTimer = 0.0f;
    vks::Buffer particleVB{};
    vks::Buffer particleIB{};
    uint32_t warmIndexCount = 0;
    uint32_t coolIndexOffset = 0;
    uint32_t coolIndexCount = 0;
    std::vector<solar::Vertex> scratchVerts;
    std::vector<uint32_t> scratchIndices;
    std::mt19937 pRng{ 99123u };

    // Input tracking
    bool prevLeftDown = false;
    bool prevRightDown = false;
    glm::vec2 leftPressPos{ 0.0f };
    glm::vec2 rightPressPos{ 0.0f };
    glm::vec2 lastMousePos{ 0.0f };
    bool mouseInitialized = false;
    bool leftDragging = false;
    bool rightDragging = false;

    GpuMesh uploadMesh(const solar::MeshData& data);
    void createMeshes();
    void rebuildTerrainMesh();
    void createParticleBuffers();
    void updateParticles(float dt);
    void createUniformBuffers();
    void setupDescriptors();
    void createPipelines();
    void applySciFiTheme();
    void updateUniforms();
    float glowScale() const;
    void drawMesh(VkCommandBuffer cmd, const GpuMesh& mesh, const glm::mat4& model, const glm::vec4& color);
    void drawLineSeg(VkCommandBuffer cmd, const glm::vec3& a, const glm::vec3& b, const glm::vec3& color);
    void drawContactShadow(VkCommandBuffer cmd, const glm::vec3& pos, float radius);
    void drawAstronaut(VkCommandBuffer cmd, const solar::Unit& u);
    void drawRover(VkCommandBuffer cmd, const solar::Unit& u);
    void drawPlatformStructure(VkCommandBuffer cmd, const solar::CelestialBody& body);
    void drawParticles(VkCommandBuffer cmd);
    void buildCommandBuffer(VkCommandBuffer cmd);
    void renderStrategic(VkCommandBuffer cmd);
    void renderTacticalOrEva(VkCommandBuffer cmd);
    void processInput(float dt);
};
