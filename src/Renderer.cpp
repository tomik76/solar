#include "Renderer.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(_WIN32)
#ifndef KEY_TAB
#define KEY_TAB VK_TAB
#endif
#else
#ifndef KEY_TAB
#define KEY_TAB 0x17
#endif
#endif

SolarSystemApp::SolarSystemApp() {
    title = "Solar System Explorer";
    name = "solarsystem";
    apiVersion = VK_API_VERSION_1_0;
    settings.overlay = true;
    settings.vsync = true;
    drawBaseDebugWindow = false;
    defaultClearColor = { { 0.008f, 0.011f, 0.022f, 1.0f } };
}

SolarSystemApp::~SolarSystemApp() {
    if (device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device);

        meshSphere.destroy();
        meshVisor.destroy();
        meshCube.destroy();
        meshOcta.destroy();
        meshCylinder.destroy();
        meshBoulderA.destroy();
        meshBoulderB.destroy();
        meshSpire.destroy();
        meshTerrain.destroy();
        meshCloudSea.destroy();
        meshShadowQuad.destroy();
        meshSaturnRing.destroy();
        meshUranusRing.destroy();
        meshSelRing.destroy();
        meshBelt.destroy();
        meshStarsWhite.destroy();
        meshStarsBlue.destroy();
        meshStarsAmber.destroy();
        meshCircleLine.destroy();
        meshUnitLine.destroy();
        particleVB.destroy();
        particleIB.destroy();

        for (auto& ub : uniformBuffers) {
            ub.destroy();
        }
        if (triPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, triPipeline, nullptr);
        if (alphaPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, alphaPipeline, nullptr);
        if (additivePipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, additivePipeline, nullptr);
        if (linePipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, linePipeline, nullptr);
        if (pipelineLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        if (descriptorSetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
    }
}

float SolarSystemApp::glowScale() const {
    if (game.graphicsPreset == 0) return 0.50f;
    if (game.graphicsPreset == 1) return 0.78f;
    return 1.05f;
}

GpuMesh SolarSystemApp::uploadMesh(const solar::MeshData& data) {
    GpuMesh gm;
    gm.indexCount = static_cast<uint32_t>(data.indices.size());
    VkDeviceSize vbSize = data.vertices.size() * sizeof(solar::Vertex);
    VkDeviceSize ibSize = data.indices.size() * sizeof(uint32_t);
    VK_CHECK_RESULT(vulkanDevice->createBuffer(
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &gm.vertexBuffer, vbSize, const_cast<solar::Vertex*>(data.vertices.data())));
    VK_CHECK_RESULT(vulkanDevice->createBuffer(
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &gm.indexBuffer, ibSize, const_cast<uint32_t*>(data.indices.data())));
    return gm;
}

void SolarSystemApp::createMeshes() {
    meshSphere = uploadMesh(solar::makeSphere(18, 28));
    meshVisor = uploadMesh(solar::makeVisorArc(4, 10));
    meshCube = uploadMesh(solar::makeCube());
    meshOcta = uploadMesh(solar::makeOctahedron());
    meshCylinder = uploadMesh(solar::makeCylinder(12));
    meshBoulderA = uploadMesh(solar::makeBoulder(73, 0.78f, 0.34f));
    meshBoulderB = uploadMesh(solar::makeBoulder(191, 0.96f, 0.28f));
    meshSpire = uploadMesh(solar::makeBoulder(317, 1.55f, 0.38f));
    meshCloudSea = uploadMesh(solar::makeFlatGridPlane(175.0f, -11.5f, 24));
    meshShadowQuad = uploadMesh(solar::makeShadowQuad());
    meshSaturnRing = uploadMesh(solar::makeFlatRing(1.48f, 2.55f, 72));
    meshUranusRing = uploadMesh(solar::makeFlatRing(1.12f, 1.46f, 56));
    meshSelRing = uploadMesh(solar::makeFlatRing(0.84f, 1.02f, 40));
    meshBelt = uploadMesh(solar::makeAsteroidBelt(14.5f, 17.0f, 260, 2026));
    meshStarsWhite = uploadMesh(solar::makeStarfield(168.0f, 480, 0.14f, 0.34f, 101));
    meshStarsBlue  = uploadMesh(solar::makeStarfield(166.0f, 210, 0.16f, 0.38f, 202));
    meshStarsAmber = uploadMesh(solar::makeStarfield(164.0f, 150, 0.15f, 0.36f, 303));
    meshCircleLine = uploadMesh(solar::makeCircleLine(112));
    meshUnitLine = uploadMesh(solar::makeUnitLine());
    rebuildTerrainMesh();
}

void SolarSystemApp::rebuildTerrainMesh() {
    if (device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device);
    }
    meshTerrain.destroy();
    int bodyIdx = game.tacticalBody;
    auto hfn = [this, bodyIdx](float x, float z) { return game.sampleTerrainHeight(x, z, bodyIdx); };
    auto nfn = [this, bodyIdx](float x, float z) { return game.sampleTerrainNormal(x, z, bodyIdx); };
    meshTerrain = uploadMesh(solar::makeHeightmapMesh(155.0f, 104, hfn, nfn));
    game.terrainDirty = false;
}

void SolarSystemApp::createParticleBuffers() {
    VK_CHECK_RESULT(vulkanDevice->createBuffer(
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &particleVB, kMaxParticles * 4 * sizeof(solar::Vertex)));
    VK_CHECK_RESULT(particleVB.map());

    VK_CHECK_RESULT(vulkanDevice->createBuffer(
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &particleIB, kMaxParticles * 6 * sizeof(uint32_t)));
    VK_CHECK_RESULT(particleIB.map());

    scratchVerts.reserve(kMaxParticles * 4);
    scratchIndices.reserve(kMaxParticles * 6);
    particles.reserve(kMaxParticles);
}

void SolarSystemApp::updateParticles(float dt) {
    uint32_t cap = (game.graphicsPreset == 0) ? 64u : (game.graphicsPreset == 1) ? 160u : kMaxParticles;
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

    // Flush gameplay spark events (scans, drone hits, explosions)
    for (const auto& ev : game.pendingSparks) {
        int group = (ev.color.b > ev.color.r) ? 1 : 0;
        for (int i = 0; i < ev.count && particles.size() < cap; ++i) {
            Particle p;
            p.pos = ev.pos;
            p.vel = glm::vec3(u(pRng) * 3.8f, 1.5f + u01(pRng) * 3.5f, u(pRng) * 3.8f);
            p.maxLife = 0.35f + u01(pRng) * 0.45f;
            p.life = p.maxLife;
            p.size = 0.16f + u01(pRng) * 0.20f;
            p.group = group;
            particles.push_back(p);
        }
    }
    game.pendingSparks.clear();

    // Ambient mode particles
    spawnTimer += dt;
    if (game.mode == solar::GameMode::Strategic) {
        while (spawnTimer >= 0.045f && particles.size() < cap) {
            spawnTimer -= 0.045f;
            // Solar corona drifting embers
            glm::vec3 dir = glm::normalize(glm::vec3(u(pRng), u(pRng) * 0.7f, u(pRng)));
            Particle p;
            p.pos = dir * (2.3f + u01(pRng) * 0.8f);
            p.vel = dir * (0.6f + u01(pRng) * 1.1f);
            p.maxLife = 1.6f + u01(pRng) * 1.4f;
            p.life = p.maxLife;
            p.size = 0.20f + u01(pRng) * 0.26f;
            p.group = 0;
            particles.push_back(p);

            // Exploration ship thruster trail
            if (game.ship.active && particles.size() < cap) {
                Particle sp;
                sp.pos = game.ship.pos + glm::vec3(u(pRng) * 0.08f, u(pRng) * 0.08f, u(pRng) * 0.08f);
                sp.vel = glm::vec3(u(pRng) * 0.2f, u(pRng) * 0.2f, u(pRng) * 0.2f);
                sp.maxLife = 0.55f + u01(pRng) * 0.35f;
                sp.life = sp.maxLife;
                sp.size = 0.22f + u01(pRng) * 0.14f;
                sp.group = 1;
                particles.push_back(sp);
            }
        }
    } else {
        glm::vec3 cam = game.getCameraPos();
        const auto& b = game.bodies[game.tacticalBody];
        int coolDust = (b.matId == 6.0f || game.tacticalBody == 10 || game.tacticalBody == 11) ? 1 : 0;

        while (spawnTimer >= 0.032f && particles.size() < cap) {
            spawnTimer -= 0.032f;
            // Ambient blowing planetary dust / ice motes / gas mist
            float px = cam.x + u(pRng) * 28.0f;
            float pz = cam.z + u(pRng) * 28.0f;
            float py = game.sampleTerrainHeight(px, pz, game.tacticalBody) + 0.4f + u01(pRng) * 8.5f;
            Particle p;
            p.pos = { px, py, pz };
            p.vel = { 1.4f + u01(pRng) * 1.8f, 0.12f + u(pRng) * 0.25f, 0.35f * u(pRng) };
            p.maxLife = 2.4f + u01(pRng) * 2.0f;
            p.life = p.maxLife;
            p.size = 0.10f + u01(pRng) * 0.18f;
            p.group = coolDust;
            particles.push_back(p);

            // Rising flickering embers around unscanned anomaly beacons
            for (const auto& a : game.anomalies) {
                if (a.scanned || particles.size() >= cap) continue;
                if (u01(pRng) < 0.35f) {
                    Particle ep;
                    ep.pos = a.pos + glm::vec3(u(pRng) * 0.8f, 0.3f + u01(pRng) * 0.8f, u(pRng) * 0.8f);
                    ep.vel = glm::vec3(u(pRng) * 0.35f, 1.3f + u01(pRng) * 1.4f, u(pRng) * 0.35f);
                    ep.maxLife = 1.2f + u01(pRng) * 1.0f;
                    ep.life = ep.maxLife;
                    ep.size = 0.14f + u01(pRng) * 0.18f;
                    ep.group = 0;
                    particles.push_back(ep);
                }
            }
        }
    }

    // Integrate & cull
    for (auto& p : particles) {
        p.pos += p.vel * dt;
        p.life -= dt;
    }
    particles.erase(
        std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.life <= 0.0f; }),
        particles.end());
    if (particles.size() > cap) {
        particles.resize(cap);
    }

    // Build camera-facing billboard quads grouped into warm (0) and cool (1)
    glm::mat4 view = game.getViewMatrix();
    glm::vec3 right(view[0][0], view[1][0], view[2][0]);
    glm::vec3 up(view[0][1], view[1][1], view[2][1]);

    scratchVerts.clear();
    scratchIndices.clear();
    auto appendGroup = [&](int groupId) {
        for (const auto& p : particles) {
            if (p.group != groupId) continue;
            float alpha = std::sin(std::clamp(p.life / p.maxLife, 0.0f, 1.0f) * glm::pi<float>());
            glm::vec3 rx = right * p.size;
            glm::vec3 uy = up * p.size;
            uint32_t base = static_cast<uint32_t>(scratchVerts.size());
            scratchVerts.push_back({ p.pos - rx - uy, { -1.0f, -1.0f, alpha } });
            scratchVerts.push_back({ p.pos + rx - uy, {  1.0f, -1.0f, alpha } });
            scratchVerts.push_back({ p.pos + rx + uy, {  1.0f,  1.0f, alpha } });
            scratchVerts.push_back({ p.pos - rx + uy, { -1.0f,  1.0f, alpha } });
            scratchIndices.push_back(base + 0);
            scratchIndices.push_back(base + 1);
            scratchIndices.push_back(base + 2);
            scratchIndices.push_back(base + 0);
            scratchIndices.push_back(base + 2);
            scratchIndices.push_back(base + 3);
        }
    };

    appendGroup(0);
    warmIndexCount = static_cast<uint32_t>(scratchIndices.size());
    coolIndexOffset = warmIndexCount;
    appendGroup(1);
    coolIndexCount = static_cast<uint32_t>(scratchIndices.size()) - warmIndexCount;

    if (!scratchVerts.empty()) {
        std::memcpy(particleVB.mapped, scratchVerts.data(), scratchVerts.size() * sizeof(solar::Vertex));
        std::memcpy(particleIB.mapped, scratchIndices.data(), scratchIndices.size() * sizeof(uint32_t));
    }
}

void SolarSystemApp::drawParticles(VkCommandBuffer cmd) {
    if (warmIndexCount == 0 && coolIndexCount == 0) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &particleVB.buffer, &offset);
    vkCmdBindIndexBuffer(cmd, particleIB.buffer, 0, VK_INDEX_TYPE_UINT32);

    glm::vec3 warmCol = (game.mode == solar::GameMode::Strategic)
        ? glm::vec3(1.0f, 0.72f, 0.25f)
        : game.bodies[game.tacticalBody].atmoColor * 0.75f + glm::vec3(0.25f, 0.20f, 0.10f);
    glm::vec3 coolCol = (game.mode == solar::GameMode::Strategic)
        ? glm::vec3(0.32f, 0.88f, 1.0f)
        : glm::vec3(0.68f, 0.90f, 1.0f);

    if (warmIndexCount > 0) {
        SolarPushConstants pc{ glm::mat4(1.0f), glm::vec4(warmCol, 14.0f) };
        vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDrawIndexed(cmd, warmIndexCount, 1, 0, 0, 0);
    }
    if (coolIndexCount > 0) {
        SolarPushConstants pc{ glm::mat4(1.0f), glm::vec4(coolCol, 14.0f) };
        vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDrawIndexed(cmd, coolIndexCount, 1, coolIndexOffset, 0, 0);
    }
}

void SolarSystemApp::createUniformBuffers() {
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &uniformBuffers[i], sizeof(SolarUBO)));
        VK_CHECK_RESULT(uniformBuffers[i].map());
    }
}

void SolarSystemApp::setupDescriptors() {
    std::array<VkDescriptorPoolSize, 1> poolSizes = {
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames)
    };
    VkDescriptorPoolCreateInfo poolInfo = vks::initializers::descriptorPoolCreateInfo(
        static_cast<uint32_t>(poolSizes.size()), poolSizes.data(), maxConcurrentFrames);
    VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool));

    std::array<VkDescriptorSetLayoutBinding, 1> bindings = {
        vks::initializers::descriptorSetLayoutBinding(
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0)
    };
    VkDescriptorSetLayoutCreateInfo layoutInfo = vks::initializers::descriptorSetLayoutCreateInfo(
        bindings.data(), static_cast<uint32_t>(bindings.size()));
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout));

    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VkDescriptorSetAllocateInfo allocInfo = vks::initializers::descriptorSetAllocateInfo(
            descriptorPool, &descriptorSetLayout, 1);
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &allocInfo, &descriptorSets[i]));
        VkWriteDescriptorSet write = vks::initializers::writeDescriptorSet(
            descriptorSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor);
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
}

void SolarSystemApp::createPipelines() {
    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(SolarPushConstants);

    VkPipelineLayoutCreateInfo plInfo = vks::initializers::pipelineLayoutCreateInfo(&descriptorSetLayout, 1);
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &pushRange;
    VK_CHECK_RESULT(vkCreatePipelineLayout(device, &plInfo, nullptr, &pipelineLayout));

    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(solar::Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::array<VkVertexInputAttributeDescription, 2> attrs{};
    attrs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(solar::Vertex, pos) };
    attrs[1] = { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(solar::Vertex, normal) };

    VkPipelineVertexInputStateCreateInfo vi = vks::initializers::pipelineVertexInputStateCreateInfo();
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
    vi.pVertexAttributeDescriptions = attrs.data();

    VkPipelineInputAssemblyStateCreateInfo iaTri =
        vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
    VkPipelineRasterizationStateCreateInfo rs =
        vks::initializers::pipelineRasterizationStateCreateInfo(
            VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
    VkPipelineColorBlendAttachmentState cbaOpaque =
        vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE);
    VkPipelineColorBlendStateCreateInfo cbOpaque =
        vks::initializers::pipelineColorBlendStateCreateInfo(1, &cbaOpaque);
    VkPipelineDepthStencilStateCreateInfo dsOpaque =
        vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
    VkPipelineViewportStateCreateInfo vp = vks::initializers::pipelineViewportStateCreateInfo(1, 1, 0);
    VkPipelineMultisampleStateCreateInfo ms = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT, 0);
    std::array<VkDynamicState, 2> dynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn =
        vks::initializers::pipelineDynamicStateCreateInfo(dynStates.data(), static_cast<uint32_t>(dynStates.size()), 0);

    std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
        loadShader("./shaders/spv/solar.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
        loadShader("./shaders/spv/solar.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
    };

    VkGraphicsPipelineCreateInfo pci = vks::initializers::pipelineCreateInfo(pipelineLayout, renderPass, 0);
    pci.pVertexInputState = &vi;
    pci.pInputAssemblyState = &iaTri;
    pci.pRasterizationState = &rs;
    pci.pColorBlendState = &cbOpaque;
    pci.pDepthStencilState = &dsOpaque;
    pci.pViewportState = &vp;
    pci.pMultisampleState = &ms;
    pci.pDynamicState = &dyn;
    pci.stageCount = static_cast<uint32_t>(stages.size());
    pci.pStages = stages.data();
    VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &triPipeline));

    VkPipelineColorBlendAttachmentState cbaAlpha{};
    cbaAlpha.colorWriteMask = 0xf;
    cbaAlpha.blendEnable = VK_TRUE;
    cbaAlpha.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cbaAlpha.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cbaAlpha.colorBlendOp = VK_BLEND_OP_ADD;
    cbaAlpha.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cbaAlpha.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    cbaAlpha.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo cbAlpha = vks::initializers::pipelineColorBlendStateCreateInfo(1, &cbaAlpha);
    VkPipelineDepthStencilStateCreateInfo dsAlpha =
        vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
    pci.pColorBlendState = &cbAlpha;
    pci.pDepthStencilState = &dsAlpha;
    VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &alphaPipeline));

    VkPipelineColorBlendAttachmentState cbaAdd{};
    cbaAdd.colorWriteMask = 0xf;
    cbaAdd.blendEnable = VK_TRUE;
    cbaAdd.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cbaAdd.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    cbaAdd.colorBlendOp = VK_BLEND_OP_ADD;
    cbaAdd.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cbaAdd.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cbaAdd.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo cbAdd = vks::initializers::pipelineColorBlendStateCreateInfo(1, &cbaAdd);
    pci.pColorBlendState = &cbAdd;
    pci.pDepthStencilState = &dsAlpha;
    VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &additivePipeline));

    VkPipelineInputAssemblyStateCreateInfo iaLine =
        vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_LINE_LIST, 0, VK_FALSE);
    pci.pInputAssemblyState = &iaLine;
    pci.pColorBlendState = &cbAlpha;
    pci.pDepthStencilState = &dsAlpha;
    VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &linePipeline));
}

void SolarSystemApp::applySciFiTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 6.0f;
    s.FrameRounding = 4.0f;
    s.GrabRounding = 3.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    s.WindowPadding = ImVec2(10.0f, 8.0f);
    s.FramePadding = ImVec2(8.0f, 4.0f);
    s.ItemSpacing = ImVec2(7.0f, 5.0f);

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]             = ImVec4(0.88f, 0.94f, 0.98f, 1.00f);
    c[ImGuiCol_TextDisabled]     = ImVec4(0.50f, 0.64f, 0.74f, 1.00f);
    c[ImGuiCol_WindowBg]         = ImVec4(0.04f, 0.08f, 0.14f, 0.84f);
    c[ImGuiCol_Border]           = ImVec4(0.18f, 0.68f, 0.86f, 0.46f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.08f, 0.16f, 0.25f, 0.85f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.14f, 0.30f, 0.44f, 0.90f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.18f, 0.42f, 0.56f, 0.95f);
    c[ImGuiCol_TitleBg]          = ImVec4(0.04f, 0.10f, 0.18f, 0.92f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.06f, 0.18f, 0.28f, 0.95f);
    c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.04f, 0.08f, 0.14f, 0.75f);
    c[ImGuiCol_Button]           = ImVec4(0.10f, 0.24f, 0.36f, 0.88f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.14f, 0.40f, 0.56f, 0.95f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.20f, 0.56f, 0.74f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.12f, 0.34f, 0.48f, 0.72f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.18f, 0.48f, 0.64f, 0.84f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.22f, 0.58f, 0.76f, 0.92f);
    c[ImGuiCol_Separator]        = ImVec4(0.18f, 0.60f, 0.78f, 0.35f);
}

void SolarSystemApp::prepare() {
    VulkanExampleBase::prepare();
    createMeshes();
    createParticleBuffers();
    createUniformBuffers();
    setupDescriptors();
    createPipelines();
    applySciFiTheme();
    prepared = true;
}

void SolarSystemApp::updateUniforms() {
    float aspect = static_cast<float>(width) / static_cast<float>(std::max(height, 1u));
    SolarUBO ubo{};
    ubo.view = game.getViewMatrix();
    ubo.proj = game.getProjMatrix(aspect);
    if (game.mode == solar::GameMode::Strategic) {
        ubo.lightDir = glm::vec4(0.0f, 1.0f, 0.0f, 1.0f);
        ubo.fogColor = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
        ubo.params = glm::vec4(game.simTime, 1.0f, 0.0f, 0.0f);
        ubo.params2 = glm::vec4(0.0f, glowScale(), 0.0f, static_cast<float>(game.graphicsPreset));
    } else {
        const auto& b = game.bodies[game.tacticalBody];
        ubo.lightDir = glm::vec4(glm::normalize(b.lightDir), 0.0f);
        float fogDens = (game.graphicsPreset == 0) ? 0.0085f : (b.isGasGiant ? 0.010f : 0.0125f);
        ubo.fogColor = glm::vec4(b.horizonColor, fogDens);
        float fx = 0.0f, fz = 0.0f;
        if (game.selectedUnit >= 0 && game.selectedUnit < static_cast<int>(game.units.size())) {
            fx = game.units[game.selectedUnit].pos.x;
            fz = game.units[game.selectedUnit].pos.z;
        }
        ubo.params = glm::vec4(game.simTime, static_cast<float>(game.tacticalBody + 1), fx, fz);
        ubo.params2 = glm::vec4(
            (game.mode == solar::GameMode::Tactical) ? 1.0f : 0.0f,
            glowScale(),
            b.isGasGiant ? 1.0f : 0.0f,
            static_cast<float>(game.graphicsPreset));
        for (int i = 0; i < 4; ++i) {
            if (i < static_cast<int>(game.anomalies.size()) && !game.anomalies[i].scanned) {
                ubo.anomalyPos[i] = glm::vec4(game.anomalies[i].pos, 1.0f);
            } else {
                ubo.anomalyPos[i] = glm::vec4(0.0f);
            }
        }
    }
    std::memcpy(uniformBuffers[currentBuffer].mapped, &ubo, sizeof(ubo));
}

void SolarSystemApp::drawMesh(VkCommandBuffer cmd, const GpuMesh& mesh, const glm::mat4& model, const glm::vec4& color) {
    SolarPushConstants pc{ model, color };
    vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &mesh.vertexBuffer.buffer, &offset);
    vkCmdBindIndexBuffer(cmd, mesh.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, mesh.indexCount, 1, 0, 0, 0);
}

void SolarSystemApp::drawLineSeg(VkCommandBuffer cmd, const glm::vec3& a, const glm::vec3& b, const glm::vec3& color) {
    glm::vec3 d = b - a;
    float len = glm::length(d);
    if (len < 1e-4f) return;
    glm::vec3 dir = d / len;
    glm::mat4 m = glm::translate(glm::mat4(1.0f), a);
    glm::vec3 up = (std::abs(dir.y) > 0.98f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 side = glm::normalize(glm::cross(up, dir));
    glm::vec3 realUp = glm::cross(dir, side);
    glm::mat4 basis(1.0f);
    basis[0] = glm::vec4(dir * len, 0.0f);
    basis[1] = glm::vec4(realUp, 0.0f);
    basis[2] = glm::vec4(side, 0.0f);
    drawMesh(cmd, meshUnitLine, m * basis, glm::vec4(color, -1.0f));
}

void SolarSystemApp::drawContactShadow(VkCommandBuffer cmd, const glm::vec3& pos, float radius) {
    float ty = game.sampleTerrainHeight(pos.x, pos.z, game.tacticalBody);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, ty + 0.045f, pos.z));
    m = glm::scale(m, glm::vec3(radius));
    drawMesh(cmd, meshShadowQuad, m, glm::vec4(0.0f, 0.0f, 0.0f, 13.0f));
}

void SolarSystemApp::drawAstronaut(VkCommandBuffer cmd, const solar::Unit& u) {
    float bob = u.moving ? std::abs(std::sin(u.walkPhase)) * 0.07f : 0.0f;
    glm::vec3 p = u.pos + glm::vec3(0.0f, bob, 0.0f);
    glm::vec4 suitCol(0.84f, 0.89f, 0.95f, 1.0f);
    glm::vec4 accentCol(0.16f, 0.56f, 0.92f, 1.0f);
    glm::vec4 packCol(0.28f, 0.34f, 0.42f, 1.0f);

    float swing = u.moving ? std::sin(u.walkPhase) * 0.14f : 0.0f;
    glm::mat4 legL = glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(-0.14f, 0.30f, swing));
    legL = glm::scale(legL, glm::vec3(0.19f, 0.60f, 0.21f));
    drawMesh(cmd, meshCylinder, legL, suitCol);

    glm::mat4 legR = glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(0.14f, 0.30f, -swing));
    legR = glm::scale(legR, glm::vec3(0.19f, 0.60f, 0.21f));
    drawMesh(cmd, meshCylinder, legR, suitCol);

    glm::mat4 torso = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 0.84f, 0.0f));
    torso = glm::scale(torso, glm::vec3(0.50f, 0.62f, 0.32f));
    drawMesh(cmd, meshCube, torso, accentCol);

    glm::mat4 sh = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 1.08f, 0.0f));
    sh = glm::scale(sh, glm::vec3(0.70f, 0.18f, 0.26f));
    drawMesh(cmd, meshCube, sh, suitCol);

    glm::mat4 pack = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 0.88f, 0.23f));
    pack = glm::scale(pack, glm::vec3(0.38f, 0.48f, 0.18f));
    drawMesh(cmd, meshCube, pack, packCol);

    glm::mat4 head = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 1.38f, 0.0f));
    head = glm::scale(head, glm::vec3(0.26f));
    drawMesh(cmd, meshSphere, head, suitCol);

    // Sleek curved glowing cyan visor wrapped smoothly around helmet front
    drawMesh(cmd, meshVisor, head, glm::vec4(0.18f, 0.92f, 1.0f, -1.0f));
}

void SolarSystemApp::drawRover(VkCommandBuffer cmd, const solar::Unit& u) {
    glm::vec3 p = u.pos;
    glm::mat4 ch = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 0.44f, 0.0f));
    ch = glm::scale(ch, glm::vec3(0.95f, 0.34f, 1.28f));
    drawMesh(cmd, meshCube, ch, glm::vec4(0.78f, 0.84f, 0.90f, 1.0f));

    glm::mat4 deck = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 0.64f, 0.08f));
    deck = glm::scale(deck, glm::vec3(0.84f, 0.12f, 0.92f));
    drawMesh(cmd, meshCube, deck, glm::vec4(0.16f, 0.56f, 0.94f, 1.0f));

    for (float sx : { -0.52f, 0.52f }) {
        for (float sz : { -0.44f, 0.44f }) {
            glm::mat4 w = glm::translate(glm::mat4(1.0f), p + glm::vec3(sx, 0.23f, sz));
            w = glm::rotate(w, glm::half_pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
            w = glm::scale(w, glm::vec3(0.46f, 0.20f, 0.46f));
            drawMesh(cmd, meshCylinder, w, glm::vec4(0.16f, 0.18f, 0.22f, 1.0f));
        }
    }

    glm::mat4 mast = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.16f, 0.96f, -0.32f));
    mast = glm::scale(mast, glm::vec3(0.08f, 0.62f, 0.08f));
    drawMesh(cmd, meshCylinder, mast, glm::vec4(0.50f, 0.56f, 0.62f, 1.0f));
    glm::mat4 camH = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.16f, 1.30f, -0.34f));
    camH = glm::scale(camH, glm::vec3(0.28f, 0.14f, 0.20f));
    drawMesh(cmd, meshCube, camH, glm::vec4(0.18f, 0.90f, 1.0f, -1.0f));

    glm::mat4 dish = glm::translate(glm::mat4(1.0f), p + glm::vec3(-0.26f, 0.88f, 0.28f));
    dish = glm::rotate(dish, 0.4f, glm::vec3(1.0f, 0.0f, 0.0f));
    dish = glm::scale(dish, glm::vec3(0.36f, 0.08f, 0.36f));
    drawMesh(cmd, meshCylinder, dish, glm::vec4(0.92f, 0.94f, 0.98f, 1.0f));

    glm::mat4 hl = glm::translate(glm::mat4(1.0f), p + glm::vec3(0.0f, 0.46f, -0.66f));
    hl = glm::scale(hl, glm::vec3(0.68f, 0.10f, 0.06f));
    drawMesh(cmd, meshCube, hl, glm::vec4(1.0f, 0.95f, 0.74f, -1.0f));
}

void SolarSystemApp::drawPlatformStructure(VkCommandBuffer cmd, const solar::CelestialBody& body) {
    // Main metallic deck hovering over cloud sea
    glm::mat4 deckM = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.65f, 0.0f));
    deckM = glm::scale(deckM, glm::vec3(48.0f, 1.3f, 48.0f));
    drawMesh(cmd, meshCube, deckM, glm::vec4(body.terrainColor, 9.0f));

    // Perimeter safety railings + 4 glowing corner beacon pylons
    glm::vec4 railCol(0.34f, 0.40f, 0.48f, 1.0f);
    for (float s : { -23.6f, 23.6f }) {
        glm::mat4 rx = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.9f, s));
        rx = glm::scale(rx, glm::vec3(47.2f, 0.14f, 0.14f));
        drawMesh(cmd, meshCube, rx, railCol);
        glm::mat4 rz = glm::translate(glm::mat4(1.0f), glm::vec3(s, 0.9f, 0.0f));
        rz = glm::scale(rz, glm::vec3(0.14f, 0.14f, 47.2f));
        drawMesh(cmd, meshCube, rz, railCol);
    }
    for (float sx : { -23.2f, 23.2f }) {
        for (float sz : { -23.2f, 23.2f }) {
            glm::mat4 pylon = glm::translate(glm::mat4(1.0f), glm::vec3(sx, 2.2f, sz));
            pylon = glm::scale(pylon, glm::vec3(0.85f, 4.4f, 0.85f));
            drawMesh(cmd, meshCube, pylon, glm::vec4(0.24f, 0.30f, 0.38f, 1.0f));
            glm::mat4 cap = glm::translate(glm::mat4(1.0f), glm::vec3(sx, 4.65f, sz));
            cap = glm::scale(cap, glm::vec3(0.55f));
            drawMesh(cmd, meshOcta, cap, glm::vec4(0.24f, 0.90f, 1.0f, -1.0f));
        }
    }
    // Raised central command pad ring
    glm::mat4 pad = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.04f, 12.0f));
    pad = glm::scale(pad, glm::vec3(6.2f, 0.08f, 6.2f));
    drawMesh(cmd, meshCylinder, pad, glm::vec4(0.26f, 0.32f, 0.40f, 1.0f));
}

void SolarSystemApp::renderStrategic(VkCommandBuffer cmd) {
    // 1. Crisp 3-layer starfield
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    glm::mat4 starM = glm::translate(glm::mat4(1.0f), game.getCameraPos());
    drawMesh(cmd, meshStarsWhite, starM, glm::vec4(0.92f, 0.95f, 1.0f, -0.92f));
    drawMesh(cmd, meshStarsBlue,  starM, glm::vec4(0.58f, 0.78f, 1.0f, -0.82f));
    drawMesh(cmd, meshStarsAmber, starM, glm::vec4(1.0f, 0.82f, 0.52f, -0.78f));

    // 2. Opaque bodies & asteroid belt
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
    glm::mat4 beltM = glm::rotate(glm::mat4(1.0f), game.simTime * 0.025f, glm::vec3(0.0f, 1.0f, 0.0f));
    drawMesh(cmd, meshBelt, beltM, glm::vec4(0.52f, 0.48f, 0.44f, 1.0f));

    for (int i = 0; i < static_cast<int>(game.bodies.size()); ++i) {
        const auto& b = game.bodies[i];
        glm::mat4 m = glm::translate(glm::mat4(1.0f), b.worldPos);
        m = glm::rotate(m, game.simTime * (b.isSun ? 0.08f : 0.18f), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(b.radius));
        drawMesh(cmd, meshSphere, m, glm::vec4(b.color, b.matId));

        if (b.state == solar::BodyState::Outpost) {
            glm::mat4 bm = glm::translate(glm::mat4(1.0f), b.worldPos + glm::vec3(0.0f, b.radius + 0.36f, 0.0f));
            bm = glm::rotate(bm, game.simTime * 1.5f, glm::vec3(0.0f, 1.0f, 0.0f));
            bm = glm::scale(bm, glm::vec3(0.18f, 0.28f, 0.18f));
            drawMesh(cmd, meshOcta, bm, glm::vec4(0.22f, 0.96f, 0.62f, -1.0f));
        } else if (b.hasSignal) {
            float pulse = 0.22f + 0.09f * std::sin(game.simTime * 6.0f);
            glm::mat4 sm = glm::translate(glm::mat4(1.0f), b.worldPos + glm::vec3(0.0f, b.radius + 0.46f, 0.0f));
            sm = glm::rotate(sm, game.simTime * 3.0f, glm::vec3(0.0f, 1.0f, 0.0f));
            sm = glm::scale(sm, glm::vec3(pulse));
            drawMesh(cmd, meshOcta, sm, glm::vec4(1.0f, 0.25f, 0.20f, -1.0f));
        }
    }

    if (game.ship.active) {
        glm::mat4 sm = glm::translate(glm::mat4(1.0f), game.ship.pos);
        sm = glm::scale(sm, glm::vec3(0.28f));
        drawMesh(cmd, meshSphere, sm, glm::vec4(0.32f, 0.84f, 1.0f, -1.0f));
    }

    // 3. Smooth radial/Fresnel additive glow (zero onion rings!)
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    float sPulse = 1.0f + 0.02f * std::sin(game.simTime * 1.7f);
    drawMesh(cmd, meshSphere, glm::scale(glm::mat4(1.0f), glm::vec3(6.2f * sPulse)), glm::vec4(1.0f, 0.68f, 0.20f, 11.0f));

    for (const auto& b : game.bodies) {
        if (b.isSun || b.radius < 0.40f) continue;
        glm::mat4 am = glm::translate(glm::mat4(1.0f), b.worldPos);
        am = glm::scale(am, glm::vec3(b.radius * 1.15f));
        drawMesh(cmd, meshSphere, am, glm::vec4(b.atmoColor, 15.0f));
    }
    if (game.ship.active) {
        glm::mat4 sg = glm::translate(glm::mat4(1.0f), game.ship.pos);
        sg = glm::scale(sg, glm::vec3(0.95f));
        drawMesh(cmd, meshSphere, sg, glm::vec4(0.28f, 0.82f, 1.0f, 11.0f));
    }

    // 4. Translucent rings & selection highlight
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    for (int i = 0; i < static_cast<int>(game.bodies.size()); ++i) {
        const auto& b = game.bodies[i];
        if (b.hasRing) {
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), b.worldPos);
            rm = glm::rotate(rm, 0.38f, glm::vec3(0.0f, 0.0f, 1.0f));
            rm = glm::scale(rm, glm::vec3(b.radius));
            drawMesh(cmd, (i == 9) ? meshSaturnRing : meshUranusRing, rm, glm::vec4(b.ringColor, 0.68f));
        }
        if (i == game.selectedBody) {
            glm::mat4 selM = glm::translate(glm::mat4(1.0f), b.worldPos);
            selM = glm::scale(selM, glm::vec3(b.radius * 1.50f));
            drawMesh(cmd, meshSelRing, selM, glm::vec4(0.28f, 0.92f, 1.0f, -0.90f));
        }
    }

    // 5. Orbit lines & ship path
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, linePipeline);
    for (const auto& b : game.bodies) {
        if (b.isSun) continue;
        glm::vec3 parentPos(0.0f);
        if (b.parentIndex >= 0) parentPos = game.bodies[b.parentIndex].worldPos;
        glm::mat4 om = glm::translate(glm::mat4(1.0f), parentPos);
        if (std::abs(b.orbitInclination) > 0.001f) {
            om = glm::rotate(om, -b.orbitInclination, glm::vec3(0.0f, 0.0f, 1.0f));
        }
        om = glm::scale(om, glm::vec3(b.orbitRadius));
        glm::vec3 orbitCol = (b.state == solar::BodyState::Outpost) ? glm::vec3(0.18f, 0.68f, 0.50f)
                           : (b.state == solar::BodyState::Scanned) ? glm::vec3(0.24f, 0.50f, 0.78f)
                           : glm::vec3(0.18f, 0.25f, 0.36f);
        drawMesh(cmd, meshCircleLine, om, glm::vec4(orbitCol, -0.65f));
    }
    if (game.ship.active && game.ship.targetIndex >= 0) {
        drawLineSeg(cmd, game.ship.startPos, game.bodies[game.ship.targetIndex].worldPos, { 0.32f, 0.85f, 1.0f });
    }

    // 6. Batched corona embers & ship thruster trail particles
    drawParticles(cmd);
}

void SolarSystemApp::renderTacticalOrEva(VkCommandBuffer cmd) {
    const auto& body = game.bodies[game.tacticalBody];
    glm::vec3 camPos = game.getCameraPos();

    // 1. Procedural sky dome gradient
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    glm::mat4 skyM = glm::translate(glm::mat4(1.0f), camPos);
    skyM = glm::scale(skyM, glm::vec3(210.0f));
    drawMesh(cmd, meshSphere, skyM, glm::vec4(body.skyColor, 10.0f));

    // Deep starfield on thin/airless worlds (extra crisp on Moon so Earth pops)
    if (!body.isGasGiant && (body.matId == 3.0f || body.matId == 6.0f)) {
        glm::mat4 stM = glm::translate(glm::mat4(1.0f), camPos);
        stM = glm::scale(stM, glm::vec3(1.12f));
        float starAlpha = (game.tacticalBody == 4) ? -0.92f : -0.58f;
        drawMesh(cmd, meshStarsWhite, stM, glm::vec4(0.95f, 0.96f, 1.0f, starAlpha));
        if (game.tacticalBody == 4) {
            drawMesh(cmd, meshStarsBlue, stM, glm::vec4(0.65f, 0.82f, 1.0f, -0.78f));
        }
    }

    // 2. Smooth radial Sun glow in the alien sky (no hard edge)
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    glm::vec3 sunPos = camPos + glm::normalize(body.lightDir) * 165.0f;
    drawMesh(cmd, meshSphere, glm::scale(glm::translate(glm::mat4(1.0f), sunPos), glm::vec3(18.0f)), glm::vec4(1.0f, 0.88f, 0.62f, 11.0f));

    // 3. Grand alien skies: parent planet exempt from fog (+20 matId offset) & no soap-bubble outer sphere!
    if (body.parentIndex >= 0 && body.parentIndex < static_cast<int>(game.bodies.size())) {
        const auto& parent = game.bodies[body.parentIndex];
        glm::vec3 dir = glm::normalize(glm::vec3(-0.46f, 0.34f, -0.82f));
        glm::vec3 pPos = camPos + dir * 135.0f;
        float pRad = parent.isGasGiant ? 28.0f : 18.0f;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
        glm::mat4 pm = glm::translate(glm::mat4(1.0f), pPos);
        pm = glm::rotate(pm, 0.35f, glm::vec3(0.0f, 1.0f, 0.2f));
        pm = glm::scale(pm, glm::vec3(pRad));
        drawMesh(cmd, meshSphere, pm, glm::vec4(parent.color, parent.matId + 20.0f));
    } else if (body.hasRing) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
        glm::mat4 rm = glm::translate(glm::mat4(1.0f), camPos + glm::vec3(15.0f, -18.0f, -55.0f));
        rm = glm::rotate(rm, 0.52f, glm::vec3(0.25f, 0.0f, 1.0f));
        rm = glm::scale(rm, glm::vec3(68.0f));
        drawMesh(cmd, (game.tacticalBody == 9) ? meshSaturnRing : meshUranusRing, rm, glm::vec4(body.ringColor, 0.42f));
    }

    // 4. Continuous procedural heightmap terrain OR research platform over swirling cloud sea
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
    if (body.isGasGiant) {
        drawMesh(cmd, meshCloudSea, glm::mat4(1.0f), glm::vec4(body.color, 12.0f));
        drawPlatformStructure(cmd, body);
    } else {
        drawMesh(cmd, meshTerrain, glm::mat4(1.0f), glm::vec4(body.terrainColor, 8.0f));
    }

    // 5. Organic displaced boulders/spires (or sci-fi crates & solar pylons on sky-decks)
    glm::vec3 rockCol = body.terrainColor * 0.80f + glm::vec3(0.06f);
    for (const auto& r : game.rocks) {
        if (body.isGasGiant) {
            glm::mat4 cm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.45f, 0.0f));
            cm = glm::rotate(cm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            cm = glm::scale(cm, glm::vec3(r.scale.x * 0.9f, r.scale.y * 0.9f, r.scale.z * 0.9f));
            drawMesh(cmd, meshCube, cm, glm::vec4(r.scanned ? glm::vec3(0.26f, 0.52f, 0.58f) : glm::vec3(0.32f, 0.37f, 0.44f), 1.0f));
            if (r.variant == 2) {
                glm::mat4 ant = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 1.4f, 0.0f));
                ant = glm::scale(ant, glm::vec3(0.10f, r.scale.y * 1.5f, 0.10f));
                drawMesh(cmd, meshCylinder, ant, glm::vec4(0.60f, 0.68f, 0.76f, 1.0f));
            }
        } else {
            const GpuMesh& bm = (r.variant == 0) ? meshBoulderA : (r.variant == 1) ? meshBoulderB : meshSpire;
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.25f, 0.0f));
            rm = glm::rotate(rm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            rm = glm::scale(rm, r.scale);
            glm::vec3 col = r.scanned ? (rockCol + glm::vec3(0.0f, 0.22f, 0.16f)) : rockCol;
            drawMesh(cmd, bm, rm, glm::vec4(col, 1.0f));
        }
    }

    // 6. Anomaly core crystals & plinths
    for (const auto& a : game.anomalies) {
        glm::vec3 col = a.scanned ? glm::vec3(0.24f, 0.76f, 0.56f) : glm::vec3(1.0f, 0.86f, 0.24f);
        float bob = 1.25f + 0.18f * std::sin(game.simTime * 2.8f + a.id);
        glm::mat4 am = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, bob, 0.0f));
        am = glm::rotate(am, game.simTime * 1.4f + a.id, glm::vec3(0.0f, 1.0f, 0.0f));
        am = glm::scale(am, glm::vec3(a.scanned ? 0.38f : 0.64f));
        drawMesh(cmd, meshOcta, am, glm::vec4(col, a.scanned ? 1.0f : -1.0f));

        glm::mat4 bm = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, 0.08f, 0.0f));
        bm = glm::scale(bm, glm::vec3(1.35f, 0.22f, 1.35f));
        drawMesh(cmd, meshCylinder, bm, glm::vec4(0.22f, 0.26f, 0.32f, 1.0f));
    }

    // 7. Friendly astronauts & rover
    for (const auto& u : game.units) {
        if (!u.alive) continue;
        if (game.mode == solar::GameMode::FirstPerson && u.id == game.selectedUnit) continue;
        if (u.isRover) drawRover(cmd, u);
        else drawAstronaut(cmd, u);
    }

    // 8. Hostile drones
    for (const auto& d : game.drones) {
        if (!d.alive) continue;
        glm::mat4 dm = glm::translate(glm::mat4(1.0f), d.pos);
        dm = glm::rotate(dm, game.simTime * 2.2f + d.id, glm::vec3(0.0f, 1.0f, 0.0f));
        dm = glm::scale(dm, glm::vec3(0.95f, 0.45f, 0.95f));
        drawMesh(cmd, meshOcta, dm, glm::vec4(0.92f, 0.18f, 0.20f, 1.0f));
        glm::mat4 eyeM = glm::scale(glm::translate(glm::mat4(1.0f), d.pos), glm::vec3(0.24f));
        drawMesh(cmd, meshSphere, eyeM, glm::vec4(1.0f, 0.56f, 0.14f, -1.0f));
    }

    // 9. Soft dark contact-shadow discs grounding everything on terrain
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    for (const auto& u : game.units) {
        if (!u.alive) continue;
        drawContactShadow(cmd, u.pos, u.isRover ? 1.15f : 0.65f);
    }
    for (const auto& d : game.drones) {
        if (d.alive) drawContactShadow(cmd, d.pos, 0.85f);
    }
    for (const auto& r : game.rocks) {
        drawContactShadow(cmd, r.pos, std::max(r.scale.x, r.scale.z) * 0.95f);
    }
    for (const auto& a : game.anomalies) {
        drawContactShadow(cmd, a.pos, 1.25f);
    }

    // 10. Tight crisp amber-gold glow around anomaly beacons (shrunk ~55% for clarity & FPS)
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    for (const auto& a : game.anomalies) {
        if (a.scanned) continue;
        float bob = 1.25f + 0.18f * std::sin(game.simTime * 2.8f + a.id);
        glm::mat4 halo = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, bob, 0.0f));
        halo = glm::scale(halo, glm::vec3(1.12f));
        drawMesh(cmd, meshSphere, halo, glm::vec4(1.0f, 0.68f, 0.14f, 11.0f));

        glm::mat4 pillar = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, 3.6f, 0.0f));
        pillar = glm::scale(pillar, glm::vec3(0.11f, 7.2f, 0.11f));
        drawMesh(cmd, meshCylinder, pillar, glm::vec4(1.0f, 0.78f, 0.22f, -0.18f * glowScale()));

        float rPulse = 1.20f + 0.18f * std::sin(game.simTime * 3.4f + a.id);
        glm::mat4 ar = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, 0.10f, 0.0f));
        ar = glm::scale(ar, glm::vec3(rPulse));
        drawMesh(cmd, meshSelRing, ar, glm::vec4(1.0f, 0.74f, 0.16f, -0.52f));
    }

    if (game.mode == solar::GameMode::Tactical) {
        for (const auto& u : game.units) {
            if (!u.alive || !u.selected) continue;
            glm::mat4 sm = glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(0.0f, 0.09f, 0.0f));
            sm = glm::scale(sm, glm::vec3(u.isRover ? 1.28f : 0.90f));
            drawMesh(cmd, meshSelRing, sm, glm::vec4(0.24f, 0.92f, 1.0f, -0.82f));
        }
    }

    // 11. Lasers / scanner beams
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, linePipeline);
    for (const auto& b : game.beams) {
        drawLineSeg(cmd, b.start, b.end, b.color);
    }

    // 12. Batched atmospheric dust / ice motes / anomaly embers / sparks
    drawParticles(cmd);
}

void SolarSystemApp::buildCommandBuffer(VkCommandBuffer cmd) {
    VkCommandBufferBeginInfo cmdBI = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &cmdBI));

    VkClearValue clearValues[2];
    if (game.mode == solar::GameMode::Strategic) {
        clearValues[0].color = { { 0.008f, 0.011f, 0.022f, 1.0f } };
    } else {
        const auto& sky = game.bodies[game.tacticalBody].horizonColor;
        clearValues[0].color = { { sky.r, sky.g, sky.b, 1.0f } };
    }
    clearValues[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo rpBI = vks::initializers::renderPassBeginInfo();
    rpBI.renderPass = renderPass;
    rpBI.renderArea.extent = { width, height };
    rpBI.clearValueCount = 2;
    rpBI.pClearValues = clearValues;
    rpBI.framebuffer = frameBuffers[currentImageIndex];

    vkCmdBeginRenderPass(cmd, &rpBI, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport = vks::initializers::viewport(static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor = vks::initializers::rect2D(static_cast<int32_t>(width), static_cast<int32_t>(height), 0, 0);
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &descriptorSets[currentBuffer], 0, nullptr);

    if (game.mode == solar::GameMode::Strategic) {
        renderStrategic(cmd);
    } else {
        renderTacticalOrEva(cmd);
    }

    drawUI(cmd);
    vkCmdEndRenderPass(cmd);
    VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
}

void SolarSystemApp::processInput(float dt) {
    ImGuiIO& io = ImGui::GetIO();
    bool uiMouse = io.WantCaptureMouse;
    bool uiKey = io.WantCaptureKeyboard;

    bool leftDown = mouseState.buttons.left;
    bool rightDown = mouseState.buttons.right;
    glm::vec2 mpos = mouseState.position;

    if (leftDown && !prevLeftDown) {
        leftPressPos = mpos;
        leftDragging = !uiMouse;
    }
    if (rightDown && !prevRightDown) {
        rightPressPos = mpos;
        rightDragging = !uiMouse;
    }

    if (!leftDown && prevLeftDown) {
        if (leftDragging && !uiMouse && glm::length(mpos - leftPressPos) < 6.0f) {
            solar::Ray r = game.screenToRay(mpos.x, mpos.y, static_cast<float>(width), static_cast<float>(height));
            if (game.mode == solar::GameMode::Strategic) game.handleStrategicClick(r);
            else if (game.mode == solar::GameMode::Tactical) game.handleTacticalLeftClick(r);
        }
        leftDragging = false;
    }

    if (!rightDown && prevRightDown) {
        if (rightDragging && !uiMouse && glm::length(mpos - rightPressPos) < 6.0f) {
            if (game.mode == solar::GameMode::Tactical) {
                solar::Ray r = game.screenToRay(mpos.x, mpos.y, static_cast<float>(width), static_cast<float>(height));
                game.handleTacticalRightClick(r);
            } else if (game.mode == solar::GameMode::FirstPerson) {
                game.fireEvaPulse({ game.getEvaEyePos(), game.getEvaForward() });
            }
        }
        rightDragging = false;
    }

    if (game.mode == solar::GameMode::FirstPerson && leftDown && !uiMouse) {
        game.fireEvaScanner(dt, { game.getEvaEyePos(), game.getEvaForward() });
    }

    prevLeftDown = leftDown;
    prevRightDown = rightDown;

    if (!uiKey) {
        if (game.mode == solar::GameMode::FirstPerson) {
            float fwd = (isKeyDown(KEY_W) ? 1.0f : 0.0f) - (isKeyDown(KEY_S) ? 1.0f : 0.0f);
            float rgt = (isKeyDown(KEY_D) ? 1.0f : 0.0f) - (isKeyDown(KEY_A) ? 1.0f : 0.0f);
            game.updateEvaMovement(dt, fwd, rgt);
            if (isKeyDown(KEY_LEFT) || isKeyDown(KEY_Q)) game.evaYaw += dt * 1.8f;
            if (isKeyDown(KEY_RIGHT)) game.evaYaw -= dt * 1.8f;
            if (isKeyDown(KEY_UP)) game.evaPitch = std::clamp(game.evaPitch + dt * 1.2f, -1.2f, 1.2f);
            if (isKeyDown(KEY_DOWN)) game.evaPitch = std::clamp(game.evaPitch - dt * 1.2f, -1.2f, 1.2f);
            if (isKeyDown(KEY_F)) game.fireEvaPulse({ game.getEvaEyePos(), game.getEvaForward() });
        } else {
            float panSpeed = (game.mode == solar::GameMode::Strategic) ? game.stratDist * 0.65f : 22.0f;
            float yaw = (game.mode == solar::GameMode::Strategic) ? game.stratYaw : game.tacYaw;
            glm::vec3 fwd(-std::sin(yaw), 0.0f, -std::cos(yaw));
            glm::vec3 rgt(std::cos(yaw), 0.0f, -std::sin(yaw));
            glm::vec3& tgt = (game.mode == solar::GameMode::Strategic) ? game.stratTarget : game.tacTarget;
            if (isKeyDown(KEY_W)) tgt += fwd * panSpeed * dt;
            if (isKeyDown(KEY_S)) tgt -= fwd * panSpeed * dt;
            if (isKeyDown(KEY_D)) tgt += rgt * panSpeed * dt;
            if (isKeyDown(KEY_A)) tgt -= rgt * panSpeed * dt;

            float& dist = (game.mode == solar::GameMode::Strategic) ? game.stratDist : game.tacDist;
            if (isKeyDown(KEY_KPADD) || isKeyDown(KEY_Z)) dist -= dist * 1.4f * dt;
            if (isKeyDown(KEY_KPSUB) || isKeyDown(KEY_X)) dist += dist * 1.4f * dt;
            if (game.mode == solar::GameMode::Strategic) {
                dist = std::clamp(dist, 6.0f, 125.0f);
                tgt.x = std::clamp(tgt.x, -55.0f, 55.0f);
                tgt.z = std::clamp(tgt.z, -55.0f, 55.0f);
            } else {
                dist = std::clamp(dist, 10.0f, 68.0f);
                tgt.x = std::clamp(tgt.x, -36.0f, 36.0f);
                tgt.z = std::clamp(tgt.z, -36.0f, 36.0f);
                tgt.y = game.sampleTerrainHeight(tgt.x, tgt.z, game.tacticalBody);
            }
        }
    }
}

void SolarSystemApp::render() {
    if (!prepared) return;
    VulkanExampleBase::prepareFrame();

    float dt = std::clamp(frameTimer, 0.001f, 0.05f);
    processInput(dt);
    game.update(dt);
    if (game.terrainDirty && game.mode != solar::GameMode::Strategic) {
        rebuildTerrainMesh();
    }
    updateParticles(dt);
    updateUniforms();
    buildCommandBuffer(drawCmdBuffers[currentBuffer]);

    VulkanExampleBase::submitFrame();
}

void SolarSystemApp::mouseMoved(double x, double y, bool& handled) {
    handled = true;
    glm::vec2 cur(static_cast<float>(x), static_cast<float>(y));
    if (!mouseInitialized) {
        lastMousePos = cur;
        mouseInitialized = true;
        return;
    }
    glm::vec2 delta = cur - lastMousePos;
    lastMousePos = cur;

    if (ImGui::GetIO().WantCaptureMouse) return;

    if (game.mode == solar::GameMode::FirstPerson) {
        if (mouseState.buttons.right) {
            game.evaYaw -= delta.x * 0.0055f;
            game.evaPitch = std::clamp(game.evaPitch - delta.y * 0.0045f, -1.25f, 1.25f);
        }
    } else if (mouseState.buttons.right) {
        if (isKeyDown(KEY_SHIFT)) {
            float panScale = (game.mode == solar::GameMode::Strategic) ? game.stratDist * 0.002f : 0.05f;
            float yaw = (game.mode == solar::GameMode::Strategic) ? game.stratYaw : game.tacYaw;
            glm::vec3 rgt(std::cos(yaw), 0.0f, -std::sin(yaw));
            glm::vec3 fwd(-std::sin(yaw), 0.0f, -std::cos(yaw));
            glm::vec3& tgt = (game.mode == solar::GameMode::Strategic) ? game.stratTarget : game.tacTarget;
            tgt += (-rgt * delta.x + fwd * delta.y) * panScale;
        } else {
            if (game.mode == solar::GameMode::Strategic) {
                game.stratYaw -= delta.x * 0.006f;
                game.stratPitch = std::clamp(game.stratPitch + delta.y * 0.005f, 0.12f, 1.48f);
            } else {
                game.tacYaw -= delta.x * 0.006f;
                game.tacPitch = std::clamp(game.tacPitch + delta.y * 0.005f, 0.22f, 1.42f);
            }
        }
    } else if (mouseState.buttons.middle) {
        float panScale = (game.mode == solar::GameMode::Strategic) ? game.stratDist * 0.002f : 0.05f;
        float yaw = (game.mode == solar::GameMode::Strategic) ? game.stratYaw : game.tacYaw;
        glm::vec3 rgt(std::cos(yaw), 0.0f, -std::sin(yaw));
        glm::vec3 fwd(-std::sin(yaw), 0.0f, -std::cos(yaw));
        glm::vec3& tgt = (game.mode == solar::GameMode::Strategic) ? game.stratTarget : game.tacTarget;
        tgt += (-rgt * delta.x + fwd * delta.y) * panScale;
    }
}

void SolarSystemApp::keyPressed(uint32_t key) {
    if (key == KEY_F1) {
        game.cycleGraphicsPreset();
    } else if (key == KEY_E) {
        if (game.mode == solar::GameMode::Tactical) game.enterFirstPerson();
        else if (game.mode == solar::GameMode::FirstPerson) game.exitFirstPerson();
    } else if (key == KEY_TAB) {
        if (game.mode == solar::GameMode::FirstPerson) game.exitFirstPerson();
    } else if (key == KEY_ESCAPE) {
        if (game.mode == solar::GameMode::FirstPerson) game.exitFirstPerson();
        else if (game.mode == solar::GameMode::Tactical) game.returnToStrategic();
    } else if (key == KEY_P || key == KEY_SPACE) {
        if (game.mode == solar::GameMode::Strategic) game.timeScale = (game.timeScale == 0) ? 1 : 0;
    } else if (key == KEY_1) {
        game.timeScale = 1;
    } else if (key == KEY_2) {
        game.timeScale = 5;
    } else if (key == KEY_F && game.mode == solar::GameMode::FirstPerson) {
        game.fireEvaPulse({ game.getEvaEyePos(), game.getEvaForward() });
    }
}

#if defined(_WIN32)
void SolarSystemApp::OnHandleMessage(HWND /*hWnd*/, UINT uMsg, WPARAM wParam, LPARAM /*lParam*/) {
    if (uMsg == WM_MOUSEWHEEL && !ImGui::GetIO().WantCaptureMouse) {
        short wheelDelta = GET_WHEEL_DELTA_WPARAM(wParam);
        float factor = (wheelDelta > 0) ? 0.88f : 1.14f;
        if (game.mode == solar::GameMode::Strategic) {
            game.stratDist = std::clamp(game.stratDist * factor, 6.0f, 125.0f);
        } else if (game.mode == solar::GameMode::Tactical) {
            game.tacDist = std::clamp(game.tacDist * factor, 10.0f, 68.0f);
        }
    }
}
#endif

void SolarSystemApp::OnUpdateUIOverlay(vks::UIOverlay* /*overlay*/) {
    ImGuiIO& io = ImGui::GetIO();
    const ImVec4 cyan(0.32f, 0.88f, 1.0f, 1.0f);
    const ImVec4 amber(1.0f, 0.78f, 0.30f, 1.0f);

    if (game.mode == solar::GameMode::FirstPerson) {
        ImDrawList* fg = ImGui::GetOverlayDrawList();
        ImVec2 c(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        ImU32 col = (game.evaScanActive > 0.0f) ? IM_COL32(60, 248, 225, 235) : IM_COL32(255, 215, 110, 210);
        fg->AddLine(ImVec2(c.x - 11, c.y), ImVec2(c.x - 4, c.y), col, 1.8f);
        fg->AddLine(ImVec2(c.x + 4, c.y), ImVec2(c.x + 11, c.y), col, 1.8f);
        fg->AddLine(ImVec2(c.x, c.y - 11), ImVec2(c.x, c.y - 4), col, 1.8f);
        fg->AddLine(ImVec2(c.x, c.y + 4), ImVec2(c.x, c.y + 11), col, 1.8f);

        ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
        ImGui::Begin("EVA Telemetry", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        const auto& b = game.bodies[game.tacticalBody];
        const auto& u = game.units[game.selectedUnit];
        ImGui::TextColored(cyan, "%s  //  %s", b.name.c_str(), b.biome.c_str());
        ImGui::Text("Suit HP: %.0f/%.0f  |  Energy: %.0f%%  |  [F1] %s", u.hp, u.maxHp, u.energy, game.graphicsPresetName());
        float dist = game.nearestAnomalyDistance();
        if (dist >= 0.0f) ImGui::TextColored(amber, "Nearest Anomaly: %.1f m", dist);
        else ImGui::TextColored(cyan, "All Anomalies Scanned");
        ImGui::TextDisabled("WASD Move | RMB-Drag Look | LMB Scan | F/RMB Pulse | Esc Tactical");
        if (ImGui::Button("Return to Tactical [E/Tab/Esc]")) game.exitFirstPerson();
        ImGui::End();
        return;
    }

    ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
    ImGui::Begin("SOLAR COMMAND", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextColored(cyan, "SCI %d", game.science);
    ImGui::SameLine(0, 14);
    ImGui::TextColored(amber, "FUEL %d", game.fuel);
    ImGui::SameLine(0, 14);
    ImGui::Text("MIN %d", game.minerals);
    ImGui::SameLine(0, 14);
    ImGui::Text("DISC %d/%d", game.discoveredCount(), game.landableCount());
    ImGui::SameLine(0, 16);
    ImGui::TextDisabled("%u FPS | [F1] %s", lastFPS, game.graphicsPresetName());

    if (game.mode == solar::GameMode::Strategic) {
        if (ImGui::Button(game.timeScale == 0 ? "[||]" : "||")) game.timeScale = 0;
        ImGui::SameLine();
        if (ImGui::Button(game.timeScale == 1 ? "[1x]" : "1x")) game.timeScale = 1;
        ImGui::SameLine();
        if (ImGui::Button(game.timeScale == 5 ? "[5x]" : "5x")) game.timeScale = 5;
        ImGui::SameLine();
        if (ImGui::Button(" - ")) game.stratDist = std::clamp(game.stratDist * 1.18f, 6.0f, 125.0f);
        ImGui::SameLine();
        if (ImGui::Button(" + ")) game.stratDist = std::clamp(game.stratDist * 0.84f, 6.0f, 125.0f);
        ImGui::SameLine();
        if (ImGui::Button("Signal")) game.triggerSignalEncounter(game.selectedBody);
        if (game.fuel < 15) {
            ImGui::SameLine();
            if (ImGui::Button("Refuel +40")) {
                game.fuel += 40;
                game.lastLog = "Emergency tanker delivered +40 Fuel.";
            }
        }
    } else {
        const auto& b = game.bodies[game.tacticalBody];
        ImGui::TextColored(cyan, "%s", b.name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("| Anomalies %d/%d | Hostiles %d",
                            game.scannedAnomalyCount(), static_cast<int>(game.anomalies.size()),
                            game.aliveDroneCount());
        if (ImGui::Button("Orbit [Esc]")) game.returnToStrategic();
        ImGui::SameLine();
        if (ImGui::Button("EVA [E]")) game.enterFirstPerson();
        ImGui::SameLine();
        if (ImGui::Button("Spawn Signal")) game.spawnEncounterInTactical();
    }
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(14, io.DisplaySize.y - 52.0f), ImGuiCond_Always);
    ImGui::Begin("LOG", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove);
    ImGui::TextColored(cyan, ">");
    ImGui::SameLine();
    ImGui::Text("%s", game.lastLog.c_str());
    ImGui::End();

    if (game.mode == solar::GameMode::Strategic) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 284.0f, 14.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(270.0f, 0.0f), ImGuiCond_Always);
        ImGui::Begin("WORLD INSPECTOR", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        const auto& b = game.bodies[game.selectedBody];
        const char* st = (b.state == solar::BodyState::Outpost) ? "OUTPOST"
                       : (b.state == solar::BodyState::Scanned) ? "SCANNED" : "UNEXPLORED";
        ImGui::TextColored(cyan, "%s", b.name.c_str());
        ImGui::TextDisabled("%s", b.biome.c_str());
        ImGui::TextColored(b.state == solar::BodyState::Outpost ? ImVec4(0.30f, 0.94f, 0.62f, 1.0f) : amber, "%s", st);
        ImGui::TextWrapped("%s", b.note.c_str());
        ImGui::Separator();

        if (b.landable) {
            int cost = game.fuelCostTo(game.selectedBody);
            ImGui::Text("Transit Fuel: %d", cost);
            if (!game.ship.active) {
                if (ImGui::Button("Dispatch Ship")) game.dispatchShip(game.selectedBody);
            } else {
                ImGui::TextColored(amber, "En route to %s (%.0f%%)",
                                   game.bodies[game.ship.targetIndex].name.c_str(),
                                   game.ship.progress * 100.0f);
            }
            if (b.state == solar::BodyState::Scanned) {
                std::string btn = "Build Outpost (" + std::to_string(b.outpostCostMin) + " Min)";
                if (ImGui::Button(btn.c_str())) game.buildOutpost(game.selectedBody);
            }
            if (b.state != solar::BodyState::Unexplored) {
                const char* landLabel = b.hasSignal ? "Respond to Signal"
                                      : b.isGasGiant ? "Deploy Sky-Platform"
                                      : "Land & Explore";
                if (ImGui::Button(landLabel)) game.launchTactical(game.selectedBody, b.hasSignal);
            }
        } else {
            ImGui::TextDisabled("Star — orbital telemetry only.");
        }

        if (ImGui::Button("Focus")) {
            game.stratTarget = b.worldPos;
            game.stratDist = std::clamp(b.radius * 7.5f + 5.0f, 8.0f, 26.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("System View")) {
            game.stratTarget = glm::vec3(0.0f);
            game.stratDist = 56.0f;
            game.stratPitch = 0.56f;
        }
        ImGui::End();
    } else if (game.mode == solar::GameMode::Tactical) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 242.0f, 14.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(228.0f, 0.0f), ImGuiCond_Always);
        ImGui::Begin("SQUAD", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        for (auto& u : game.units) {
            std::string label = u.name + (u.alive ? "" : " [DOWN]");
            if (ImGui::Selectable(label.c_str(), u.selected && u.alive, u.alive ? 0 : ImGuiSelectableFlags_Disabled)) {
                game.selectedUnit = u.id;
                for (auto& o : game.units) o.selected = (o.id == u.id);
            }
            if (u.alive) {
                ImGui::SameLine();
                ImGui::TextDisabled("%.0f HP", u.hp);
            }
        }
        ImGui::Separator();
        ImGui::TextColored(amber, "Anomalies");
        for (const auto& a : game.anomalies) {
            if (a.scanned) ImGui::TextDisabled("[OK] %s", a.label.c_str());
            else ImGui::Text("[  ] %s (%.0f%%)", a.label.c_str(), a.scanProgress * 100.0f);
        }
        ImGui::End();
    }
}
