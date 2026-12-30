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
    glm::mat4 view;
    glm::mat4 proj;
    glm::vec4 lightDir; // w > 0.5 => point light at origin (Strategic)
};

struct SolarPushConstants {
    glm::mat4 model;
    glm::vec4 color; // a < 0 => unlit/emissive (alpha 1.0)
};
static_assert(sizeof(SolarPushConstants) <= 128, "Push constant must be <= 128 bytes for Vulkan 1.0");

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
    VkPipeline linePipeline{ VK_NULL_HANDLE };

    // Procedural meshes
    GpuMesh meshSphere;
    GpuMesh meshCube;
    GpuMesh meshCylinder;
    GpuMesh meshRock;
    GpuMesh meshSaturnRing;
    GpuMesh meshUranusRing;
    GpuMesh meshSelRing;
    GpuMesh meshBelt;
    GpuMesh meshCircleLine;
    GpuMesh meshGridLine;
    GpuMesh meshUnitLine;

    // Input tracking (cross-platform Win32 + XCB)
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
    void createUniformBuffers();
    void setupDescriptors();
    void createPipelines();
    void updateUniforms();
    void drawMesh(VkCommandBuffer cmd, const GpuMesh& mesh, const glm::mat4& model, const glm::vec4& color);
    void drawLineSeg(VkCommandBuffer cmd, const glm::vec3& a, const glm::vec3& b, const glm::vec3& color);
    void buildCommandBuffer(VkCommandBuffer cmd);
    void renderStrategic(VkCommandBuffer cmd);
    void renderTacticalOrEva(VkCommandBuffer cmd);
    void processInput(float dt);
};
