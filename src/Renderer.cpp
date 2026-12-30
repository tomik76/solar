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
    title = "Solar System Explorer (Vulkan 1.0)";
    name = "solarsystem";
    apiVersion = VK_API_VERSION_1_0;
    settings.overlay = true;
    settings.vsync = true;
    defaultClearColor = { { 0.015f, 0.018f, 0.032f, 1.0f } };
}

SolarSystemApp::~SolarSystemApp() {
    if (device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device);

        meshSphere.destroy();
        meshCube.destroy();
        meshCylinder.destroy();
        meshRock.destroy();
        meshSaturnRing.destroy();
        meshUranusRing.destroy();
        meshSelRing.destroy();
        meshBelt.destroy();
        meshCircleLine.destroy();
        meshGridLine.destroy();
        meshUnitLine.destroy();

        for (auto& ub : uniformBuffers) {
            ub.destroy();
        }
        if (triPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, triPipeline, nullptr);
        if (alphaPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, alphaPipeline, nullptr);
        if (linePipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, linePipeline, nullptr);
        if (pipelineLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        if (descriptorSetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
    }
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
    meshSphere = uploadMesh(solar::makeSphere(12, 18));
    meshCube = uploadMesh(solar::makeCube());
    meshCylinder = uploadMesh(solar::makeCylinder(12));
    meshRock = uploadMesh(solar::makeRock(73));
    meshSaturnRing = uploadMesh(solar::makeFlatRing(1.48f, 2.55f, 64));
    meshUranusRing = uploadMesh(solar::makeFlatRing(1.12f, 1.46f, 48));
    meshSelRing = uploadMesh(solar::makeFlatRing(0.85f, 1.02f, 32));
    meshBelt = uploadMesh(solar::makeAsteroidBelt(14.5f, 16.9f, 240, 2026));
    meshCircleLine = uploadMesh(solar::makeCircleLine(96));
    meshGridLine = uploadMesh(solar::makeGridLines(20.0f, 20));
    meshUnitLine = uploadMesh(solar::makeUnitLine());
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

    // Alpha blended triangles (rings, translucent selection rings)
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

    // Lines (orbits, tactical grid, lasers, ship path)
    VkPipelineInputAssemblyStateCreateInfo iaLine =
        vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_LINE_LIST, 0, VK_FALSE);
    pci.pInputAssemblyState = &iaLine;
    pci.pColorBlendState = &cbAlpha;
    pci.pDepthStencilState = &dsAlpha;
    VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &linePipeline));
}

void SolarSystemApp::prepare() {
    VulkanExampleBase::prepare();
    createMeshes();
    createUniformBuffers();
    setupDescriptors();
    createPipelines();
    prepared = true;
}

void SolarSystemApp::updateUniforms() {
    float aspect = static_cast<float>(width) / static_cast<float>(std::max(height, 1u));
    SolarUBO ubo{};
    ubo.view = game.getViewMatrix();
    ubo.proj = game.getProjMatrix(aspect);
    if (game.mode == solar::GameMode::Strategic) {
        ubo.lightDir = glm::vec4(0.0f, 1.0f, 0.0f, 1.0f); // point light at Sun (0,0,0)
    } else {
        const auto& b = game.bodies[game.tacticalBody];
        ubo.lightDir = glm::vec4(glm::normalize(b.lightDir), 0.0f);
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
    glm::mat4 m(1.0f);
    m = glm::translate(m, a);
    glm::vec3 up = (std::abs(dir.y) > 0.98f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 side = glm::normalize(glm::cross(up, dir));
    glm::vec3 realUp = glm::cross(dir, side);
    glm::mat4 basis(1.0f);
    basis[0] = glm::vec4(dir * len, 0.0f);
    basis[1] = glm::vec4(realUp, 0.0f);
    basis[2] = glm::vec4(side, 0.0f);
    drawMesh(cmd, meshUnitLine, m * basis, glm::vec4(color, -1.0f));
}

void SolarSystemApp::renderStrategic(VkCommandBuffer cmd) {
    // Solid opaque meshes
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);

    // Asteroid belt
    glm::mat4 beltM = glm::rotate(glm::mat4(1.0f), game.simTime * 0.025f, glm::vec3(0.0f, 1.0f, 0.0f));
    drawMesh(cmd, meshBelt, beltM, glm::vec4(0.50f, 0.46f, 0.42f, 1.0f));

    // Planets & moons
    for (int i = 0; i < static_cast<int>(game.bodies.size()); ++i) {
        const auto& b = game.bodies[i];
        glm::mat4 m = glm::translate(glm::mat4(1.0f), b.worldPos);
        m = glm::scale(m, glm::vec3(b.radius));
        float alphaFlag = b.isSun ? -1.0f : 1.0f;
        drawMesh(cmd, meshSphere, m, glm::vec4(b.color, alphaFlag));

        // Outpost marker beacon above planet
        if (b.state == solar::BodyState::Outpost) {
            glm::mat4 bm = glm::translate(glm::mat4(1.0f), b.worldPos + glm::vec3(0.0f, b.radius + 0.35f, 0.0f));
            bm = glm::scale(bm, glm::vec3(0.16f, 0.32f, 0.16f));
            drawMesh(cmd, meshCube, bm, glm::vec4(0.25f, 0.92f, 0.55f, -1.0f));
        } else if (b.hasSignal) {
            float pulse = 0.2f + 0.08f * std::sin(game.simTime * 6.0f);
            glm::mat4 sm = glm::translate(glm::mat4(1.0f), b.worldPos + glm::vec3(0.0f, b.radius + 0.45f, 0.0f));
            sm = glm::scale(sm, glm::vec3(pulse));
            drawMesh(cmd, meshCube, sm, glm::vec4(1.0f, 0.25f, 0.20f, -1.0f));
        }
    }

    // Exploration ship (blue moving sphere + tiny engine cube)
    if (game.ship.active) {
        glm::mat4 sm = glm::translate(glm::mat4(1.0f), game.ship.pos);
        sm = glm::scale(sm, glm::vec3(0.28f));
        drawMesh(cmd, meshSphere, sm, glm::vec4(0.28f, 0.72f, 1.0f, -1.0f));
    }

    // Translucent rings & selection highlight
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    for (int i = 0; i < static_cast<int>(game.bodies.size()); ++i) {
        const auto& b = game.bodies[i];
        if (b.hasRing) {
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), b.worldPos);
            rm = glm::rotate(rm, 0.38f, glm::vec3(0.0f, 0.0f, 1.0f));
            rm = glm::scale(rm, glm::vec3(b.radius));
            drawMesh(cmd, (i == 9) ? meshSaturnRing : meshUranusRing, rm, glm::vec4(b.ringColor, 0.78f));
        }
        if (i == game.selectedBody) {
            glm::mat4 selM = glm::translate(glm::mat4(1.0f), b.worldPos);
            selM = glm::scale(selM, glm::vec3(b.radius * 1.48f));
            drawMesh(cmd, meshSelRing, selM, glm::vec4(0.35f, 0.92f, 1.0f, -1.0f));
        }
    }

    // Orbit lines & ship path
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
        glm::vec3 orbitCol = (b.state == solar::BodyState::Outpost) ? glm::vec3(0.22f, 0.65f, 0.48f)
                           : (b.state == solar::BodyState::Scanned) ? glm::vec3(0.30f, 0.50f, 0.75f)
                           : glm::vec3(0.22f, 0.28f, 0.38f);
        drawMesh(cmd, meshCircleLine, om, glm::vec4(orbitCol, -1.0f));
    }

    if (game.ship.active && game.ship.targetIndex >= 0) {
        drawLineSeg(cmd, game.ship.startPos, game.bodies[game.ship.targetIndex].worldPos, { 0.30f, 0.78f, 1.0f });
    }
}

void SolarSystemApp::renderTacticalOrEva(VkCommandBuffer cmd) {
    const auto& body = game.bodies[game.tacticalBody];

    // Opaque geometry
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);

    // Terrain slab
    glm::mat4 groundM = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.5f, 0.0f));
    groundM = glm::scale(groundM, glm::vec3(40.0f, 1.0f, 40.0f));
    drawMesh(cmd, meshCube, groundM, glm::vec4(body.terrainColor, 1.0f));

    // Cover rocks
    glm::vec3 rockCol = body.terrainColor * 0.72f + glm::vec3(0.08f);
    for (const auto& r : game.rocks) {
        glm::mat4 rm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.38f, 0.0f));
        rm = glm::rotate(rm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        rm = glm::scale(rm, r.scale);
        drawMesh(cmd, meshRock, rm, glm::vec4(r.scanned ? (rockCol + glm::vec3(0.0f, 0.16f, 0.12f)) : rockCol, 1.0f));
    }

    // Golden Anomaly Beacons
    for (const auto& a : game.anomalies) {
        glm::vec3 col = a.scanned ? glm::vec3(0.28f, 0.65f, 0.45f) : glm::vec3(1.0f, 0.84f, 0.18f);
        float bob = 1.05f + 0.18f * std::sin(game.simTime * 3.0f + a.id);
        glm::mat4 am = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, bob, 0.0f));
        am = glm::rotate(am, game.simTime * 1.4f + a.id, glm::vec3(0.0f, 1.0f, 0.0f));
        am = glm::rotate(am, 0.78f, glm::vec3(1.0f, 0.0f, 1.0f));
        am = glm::scale(am, glm::vec3(a.scanned ? 0.42f : 0.68f));
        drawMesh(cmd, meshCube, am, glm::vec4(col, a.scanned ? 1.0f : -1.0f));

        if (!a.scanned) {
            glm::mat4 beamM = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, 3.0f, 0.0f));
            beamM = glm::scale(beamM, glm::vec3(0.10f, 6.0f, 0.10f));
            drawMesh(cmd, meshCylinder, beamM, glm::vec4(1.0f, 0.88f, 0.25f, -1.0f));
        }
    }

    // Friendly expedition units
    for (const auto& u : game.units) {
        if (!u.alive) continue;
        if (game.mode == solar::GameMode::FirstPerson && u.id == game.selectedUnit) continue;
        glm::mat4 bodyM = glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(0.0f, 0.65f, 0.0f));
        bodyM = glm::scale(bodyM, glm::vec3(0.62f, 1.3f, 0.62f));
        drawMesh(cmd, meshCylinder, bodyM, glm::vec4(0.18f, 0.56f, 0.96f, 1.0f));

        glm::mat4 headM = glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(0.0f, 1.48f, 0.0f));
        headM = glm::scale(headM, glm::vec3(0.30f));
        drawMesh(cmd, meshSphere, headM, glm::vec4(0.76f, 0.90f, 1.0f, 1.0f));
    }

    // Hostile drones
    for (const auto& d : game.drones) {
        if (!d.alive) continue;
        glm::mat4 dm = glm::translate(glm::mat4(1.0f), d.pos);
        dm = glm::rotate(dm, game.simTime * 2.1f + d.id, glm::vec3(0.0f, 1.0f, 0.0f));
        dm = glm::scale(dm, glm::vec3(0.9f, 0.55f, 0.9f));
        drawMesh(cmd, meshCube, dm, glm::vec4(0.95f, 0.18f, 0.18f, 1.0f));

        glm::mat4 eyeM = glm::translate(glm::mat4(1.0f), d.pos);
        eyeM = glm::scale(eyeM, glm::vec3(0.26f));
        drawMesh(cmd, meshSphere, eyeM, glm::vec4(1.0f, 0.52f, 0.12f, -1.0f));
    }

    // Translucent selection / anomaly rings
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    if (game.mode == solar::GameMode::Tactical) {
        for (const auto& u : game.units) {
            if (!u.alive || !u.selected) continue;
            glm::mat4 sm = glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(0.0f, 0.05f, 0.0f));
            sm = glm::scale(sm, glm::vec3(0.9f));
            drawMesh(cmd, meshSelRing, sm, glm::vec4(0.35f, 0.95f, 1.0f, -1.0f));
        }
    }
    for (const auto& a : game.anomalies) {
        if (a.scanned) continue;
        glm::mat4 ar = glm::translate(glm::mat4(1.0f), a.pos + glm::vec3(0.0f, 0.06f, 0.0f));
        ar = glm::scale(ar, glm::vec3(1.15f + 0.18f * std::sin(game.simTime * 3.5f)));
        drawMesh(cmd, meshSelRing, ar, glm::vec4(1.0f, 0.82f, 0.2f, -1.0f));
    }

    // Grid & lasers
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, linePipeline);
    glm::vec3 gridCol = body.terrainColor * 0.45f + glm::vec3(0.18f);
    drawMesh(cmd, meshGridLine, glm::mat4(1.0f), glm::vec4(gridCol, -1.0f));
    for (const auto& b : game.beams) {
        drawLineSeg(cmd, b.start, b.end, b.color);
    }
}

void SolarSystemApp::buildCommandBuffer(VkCommandBuffer cmd) {
    VkCommandBufferBeginInfo cmdBI = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &cmdBI));

    VkClearValue clearValues[2];
    if (game.mode == solar::GameMode::Strategic) {
        clearValues[0].color = { { 0.015f, 0.018f, 0.032f, 1.0f } };
    } else {
        const auto& sky = game.bodies[game.tacticalBody].skyColor;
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

    // Cross-platform click detection from VulkanExampleBase::mouseState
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
            if (game.mode == solar::GameMode::Strategic) {
                game.handleStrategicClick(r);
            } else if (game.mode == solar::GameMode::Tactical) {
                game.handleTacticalLeftClick(r);
            }
        }
        leftDragging = false;
    }

    if (!rightDown && prevRightDown) {
        if (rightDragging && !uiMouse && glm::length(mpos - rightPressPos) < 6.0f) {
            if (game.mode == solar::GameMode::Tactical) {
                solar::Ray r = game.screenToRay(mpos.x, mpos.y, static_cast<float>(width), static_cast<float>(height));
                game.handleTacticalRightClick(r);
            } else if (game.mode == solar::GameMode::FirstPerson) {
                solar::Ray r{ game.getEvaEyePos(), game.getEvaForward() };
                game.fireEvaPulse(r);
            }
        }
        rightDragging = false;
    }

    // First-person held scanner beam
    if (game.mode == solar::GameMode::FirstPerson && leftDown && !uiMouse) {
        solar::Ray r{ game.getEvaEyePos(), game.getEvaForward() };
        game.fireEvaScanner(dt, r);
    }

    prevLeftDown = leftDown;
    prevRightDown = rightDown;

    // Keyboard movement / zoom / turn
    if (!uiKey) {
        if (game.mode == solar::GameMode::FirstPerson) {
            float fwd = (isKeyDown(KEY_W) ? 1.0f : 0.0f) - (isKeyDown(KEY_S) ? 1.0f : 0.0f);
            float rgt = (isKeyDown(KEY_D) ? 1.0f : 0.0f) - (isKeyDown(KEY_A) ? 1.0f : 0.0f);
            game.updateEvaMovement(dt, fwd, rgt);
            if (isKeyDown(KEY_LEFT) || isKeyDown(KEY_Q)) game.evaYaw += dt * 1.8f;
            if (isKeyDown(KEY_RIGHT)) game.evaYaw -= dt * 1.8f;
            if (isKeyDown(KEY_UP)) game.evaPitch = std::clamp(game.evaPitch + dt * 1.2f, -1.2f, 1.2f);
            if (isKeyDown(KEY_DOWN)) game.evaPitch = std::clamp(game.evaPitch - dt * 1.2f, -1.2f, 1.2f);
            if (isKeyDown(KEY_F)) {
                game.fireEvaPulse({ game.getEvaEyePos(), game.getEvaForward() });
            }
        } else {
            float panSpeed = (game.mode == solar::GameMode::Strategic) ? game.stratDist * 0.65f : 18.0f;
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
                dist = std::clamp(dist, 6.0f, 130.0f);
                tgt.x = std::clamp(tgt.x, -55.0f, 55.0f);
                tgt.z = std::clamp(tgt.z, -55.0f, 55.0f);
            } else {
                dist = std::clamp(dist, 10.0f, 55.0f);
                tgt.x = std::clamp(tgt.x, -22.0f, 22.0f);
                tgt.z = std::clamp(tgt.z, -22.0f, 22.0f);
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
    updateUniforms();
    buildCommandBuffer(drawCmdBuffers[currentBuffer]);

    VulkanExampleBase::submitFrame();
}

void SolarSystemApp::mouseMoved(double x, double y, bool& handled) {
    handled = true; // Keep VulkanExampleBase::camera from overriding our custom camera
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
            float panScale = (game.mode == solar::GameMode::Strategic) ? game.stratDist * 0.002f : 0.04f;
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
                game.tacPitch = std::clamp(game.tacPitch + delta.y * 0.005f, 0.25f, 1.42f);
            }
        }
    } else if (mouseState.buttons.middle) {
        float panScale = (game.mode == solar::GameMode::Strategic) ? game.stratDist * 0.002f : 0.04f;
        float yaw = (game.mode == solar::GameMode::Strategic) ? game.stratYaw : game.tacYaw;
        glm::vec3 rgt(std::cos(yaw), 0.0f, -std::sin(yaw));
        glm::vec3 fwd(-std::sin(yaw), 0.0f, -std::cos(yaw));
        glm::vec3& tgt = (game.mode == solar::GameMode::Strategic) ? game.stratTarget : game.tacTarget;
        tgt += (-rgt * delta.x + fwd * delta.y) * panScale;
    }
}

void SolarSystemApp::keyPressed(uint32_t key) {
    if (key == KEY_E) {
        if (game.mode == solar::GameMode::Tactical) {
            game.enterFirstPerson();
        } else if (game.mode == solar::GameMode::FirstPerson) {
            game.exitFirstPerson();
        }
    } else if (key == KEY_TAB) {
        if (game.mode == solar::GameMode::FirstPerson) {
            game.exitFirstPerson();
        }
    } else if (key == KEY_ESCAPE) {
        if (game.mode == solar::GameMode::FirstPerson) {
            game.exitFirstPerson();
        } else if (game.mode == solar::GameMode::Tactical) {
            game.returnToStrategic();
        }
    } else if (key == KEY_P || key == KEY_SPACE) {
        if (game.mode == solar::GameMode::Strategic) {
            game.timeScale = (game.timeScale == 0) ? 1 : 0;
        }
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
            game.stratDist = std::clamp(game.stratDist * factor, 6.0f, 130.0f);
        } else if (game.mode == solar::GameMode::Tactical) {
            game.tacDist = std::clamp(game.tacDist * factor, 10.0f, 55.0f);
        }
    }
}
#endif

void SolarSystemApp::OnUpdateUIOverlay(vks::UIOverlay* /*overlay*/) {
    ImGuiIO& io = ImGui::GetIO();

    // First-person minimal EVA HUD + crosshair
    if (game.mode == solar::GameMode::FirstPerson) {
        ImDrawList* fg = ImGui::GetOverlayDrawList();
        ImVec2 c(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        ImU32 col = (game.evaScanActive > 0.0f) ? IM_COL32(40, 240, 220, 220) : IM_COL32(255, 220, 120, 200);
        fg->AddLine(ImVec2(c.x - 10, c.y), ImVec2(c.x - 3, c.y), col, 2.0f);
        fg->AddLine(ImVec2(c.x + 3, c.y), ImVec2(c.x + 10, c.y), col, 2.0f);
        fg->AddLine(ImVec2(c.x, c.y - 10), ImVec2(c.x, c.y - 3), col, 2.0f);
        fg->AddLine(ImVec2(c.x, c.y + 3), ImVec2(c.x, c.y + 10), col, 2.0f);

        ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
        ImGui::Begin("EVA HUD", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        const auto& b = game.bodies[game.tacticalBody];
        const auto& u = game.units[game.selectedUnit];
        ImGui::Text("EVA: %s (%s)", b.name.c_str(), b.biome.c_str());
        ImGui::Text("Suit HP: %.0f/%.0f  |  Energy: %.0f%%", u.hp, u.maxHp, u.energy);
        float dist = game.nearestAnomalyDistance();
        if (dist >= 0.0f) {
            ImGui::Text("Nearest Anomaly: %.1f m", dist);
        } else {
            ImGui::Text("All Anomalies Scanned!");
        }
        ImGui::Text("Hostiles: %d  |  Science: %d  Minerals: %d", game.aliveDroneCount(), game.science, game.minerals);
        ImGui::Separator();
        ImGui::Text("WASD: Move | RMB-Drag/Arrows: Look | LMB: Scan | F/RMB: Pulse");
        if (ImGui::Button("Return to Tactical [E/Tab]")) {
            game.exitFirstPerson();
        }
        ImGui::End();
        return;
    }

    // Top-left resource bar
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
    ImGui::Begin("Solar Command", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
    ImGui::Text("Science: %d  |  Fuel: %d  |  Minerals: %d  |  Discovered: %d/%d",
                game.science, game.fuel, game.minerals, game.discoveredCount(), game.landableCount());
    if (game.mode == solar::GameMode::Strategic) {
        ImGui::Text("Speed:");
        ImGui::SameLine();
        if (ImGui::Button(game.timeScale == 0 ? "[Pause]" : "Pause")) game.timeScale = 0;
        ImGui::SameLine();
        if (ImGui::Button(game.timeScale == 1 ? "[1x]" : "1x")) game.timeScale = 1;
        ImGui::SameLine();
        if (ImGui::Button(game.timeScale == 5 ? "[5x]" : "5x")) game.timeScale = 5;
        ImGui::SameLine();
        if (ImGui::Button("Zoom -")) game.stratDist = std::clamp(game.stratDist * 1.18f, 6.0f, 130.0f);
        ImGui::SameLine();
        if (ImGui::Button("Zoom +")) game.stratDist = std::clamp(game.stratDist * 0.84f, 6.0f, 130.0f);
        ImGui::SameLine();
        if (ImGui::Button("Signal/Encounter")) game.triggerSignalEncounter(game.selectedBody);
        if (game.fuel < 15) {
            ImGui::SameLine();
            if (ImGui::Button("Emergency Refuel (+40)")) {
                game.fuel += 40;
                game.lastLog = "Emergency tanker delivered +40 Fuel.";
            }
        }
        ImGui::TextDisabled("LMB: Select | RMB-Drag: Orbit | WASD/MMB: Pan | Z/X: Zoom");
    } else {
        const auto& b = game.bodies[game.tacticalBody];
        ImGui::Text("Surface: %s (%s) | Anomalies: %d/%d | Hostiles: %d",
                    b.name.c_str(), b.biome.c_str(),
                    game.scannedAnomalyCount(), static_cast<int>(game.anomalies.size()),
                    game.aliveDroneCount());
        if (ImGui::Button("Return to Orbit [Esc]")) game.returnToStrategic();
        ImGui::SameLine();
        if (ImGui::Button("EVA First-Person [E]")) game.enterFirstPerson();
        ImGui::SameLine();
        if (ImGui::Button("Spawn Signal/Skirmish")) game.spawnEncounterInTactical();
        ImGui::TextDisabled("LMB: Select Unit | RMB: Move/Scan/Attack | E: EVA");
    }
    ImGui::TextWrapped("%s", game.lastLog.c_str());
    ImGui::End();

    // Right inspector panel
    if (game.mode == solar::GameMode::Strategic) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 285.0f, 12.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(273.0f, 0.0f), ImGuiCond_Always);
        ImGui::Begin("World Inspector", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        const auto& b = game.bodies[game.selectedBody];
        const char* st = (b.state == solar::BodyState::Outpost) ? "Outpost"
                       : (b.state == solar::BodyState::Scanned) ? "Scanned" : "Unexplored";
        ImGui::Text("%s", b.name.c_str());
        ImGui::TextDisabled("%s | %s", b.biome.c_str(), st);
        ImGui::TextWrapped("%s", b.note.c_str());
        ImGui::Separator();

        if (b.landable) {
            int cost = game.fuelCostTo(game.selectedBody);
            ImGui::Text("Transit Fuel Cost: %d", cost);
            if (!game.ship.active) {
                if (ImGui::Button("Dispatch Ship")) game.dispatchShip(game.selectedBody);
            } else {
                ImGui::Text("Ship en route to %s (%.0f%%)",
                            game.bodies[game.ship.targetIndex].name.c_str(),
                            game.ship.progress * 100.0f);
            }
            if (b.state == solar::BodyState::Scanned) {
                std::string btn = "Build Outpost (" + std::to_string(b.outpostCostMin) + " Min)";
                if (ImGui::Button(btn.c_str())) game.buildOutpost(game.selectedBody);
            }
            if (b.state != solar::BodyState::Unexplored) {
                if (ImGui::Button(b.hasSignal ? "Respond to Signal (Skirmish)" : "Land & Explore")) {
                    game.launchTactical(game.selectedBody, b.hasSignal);
                }
            }
        } else {
            ImGui::TextDisabled("Unlandable star — solar telemetry only.");
        }

        if (ImGui::Button("Focus Camera")) {
            game.stratTarget = b.worldPos;
            game.stratDist = std::clamp(b.radius * 7.5f + 5.0f, 8.0f, 26.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset View")) {
            game.stratTarget = glm::vec3(0.0f);
            game.stratDist = 56.0f;
            game.stratPitch = 0.58f;
        }
        ImGui::End();
    } else if (game.mode == solar::GameMode::Tactical) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 245.0f, 12.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(233.0f, 0.0f), ImGuiCond_Always);
        ImGui::Begin("Expedition Squad", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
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
        ImGui::Text("Anomalies:");
        for (const auto& a : game.anomalies) {
            if (a.scanned) {
                ImGui::TextDisabled("[OK] %s", a.label.c_str());
            } else {
                ImGui::Text("[  ] %s (%.0f%%)", a.label.c_str(), a.scanProgress * 100.0f);
            }
        }
        ImGui::End();
    }
}
