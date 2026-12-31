#include "Renderer.h"
#include "ProceduralTextures.hpp"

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
        meshCone.destroy();
        meshPlumeCone.destroy();
        meshBoulderA.destroy();
        meshBoulderB.destroy();
        meshSpire.destroy();
        meshArch.destroy();
        meshTerrain.destroy();
        meshCloudSea.destroy();
        meshLiquidSea.destroy();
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

        for (auto& b : particleVB) b.destroy();
        for (auto& b : particleIB) b.destroy();
        for (auto& b : trackVB) b.destroy();
        for (auto& b : trackIB) b.destroy();
        for (auto& ub : uniformBuffers) ub.destroy();

        if (texSampler != VK_NULL_HANDLE) vkDestroySampler(device, texSampler, nullptr);
        if (albedoView != VK_NULL_HANDLE) vkDestroyImageView(device, albedoView, nullptr);
        if (albedoImage != VK_NULL_HANDLE) vkDestroyImage(device, albedoImage, nullptr);
        if (albedoMemory != VK_NULL_HANDLE) vkFreeMemory(device, albedoMemory, nullptr);
        if (normalView != VK_NULL_HANDLE) vkDestroyImageView(device, normalView, nullptr);
        if (normalImage != VK_NULL_HANDLE) vkDestroyImage(device, normalImage, nullptr);
        if (normalMemory != VK_NULL_HANDLE) vkFreeMemory(device, normalMemory, nullptr);

        if (shadowSampler != VK_NULL_HANDLE) vkDestroySampler(device, shadowSampler, nullptr);
        if (shadowFramebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(device, shadowFramebuffer, nullptr);
        if (shadowRenderPass != VK_NULL_HANDLE) vkDestroyRenderPass(device, shadowRenderPass, nullptr);
        if (shadowView != VK_NULL_HANDLE) vkDestroyImageView(device, shadowView, nullptr);
        if (shadowImage != VK_NULL_HANDLE) vkDestroyImage(device, shadowImage, nullptr);
        if (shadowMemory != VK_NULL_HANDLE) vkFreeMemory(device, shadowMemory, nullptr);

        if (shadowPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, shadowPipeline, nullptr);
        if (triPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, triPipeline, nullptr);
        if (alphaPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, alphaPipeline, nullptr);
        if (additivePipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, additivePipeline, nullptr);
        if (linePipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, linePipeline, nullptr);
        if (pipelineLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        if (descriptorSetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
    }
}

uint32_t SolarSystemApp::findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return 0;
}

uint32_t SolarSystemApp::findGraphicsQueueFamily() const {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, nullptr);
    std::vector<VkQueueFamilyProperties> fams(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, fams.data());
    for (uint32_t i = 0; i < count; ++i) {
        if (fams[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) return i;
    }
    return 0;
}

float SolarSystemApp::glowScale() const {
    if (game.graphicsPreset == 0) return 0.55f;
    if (game.graphicsPreset == 1) return 0.82f;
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

void SolarSystemApp::createTextureArrays() {
    auto pack = solar::generateProceduralTexturePack();
    const uint32_t N = solar::TextureArrayPack::kSize;
    const uint32_t M = solar::TextureArrayPack::kMipLevels;
    const uint32_t L = solar::TextureArrayPack::kLayers;

    uint32_t qFam = findGraphicsQueueFamily();
    VkCommandPoolCreateInfo cpCI{};
    cpCI.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpCI.queueFamilyIndex = qFam;
    cpCI.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    VkCommandPool tempPool = VK_NULL_HANDLE;
    VK_CHECK_RESULT(vkCreateCommandPool(device, &cpCI, nullptr, &tempPool));

    auto uploadArray = [&](VkImage& img, VkDeviceMemory& mem, VkImageView& view, const std::vector<uint8_t>& data) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_R8G8B8A8_UNORM;
        ici.extent = { N, N, 1 };
        ici.mipLevels = M;
        ici.arrayLayers = L;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VK_CHECK_RESULT(vkCreateImage(device, &ici, nullptr, &img));

        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(device, img, &mr);
        VkMemoryAllocateInfo mai{};
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = findMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &mem));
        VK_CHECK_RESULT(vkBindImageMemory(device, img, mem, 0));

        vks::Buffer staging{};
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &staging, data.size(), const_cast<uint8_t*>(data.data())));

        VkCommandBufferAllocateInfo cbAI{};
        cbAI.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cbAI.commandPool = tempPool;
        cbAI.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbAI.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VK_CHECK_RESULT(vkAllocateCommandBuffers(device, &cbAI, &cmd));

        VkCommandBufferBeginInfo bi = vks::initializers::commandBufferBeginInfo();
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &bi));

        VkImageMemoryBarrier toDst{};
        toDst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.image = img;
        toDst.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, M, 0, L };
        toDst.srcAccessMask = 0;
        toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toDst);

        std::vector<VkBufferImageCopy> copies;
        copies.reserve(L * M);
        for (uint32_t layer = 0; layer < L; ++layer) {
            for (uint32_t m = 0; m < M; ++m) {
                uint32_t w = N >> m;
                VkBufferImageCopy c{};
                c.bufferOffset = pack.mipByteOffsets[layer * M + m];
                c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, layer, 1 };
                c.imageExtent = { w, w, 1 };
                copies.push_back(c);
            }
        }
        vkCmdCopyBufferToImage(cmd, staging.buffer, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<uint32_t>(copies.size()), copies.data());

        VkImageMemoryBarrier toRead{};
        toRead.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toRead.image = img;
        toRead.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, M, 0, L };
        toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toRead);

        VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
        VkSubmitInfo si = vks::initializers::submitInfo();
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        VK_CHECK_RESULT(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
        VK_CHECK_RESULT(vkQueueWaitIdle(queue));
        staging.destroy();

        VkImageViewCreateInfo ivCI{};
        ivCI.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivCI.image = img;
        ivCI.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        ivCI.format = VK_FORMAT_R8G8B8A8_UNORM;
        ivCI.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, M, 0, L };
        VK_CHECK_RESULT(vkCreateImageView(device, &ivCI, nullptr, &view));
    };

    uploadArray(albedoImage, albedoMemory, albedoView, pack.albedoData);
    uploadArray(normalImage, normalMemory, normalView, pack.normalData);
    vkDestroyCommandPool(device, tempPool, nullptr);

    VkSamplerCreateInfo sCI{};
    sCI.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sCI.magFilter = VK_FILTER_LINEAR;
    sCI.minFilter = VK_FILTER_LINEAR;
    sCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sCI.minLod = 0.0f;
    sCI.maxLod = static_cast<float>(M - 1);
    if (vulkanDevice->features.samplerAnisotropy) {
        sCI.anisotropyEnable = VK_TRUE;
        sCI.maxAnisotropy = std::min(8.0f, vulkanDevice->properties.limits.maxSamplerAnisotropy);
    }
    VK_CHECK_RESULT(vkCreateSampler(device, &sCI, nullptr, &texSampler));
}

void SolarSystemApp::createShadowResources() {
    auto supportsShadow = [&](VkFormat fmt) {
        VkFormatProperties fp{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice, fmt, &fp);
        VkFormatFeatureFlags req = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        return (fp.optimalTilingFeatures & req) == req;
    };
    shadowFormat = supportsShadow(VK_FORMAT_D32_SFLOAT) ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_D16_UNORM;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = shadowFormat;
    ici.extent = { kShadowRes, kShadowRes, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ici, nullptr, &shadowImage));

    VkMemoryRequirements mr{};
    vkGetImageMemoryRequirements(device, shadowImage, &mr);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = findMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &shadowMemory));
    VK_CHECK_RESULT(vkBindImageMemory(device, shadowImage, shadowMemory, 0));

    VkImageViewCreateInfo ivCI{};
    ivCI.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivCI.image = shadowImage;
    ivCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivCI.format = shadowFormat;
    ivCI.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
    VK_CHECK_RESULT(vkCreateImageView(device, &ivCI, nullptr, &shadowView));

    VkSamplerCreateInfo sCI{};
    sCI.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sCI.magFilter = VK_FILTER_LINEAR;
    sCI.minFilter = VK_FILTER_LINEAR;
    sCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sCI.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    sCI.maxLod = 1.0f;
    VK_CHECK_RESULT(vkCreateSampler(device, &sCI, nullptr, &shadowSampler));

    VkAttachmentDescription depthAtt{};
    depthAtt.format = shadowFormat;
    depthAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference depthRef{ 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthRef;

    std::array<VkSubpassDependency, 2> deps{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    deps[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    deps[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    deps[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    VkRenderPassCreateInfo rpCI{};
    rpCI.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpCI.attachmentCount = 1;
    rpCI.pAttachments = &depthAtt;
    rpCI.subpassCount = 1;
    rpCI.pSubpasses = &subpass;
    rpCI.dependencyCount = static_cast<uint32_t>(deps.size());
    rpCI.pDependencies = deps.data();
    VK_CHECK_RESULT(vkCreateRenderPass(device, &rpCI, nullptr, &shadowRenderPass));

    VkFramebufferCreateInfo fbCI{};
    fbCI.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbCI.renderPass = shadowRenderPass;
    fbCI.attachmentCount = 1;
    fbCI.pAttachments = &shadowView;
    fbCI.width = kShadowRes;
    fbCI.height = kShadowRes;
    fbCI.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbCI, nullptr, &shadowFramebuffer));
}

void SolarSystemApp::createMeshes() {
    meshSphere = uploadMesh(solar::makeSphere(32, 56));
    meshVisor = uploadMesh(solar::makeVisorArc(4, 12));
    meshCube = uploadMesh(solar::makeCube());
    meshOcta = uploadMesh(solar::makeOctahedron());
    meshCylinder = uploadMesh(solar::makeCylinder(16));
    meshCone = uploadMesh(solar::makeFrustum(0.55f, 0.0f, 18));
    meshPlumeCone = uploadMesh(solar::makeFrustum(0.32f, 2.35f, 24));
    meshBoulderA = uploadMesh(solar::makeBoulder(73, 0.78f, 0.34f));
    meshBoulderB = uploadMesh(solar::makeBoulder(191, 0.96f, 0.28f));
    meshSpire = uploadMesh(solar::makeBoulder(317, 1.55f, 0.38f));
    meshArch = uploadMesh(solar::makeTunnelArch(4.2f, 6.8f, 4.6f, 20));
    meshCloudSea = uploadMesh(solar::makeFlatGridPlane(175.0f, -11.5f, 24));
    meshLiquidSea = uploadMesh(solar::makeFlatGridPlane(135.0f, 0.0f, 40));
    meshShadowQuad = uploadMesh(solar::makeShadowQuad());
    meshSaturnRing = uploadMesh(solar::makeFlatRing(1.48f, 2.55f, 96));
    meshUranusRing = uploadMesh(solar::makeFlatRing(1.12f, 1.46f, 64));
    meshSelRing = uploadMesh(solar::makeFlatRing(0.88f, 1.02f, 48));
    meshBelt = uploadMesh(solar::makeAsteroidBelt(14.8f, 17.4f, 260, 2026));
    meshStarsWhite = uploadMesh(solar::makeStarfield(168.0f, 520, 0.14f, 0.34f, 101));
    meshStarsBlue  = uploadMesh(solar::makeStarfield(166.0f, 220, 0.16f, 0.38f, 202));
    meshStarsAmber = uploadMesh(solar::makeStarfield(164.0f, 160, 0.15f, 0.36f, 303));
    meshCircleLine = uploadMesh(solar::makeCircleLine(112));
    meshUnitLine = uploadMesh(solar::makeUnitLine());
    rebuildTerrainMesh();
}

void SolarSystemApp::rebuildTerrainMesh() {
    if (device != VK_NULL_HANDLE) vkDeviceWaitIdle(device);
    meshTerrain.destroy();
    int bodyIdx = game.tacticalBody;
    auto hfn = [this, bodyIdx](float x, float z) { return game.sampleTerrainHeight(x, z, bodyIdx); };
    auto nfn = [this, bodyIdx](float x, float z) { return game.sampleTerrainNormal(x, z, bodyIdx); };
    meshTerrain = uploadMesh(solar::makeHeightmapMesh(155.0f, 160, hfn, nfn, true));
    game.terrainDirty = false;
}

void SolarSystemApp::createParticleBuffers() {
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &particleVB[i], kMaxParticles * 4 * sizeof(solar::Vertex)));
        VK_CHECK_RESULT(particleVB[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &particleIB[i], kMaxParticles * 6 * sizeof(uint32_t)));
        VK_CHECK_RESULT(particleIB[i].map());
    }
    scratchVerts.reserve(kMaxParticles * 4);
    scratchIndices.reserve(kMaxParticles * 6);
    particles.reserve(kMaxParticles);
}

void SolarSystemApp::createTrackBuffers() {
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &trackVB[i], kMaxTracks * 4 * sizeof(solar::Vertex)));
        VK_CHECK_RESULT(trackVB[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &trackIB[i], kMaxTracks * 6 * sizeof(uint32_t)));
        VK_CHECK_RESULT(trackIB[i].map());
    }
    trackScratchVerts.reserve(kMaxTracks * 4);
    trackScratchIndices.reserve(kMaxTracks * 6);
}

void SolarSystemApp::updateTrackBuffers() {
    if (game.tracksDirty) {
        trackScratchVerts.clear();
        trackScratchIndices.clear();
        size_t count = std::min(game.tracks.size(), static_cast<size_t>(kMaxTracks));
        for (size_t i = 0; i < count; ++i) {
            const auto& tm = game.tracks[i];
            glm::vec3 fwd(-std::sin(tm.yaw), 0.0f, -std::cos(tm.yaw));
            glm::vec3 rgt(std::cos(tm.yaw), 0.0f, -std::sin(tm.yaw));
            rgt = glm::normalize(rgt - tm.normal * glm::dot(rgt, tm.normal));
            fwd = glm::normalize(glm::cross(tm.normal, rgt));

            glm::vec3 rx = rgt * tm.halfWidth;
            glm::vec3 fz = fwd * tm.halfLength;
            uint32_t base = static_cast<uint32_t>(trackScratchVerts.size());
            trackScratchVerts.push_back({ tm.pos - rx - fz, tm.normal, { 0.0f, 0.0f } });
            trackScratchVerts.push_back({ tm.pos + rx - fz, tm.normal, { 1.0f, 0.0f } });
            trackScratchVerts.push_back({ tm.pos + rx + fz, tm.normal, { 1.0f, 1.0f } });
            trackScratchVerts.push_back({ tm.pos - rx + fz, tm.normal, { 0.0f, 1.0f } });
            trackScratchIndices.push_back(base + 0);
            trackScratchIndices.push_back(base + 1);
            trackScratchIndices.push_back(base + 2);
            trackScratchIndices.push_back(base + 0);
            trackScratchIndices.push_back(base + 2);
            trackScratchIndices.push_back(base + 3);
        }
        trackIndexCount = static_cast<uint32_t>(trackScratchIndices.size());
        game.tracksDirty = false;
    }

    if (trackIndexCount > 0) {
        std::memcpy(trackVB[currentBuffer].mapped, trackScratchVerts.data(),
                    trackScratchVerts.size() * sizeof(solar::Vertex));
        std::memcpy(trackIB[currentBuffer].mapped, trackScratchIndices.data(),
                    trackScratchIndices.size() * sizeof(uint32_t));
    }
}

void SolarSystemApp::drawTracks(VkCommandBuffer cmd) {
    if (trackIndexCount == 0) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &trackVB[currentBuffer].buffer, &offset);
    vkCmdBindIndexBuffer(cmd, trackIB[currentBuffer].buffer, 0, VK_INDEX_TYPE_UINT32);
    SolarPushConstants pc{
        glm::mat4(1.0f),
        glm::vec4(0.04f, 0.035f, 0.035f, 0.50f),
        glm::vec4(-1.0f, 1.0f, 0.95f, 11.0f)
    };
    vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
    vkCmdDrawIndexed(cmd, trackIndexCount, 1, 0, 0, 0);
}

void SolarSystemApp::updateParticles(float dt) {
    uint32_t cap = (game.graphicsPreset == 0) ? 100u : (game.graphicsPreset == 1) ? 260u : kMaxParticles;
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);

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

    spawnTimer += dt;
    if (game.mode == solar::GameMode::Strategic) {
        while (spawnTimer >= 0.045f && particles.size() < cap) {
            spawnTimer -= 0.045f;
            glm::vec3 dir = glm::normalize(glm::vec3(u(pRng), u(pRng) * 0.7f, u(pRng)));
            Particle p;
            p.pos = dir * (2.3f + u01(pRng) * 0.8f);
            p.vel = dir * (0.6f + u01(pRng) * 1.1f);
            p.maxLife = 1.6f + u01(pRng) * 1.4f;
            p.life = p.maxLife;
            p.size = 0.20f + u01(pRng) * 0.26f;
            p.group = 0;
            particles.push_back(p);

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
        int coolDust = (game.tacticalBody == 8 || game.tacticalBody == 11 || game.tacticalBody == 12 || game.tacticalBody == 13) ? 1 : 0;

        while (spawnTimer >= 0.022f && particles.size() < cap) {
            spawnTimer -= 0.022f;

            // Europa MASSIVE active 24m cryo-geyser eruption right at (-2, -8)!
            if (game.tacticalBody == 8 && particles.size() < cap) {
                float gy = game.sampleTerrainHeight(-2.0f, -8.0f, 8);
                for (int k = 0; k < 3 && particles.size() < cap; ++k) {
                    Particle gp;
                    gp.pos = { -2.0f + u(pRng) * 0.7f, gy + 0.6f, -8.0f + u(pRng) * 0.7f };
                    gp.vel = { u(pRng) * 1.4f, 9.5f + u01(pRng) * 7.5f, u(pRng) * 1.4f };
                    gp.maxLife = 1.8f + u01(pRng) * 1.4f;
                    gp.life = gp.maxLife;
                    gp.size = 0.55f + u01(pRng) * 0.95f;
                    gp.group = 1;
                    particles.push_back(gp);
                }
            }

            // Io molten caldera magma sparks!
            if (game.tacticalBody == 7 && particles.size() < cap) {
                Particle lp;
                lp.pos = { 8.0f + u(pRng) * 6.5f, -1.25f, -9.0f + u(pRng) * 6.5f };
                lp.vel = { u(pRng) * 0.8f, 2.4f + u01(pRng) * 3.0f, u(pRng) * 0.8f };
                lp.maxLife = 1.3f + u01(pRng) * 1.2f;
                lp.life = lp.maxLife;
                lp.size = 0.16f + u01(pRng) * 0.20f;
                lp.group = 0;
                particles.push_back(lp);
            }

            // Titan methane rain drizzle / Mars blowing red dust (skip ambient dust on airless Moon/Mercury/Charon!)
            if (game.tacticalBody != 1 && game.tacticalBody != 4 && game.tacticalBody != 14) {
                float px = cam.x + u(pRng) * 28.0f;
                float pz = cam.z + u(pRng) * 28.0f;
                float py = game.sampleTerrainHeight(px, pz, game.tacticalBody) + 0.4f + u01(pRng) * 8.5f;
                Particle p;
                p.pos = { px, py, pz };
                p.vel = (game.tacticalBody == 10)
                    ? glm::vec3(0.8f + u01(pRng) * 0.8f, -2.4f - u01(pRng) * 1.5f, 0.2f * u(pRng))
                    : glm::vec3(1.6f + u01(pRng) * 2.0f, 0.12f + u(pRng) * 0.25f, 0.35f * u(pRng));
                p.maxLife = 2.0f + u01(pRng) * 1.8f;
                p.life = p.maxLife;
                p.size = 0.09f + u01(pRng) * 0.15f;
                p.group = coolDust;
                particles.push_back(p);
            }
        }
    }

    for (auto& p : particles) {
        p.pos += p.vel * dt;
        p.life -= dt;
    }
    particles.erase(
        std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.life <= 0.0f; }),
        particles.end());
    if (particles.size() > cap) particles.resize(cap);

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
            scratchVerts.push_back({ p.pos - rx - uy, { -1.0f, -1.0f, alpha }, { 0.0f, 0.0f } });
            scratchVerts.push_back({ p.pos + rx - uy, {  1.0f, -1.0f, alpha }, { 1.0f, 0.0f } });
            scratchVerts.push_back({ p.pos + rx + uy, {  1.0f,  1.0f, alpha }, { 1.0f, 1.0f } });
            scratchVerts.push_back({ p.pos - rx + uy, { -1.0f,  1.0f, alpha }, { 0.0f, 1.0f } });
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
        std::memcpy(particleVB[currentBuffer].mapped, scratchVerts.data(), scratchVerts.size() * sizeof(solar::Vertex));
        std::memcpy(particleIB[currentBuffer].mapped, scratchIndices.data(), scratchIndices.size() * sizeof(uint32_t));
    }
}

void SolarSystemApp::drawParticles(VkCommandBuffer cmd) {
    if (warmIndexCount == 0 && coolIndexCount == 0) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &particleVB[currentBuffer].buffer, &offset);
    vkCmdBindIndexBuffer(cmd, particleIB[currentBuffer].buffer, 0, VK_INDEX_TYPE_UINT32);

    glm::vec3 warmCol = (game.mode == solar::GameMode::Strategic)
        ? glm::vec3(1.0f, 0.72f, 0.25f)
        : game.bodies[game.tacticalBody].atmoColor * 0.75f + glm::vec3(0.25f, 0.20f, 0.10f);
    glm::vec3 coolCol = (game.mode == solar::GameMode::Strategic)
        ? glm::vec3(0.32f, 0.88f, 1.0f)
        : glm::vec3(0.75f, 0.94f, 1.0f);

    if (warmIndexCount > 0) {
        SolarPushConstants pc{ glm::mat4(1.0f), glm::vec4(warmCol, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 5.0f) };
        vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDrawIndexed(cmd, warmIndexCount, 1, 0, 0, 0);
    }
    if (coolIndexCount > 0) {
        SolarPushConstants pc{ glm::mat4(1.0f), glm::vec4(coolCol, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 5.0f) };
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
    std::array<VkDescriptorPoolSize, 2> poolSizes = {
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames),
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, maxConcurrentFrames * 3)
    };
    VkDescriptorPoolCreateInfo poolInfo = vks::initializers::descriptorPoolCreateInfo(
        static_cast<uint32_t>(poolSizes.size()), poolSizes.data(), maxConcurrentFrames);
    VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool));

    std::array<VkDescriptorSetLayoutBinding, 4> bindings = {
        vks::initializers::descriptorSetLayoutBinding(
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(
            VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(
            VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            VK_SHADER_STAGE_FRAGMENT_BIT, 2),
        vks::initializers::descriptorSetLayoutBinding(
            VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            VK_SHADER_STAGE_FRAGMENT_BIT, 3)
    };
    VkDescriptorSetLayoutCreateInfo layoutInfo = vks::initializers::descriptorSetLayoutCreateInfo(
        bindings.data(), static_cast<uint32_t>(bindings.size()));
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout));

    VkDescriptorImageInfo albInfo{ texSampler, albedoView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo nrmInfo{ texSampler, normalView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo shdInfo{ shadowSampler, shadowView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VkDescriptorSetAllocateInfo allocInfo = vks::initializers::descriptorSetAllocateInfo(
            descriptorPool, &descriptorSetLayout, 1);
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &allocInfo, &descriptorSets[i]));
        std::array<VkWriteDescriptorSet, 4> writes = {
            vks::initializers::writeDescriptorSet(descriptorSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor),
            vks::initializers::writeDescriptorSet(descriptorSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &albInfo),
            vks::initializers::writeDescriptorSet(descriptorSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &nrmInfo),
            vks::initializers::writeDescriptorSet(descriptorSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3, &shdInfo)
        };
        vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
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

    std::array<VkVertexInputAttributeDescription, 3> attrs{};
    attrs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(solar::Vertex, pos) };
    attrs[1] = { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(solar::Vertex, normal) };
    attrs[2] = { 2, 0, VK_FORMAT_R32G32_SFLOAT,    offsetof(solar::Vertex, uv) };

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

    VkVertexInputAttributeDescription shAttr = attrs[0];
    VkPipelineVertexInputStateCreateInfo viShadow = vks::initializers::pipelineVertexInputStateCreateInfo();
    viShadow.vertexBindingDescriptionCount = 1;
    viShadow.pVertexBindingDescriptions = &binding;
    viShadow.vertexAttributeDescriptionCount = 1;
    viShadow.pVertexAttributeDescriptions = &shAttr;

    VkPipelineRasterizationStateCreateInfo rsShadow = rs;
    rsShadow.depthBiasEnable = VK_TRUE;
    VkPipelineColorBlendStateCreateInfo cbShadow{};
    cbShadow.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cbShadow.attachmentCount = 0;
    cbShadow.pAttachments = nullptr;

    std::array<VkDynamicState, 3> dynShadowStates = {
        VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS
    };
    VkPipelineDynamicStateCreateInfo dynShadow =
        vks::initializers::pipelineDynamicStateCreateInfo(dynShadowStates.data(), static_cast<uint32_t>(dynShadowStates.size()), 0);

    VkPipelineShaderStageCreateInfo shStage = loadShader("./shaders/spv/shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT);
    VkGraphicsPipelineCreateInfo shPCI = vks::initializers::pipelineCreateInfo(pipelineLayout, shadowRenderPass, 0);
    shPCI.pVertexInputState = &viShadow;
    shPCI.pInputAssemblyState = &iaTri;
    shPCI.pRasterizationState = &rsShadow;
    shPCI.pColorBlendState = &cbShadow;
    shPCI.pDepthStencilState = &dsOpaque;
    shPCI.pViewportState = &vp;
    shPCI.pMultisampleState = &ms;
    shPCI.pDynamicState = &dynShadow;
    shPCI.stageCount = 1;
    shPCI.pStages = &shStage;
    VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &shPCI, nullptr, &shadowPipeline));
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
    createTextureArrays();
    createShadowResources();
    createMeshes();
    createParticleBuffers();
    createTrackBuffers();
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
        currentLightSpaceVP = glm::mat4(1.0f);
        ubo.lightSpaceVP = currentLightSpaceVP;
        ubo.lightDir = glm::vec4(0.0f, 1.0f, 0.0f, 1.0f);
        ubo.fogColor = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
        ubo.params = glm::vec4(game.simTime, 1.0f, 0.0f, 0.0f);
        ubo.params2 = glm::vec4(0.0f, glowScale(), 0.0f, static_cast<float>(game.graphicsPreset));
        ubo.spotPos = glm::vec4(0.0f);
        ubo.spotDir = glm::vec4(0.0f, 0.0f, -1.0f, 0.88f);
    } else {
        const auto& b = game.bodies[game.tacticalBody];
        glm::vec3 ldir = glm::normalize(b.lightDir);

        // Focused tight shadow frustum centered near camera/target + texel snapping (zero staircases!)
        glm::vec3 focus = (game.mode == solar::GameMode::FirstPerson)
            ? (game.getEvaEyePos() + game.getEvaForward() * 8.0f)
            : game.tacTarget;
        const float halfBox = 28.0f;
        glm::mat4 lViewRaw = glm::lookAt(focus + ldir * 75.0f, focus, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::vec4 originLS = lViewRaw * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        float texelSize = (halfBox * 2.0f) / static_cast<float>(kShadowRes);
        glm::vec3 snapFocus = focus;
        (void)originLS;
        snapFocus.x = std::floor(snapFocus.x / texelSize) * texelSize;
        snapFocus.y = std::floor(snapFocus.y / texelSize) * texelSize;
        snapFocus.z = std::floor(snapFocus.z / texelSize) * texelSize;
        glm::mat4 lView = glm::lookAt(snapFocus + ldir * 75.0f, snapFocus, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 lProj = glm::ortho(-halfBox, halfBox, -halfBox, halfBox, 1.0f, 155.0f);
        currentLightSpaceVP = lProj * lView;

        ubo.lightSpaceVP = currentLightSpaceVP;
        ubo.lightDir = glm::vec4(ldir, 0.0f);
        float fogDens = (game.tacticalBody == 10) ? 0.0210f
                      : (game.tacticalBody == 2)  ? 0.0150f
                      : (game.tacticalBody == 4 || game.tacticalBody == 1 || game.tacticalBody == 14) ? 0.0065f
                      : 0.0105f;
        ubo.fogColor = glm::vec4(b.horizonColor, fogDens);

        float fx = 0.0f, fz = 0.0f;
        if (game.selectedUnit >= 0 && game.selectedUnit < static_cast<int>(game.units.size())) {
            fx = game.units[game.selectedUnit].pos.x;
            fz = game.units[game.selectedUnit].pos.z;
        }
        float lightning = 0.0f;
        if (b.isVenusAerostat) {
            float cyc = std::fmod(game.simTime * 0.45f, 1.0f);
            if (cyc > 0.86f) {
                lightning = std::pow(std::sin((cyc - 0.86f) / 0.14f * glm::pi<float>()), 4.0f) * 1.4f;
            }
        }
        ubo.params = glm::vec4(game.simTime, static_cast<float>(game.tacticalBody + 1), fx, fz);
        ubo.params2 = glm::vec4(
            (game.mode == solar::GameMode::Tactical) ? 1.0f : 0.0f,
            glowScale(),
            lightning,
            static_cast<float>(game.graphicsPreset));

        // Spotlight from active EVA suit lamp OR Rover LED headlights (vital inside Lunar Lava Tube!)
        if (game.mode == solar::GameMode::FirstPerson && game.evaFlashlight) {
            ubo.spotPos = glm::vec4(game.getEvaEyePos(), 1.0f);
            ubo.spotDir = glm::vec4(game.getEvaForward(), 0.87f);
        } else if (game.units.size() > 3 && game.units[3].alive) {
            const auto& rov = game.units[3];
            glm::vec3 fwd(-std::sin(rov.yaw), -0.14f, -std::cos(rov.yaw));
            ubo.spotPos = glm::vec4(rov.pos + glm::vec3(0.0f, 0.72f, 0.0f) + fwd * 0.7f, 0.75f);
            ubo.spotDir = glm::vec4(glm::normalize(fwd), 0.86f);
        } else {
            ubo.spotPos = glm::vec4(0.0f);
            ubo.spotDir = glm::vec4(0.0f, 0.0f, -1.0f, 0.88f);
        }

        for (int i = 0; i < 4; ++i) {
            if (i < static_cast<int>(game.sites.size()) && !game.sites[i].scanned) {
                ubo.anomalyPos[i] = glm::vec4(game.sites[i].pos, 0.45f);
            } else {
                ubo.anomalyPos[i] = glm::vec4(0.0f);
            }
        }
    }
    std::memcpy(uniformBuffers[currentBuffer].mapped, &ubo, sizeof(ubo));
}

void SolarSystemApp::drawMesh(VkCommandBuffer cmd, const GpuMesh& mesh, const glm::mat4& model,
                              const glm::vec4& color, const glm::vec4& matParams) {
    SolarPushConstants pc{ model, color, matParams };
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
    drawMesh(cmd, meshUnitLine, m * basis, glm::vec4(color, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 1.0f));
}

void SolarSystemApp::drawContactShadow(VkCommandBuffer cmd, const glm::vec3& pos, float radius) {
    float ty = game.sampleTerrainHeight(pos.x, pos.z, game.tacticalBody);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, ty + 0.045f, pos.z));
    m = glm::scale(m, glm::vec3(radius));
    drawMesh(cmd, meshShadowQuad, m, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.9f, 4.0f));
}

void SolarSystemApp::drawAstronaut(VkCommandBuffer cmd, const solar::Unit& u) {
    float bob = u.moving ? std::abs(std::sin(u.walkPhase)) * 0.06f : 0.0f;
    glm::mat4 root = glm::translate(glm::mat4(1.0f), u.pos);
    root = glm::rotate(root, u.yaw, glm::vec3(0.0f, 1.0f, 0.0f));

    glm::vec4 suitWhite(0.86f, 0.90f, 0.95f, 1.0f);
    glm::vec4 accentBlue(0.14f, 0.50f, 0.86f, 1.0f);
    glm::vec4 darkJoint(0.22f, 0.26f, 0.32f, 1.0f);
    glm::vec4 matSuit(-1.0f, 1.0f, 0.42f, 0.0f);
    glm::vec4 matGlow(-1.0f, 1.0f, 0.15f, 1.0f);

    float swing = u.moving ? std::sin(u.walkPhase) * 0.32f : 0.0f;
    for (int side : { -1, 1 }) {
        float sx = side * 0.14f;
        float legAng = side * swing;
        glm::mat4 legM = glm::translate(root, glm::vec3(sx, 0.55f, 0.0f));
        legM = glm::rotate(legM, legAng, glm::vec3(1.0f, 0.0f, 0.0f));
        legM = glm::translate(legM, glm::vec3(0.0f, -0.24f, 0.0f));
        drawMesh(cmd, meshCylinder, glm::scale(legM, glm::vec3(0.17f, 0.52f, 0.19f)), suitWhite, matSuit);
        glm::mat4 bootM = glm::translate(legM, glm::vec3(0.0f, -0.25f, -0.04f));
        drawMesh(cmd, meshCube, glm::scale(bootM, glm::vec3(0.20f, 0.12f, 0.28f)), darkJoint, matSuit);

        glm::mat4 armM = glm::translate(root, glm::vec3(side * 0.32f, 1.05f + bob, 0.0f));
        armM = glm::rotate(armM, -legAng * 0.8f, glm::vec3(1.0f, 0.0f, 0.0f));
        armM = glm::translate(armM, glm::vec3(0.0f, -0.20f, 0.0f));
        drawMesh(cmd, meshCylinder, glm::scale(armM, glm::vec3(0.13f, 0.44f, 0.13f)), suitWhite, matSuit);
    }

    glm::mat4 body = glm::translate(root, glm::vec3(0.0f, bob, 0.0f));
    drawMesh(cmd, meshCube, glm::scale(glm::translate(body, { 0.0f, 0.86f, 0.0f }), { 0.48f, 0.58f, 0.32f }), accentBlue, matSuit);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(body, { 0.0f, 1.08f, 0.0f }), { 0.62f, 0.18f, 0.30f }), suitWhite, matSuit);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(body, { 0.0f, 0.90f, 0.24f }), { 0.38f, 0.50f, 0.18f }), darkJoint, matSuit);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(body, { 0.0f, 1.06f, 0.34f }), { 0.22f, 0.05f, 0.04f }), { 0.20f, 0.94f, 1.0f, 1.0f }, matGlow);

    glm::mat4 head = glm::scale(glm::translate(body, { 0.0f, 1.40f, 0.0f }), glm::vec3(0.25f));
    drawMesh(cmd, meshSphere, head, suitWhite, matSuit);
    drawMesh(cmd, meshVisor, head, glm::vec4(0.18f, 0.88f, 1.0f, 1.0f), matGlow);
}

void SolarSystemApp::drawRover(VkCommandBuffer cmd, const solar::Unit& u) {
    glm::mat4 root = glm::translate(glm::mat4(1.0f), u.pos);
    root = glm::rotate(root, u.yaw, glm::vec3(0.0f, 1.0f, 0.0f));

    glm::vec4 bodyWhite(0.86f, 0.88f, 0.92f, 1.0f);
    glm::vec4 goldFoil(0.84f, 0.62f, 0.18f, 1.0f);
    glm::vec4 alloyDark(0.26f, 0.30f, 0.36f, 1.0f);
    glm::vec4 tireDark(0.12f, 0.13f, 0.15f, 1.0f);
    glm::vec4 matMetal(-1.0f, 1.0f, 0.30f, 0.0f);
    glm::vec4 matRubber(-1.0f, 1.0f, 0.88f, 0.0f);
    glm::vec4 matGlow(-1.0f, 1.0f, 0.15f, 1.0f);

    drawMesh(cmd, meshCube, glm::scale(glm::translate(root, { 0.0f, 0.56f, 0.0f }), { 0.94f, 0.36f, 1.48f }), bodyWhite, matMetal);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(root, { 0.0f, 0.54f, 0.05f }), { 0.98f, 0.24f, 1.15f }), goldFoil, matMetal);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(root, { 0.0f, 0.77f, 0.06f }), { 0.88f, 0.08f, 1.26f }), alloyDark, matMetal);

    glm::mat4 rtg = glm::translate(root, { 0.0f, 0.68f, 0.90f });
    rtg = glm::rotate(rtg, -0.45f, glm::vec3(1.0f, 0.0f, 0.0f));
    drawMesh(cmd, meshCylinder, glm::scale(rtg, { 0.26f, 0.56f, 0.26f }), alloyDark, matMetal);
    drawMesh(cmd, meshCube, glm::scale(rtg, { 0.42f, 0.44f, 0.05f }), goldFoil, matMetal);
    drawMesh(cmd, meshCube, glm::scale(rtg, { 0.05f, 0.44f, 0.42f }), goldFoil, matMetal);

    for (float sx : { -0.58f, 0.58f }) {
        glm::mat4 rail = glm::translate(root, { sx * 0.86f, 0.40f, 0.0f });
        drawMesh(cmd, meshCube, glm::scale(rail, { 0.07f, 0.07f, 1.38f }), alloyDark, matMetal);

        const float wheelZs[3] = { -0.66f, 0.0f, 0.66f };
        for (int wi = 0; wi < 3; ++wi) {
            float wz = wheelZs[wi];
            glm::mat4 strut = glm::translate(root, { sx * 0.92f, 0.32f, wz });
            drawMesh(cmd, meshCylinder, glm::scale(strut, { 0.06f, 0.24f, 0.06f }), alloyDark, matMetal);

            glm::mat4 wp = glm::translate(root, { sx, 0.24f, wz });
            if (wi == 0) wp = glm::rotate(wp, u.steerAngle, glm::vec3(0.0f, 1.0f, 0.0f));
            else if (wi == 2) wp = glm::rotate(wp, -u.steerAngle * 0.45f, glm::vec3(0.0f, 1.0f, 0.0f));
            wp = glm::rotate(wp, -u.wheelRot, glm::vec3(1.0f, 0.0f, 0.0f));

            glm::mat4 tire = glm::rotate(wp, glm::half_pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
            drawMesh(cmd, meshCylinder, glm::scale(tire, { 0.48f, 0.22f, 0.48f }), tireDark, matRubber);
            drawMesh(cmd, meshCylinder, glm::scale(tire, { 0.24f, 0.24f, 0.24f }), goldFoil, matMetal);
            drawMesh(cmd, meshCube, glm::scale(wp, { 0.25f, 0.42f, 0.07f }), alloyDark, matMetal);
            drawMesh(cmd, meshCube, glm::scale(wp, { 0.25f, 0.07f, 0.42f }), alloyDark, matMetal);
        }
    }

    drawMesh(cmd, meshCylinder, glm::scale(glm::translate(root, { 0.22f, 1.12f, -0.46f }), { 0.08f, 0.72f, 0.08f }), bodyWhite, matMetal);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(root, { 0.22f, 1.50f, -0.48f }), { 0.36f, 0.17f, 0.24f }), bodyWhite, matMetal);
    drawMesh(cmd, meshSphere, glm::scale(glm::translate(root, { 0.14f, 1.50f, -0.60f }), glm::vec3(0.06f)), { 0.20f, 0.94f, 1.0f, 1.0f }, matGlow);
    drawMesh(cmd, meshSphere, glm::scale(glm::translate(root, { 0.30f, 1.50f, -0.60f }), glm::vec3(0.06f)), { 0.20f, 0.94f, 1.0f, 1.0f }, matGlow);

    glm::mat4 dish = glm::translate(root, { -0.28f, 0.96f, 0.36f });
    dish = glm::rotate(dish, 0.42f, glm::vec3(1.0f, 0.0f, 0.0f));
    drawMesh(cmd, meshCylinder, glm::scale(dish, { 0.44f, 0.07f, 0.44f }), bodyWhite, matMetal);

    glm::mat4 arm = glm::translate(root, { -0.22f, 0.50f, -0.88f });
    arm = glm::rotate(arm, 0.35f, glm::vec3(1.0f, 0.0f, 0.0f));
    drawMesh(cmd, meshCube, glm::scale(arm, { 0.08f, 0.08f, 0.45f }), alloyDark, matMetal);
    drawMesh(cmd, meshCube, glm::scale(glm::translate(root, { 0.0f, 0.54f, -0.75f }), { 0.66f, 0.09f, 0.05f }), { 1.0f, 0.94f, 0.72f, 1.0f }, matGlow);
}

void SolarSystemApp::drawResearchSite(VkCommandBuffer cmd, const solar::ResearchSite& s, bool shadowPass) {
    glm::vec4 alloy(0.76f, 0.80f, 0.86f, 1.0f);
    glm::vec4 darkMetal(0.24f, 0.28f, 0.34f, 1.0f);
    glm::vec4 goldFoil(0.84f, 0.62f, 0.18f, 1.0f);
    glm::vec4 matMetal(-1.0f, 1.0f, 0.30f, 0.0f);
    glm::vec4 ledCol = s.scanned ? glm::vec4(0.20f, 0.98f, 0.62f, 1.0f) : glm::vec4(1.0f, 0.72f, 0.18f, 1.0f);
    glm::vec4 matGlow(-1.0f, 1.0f, 0.15f, 1.0f);

    glm::vec3 p = s.pos;
    if (s.kind == solar::SiteKind::OceanBuoy) {
        p.y += std::sin(game.simTime * 2.2f + s.id) * 0.12f;
    }
    glm::mat4 baseM = glm::translate(glm::mat4(1.0f), p);

    if (s.kind == solar::SiteKind::CoreDrill) {
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.0f, 0.12f, 0.0f }), { 1.5f, 0.18f, 1.5f }), darkMetal, matMetal);
        for (int i = 0; i < 3; ++i) {
            float a = i * (glm::two_pi<float>() / 3.0f);
            glm::mat4 leg = glm::translate(baseM, glm::vec3(std::cos(a) * 0.45f, 1.15f, std::sin(a) * 0.45f));
            leg = glm::rotate(leg, -a, glm::vec3(0.0f, 1.0f, 0.0f));
            leg = glm::rotate(leg, 0.24f, glm::vec3(0.0f, 0.0f, 1.0f));
            drawMesh(cmd, meshCylinder, glm::scale(leg, { 0.10f, 2.5f, 0.10f }), alloy, matMetal);
        }
        drawMesh(cmd, meshCube, glm::scale(glm::translate(baseM, { 0.0f, 2.25f, 0.0f }), { 0.65f, 0.45f, 0.65f }), goldFoil, matMetal);
        glm::mat4 auger = glm::rotate(glm::translate(baseM, { 0.0f, 1.05f, 0.0f }), game.simTime * 7.0f, glm::vec3(0.0f, 1.0f, 0.0f));
        drawMesh(cmd, meshCone, glm::scale(auger, { 0.36f, -2.0f, 0.36f }), alloy, matMetal);
        if (!shadowPass) drawMesh(cmd, meshSphere, glm::scale(glm::translate(baseM, { 0.0f, 2.65f, 0.0f }), glm::vec3(0.14f)), ledCol, matGlow);
    } else if (s.kind == solar::SiteKind::SeismicArray) {
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.0f, 0.18f, 0.0f }), { 1.1f, 0.36f, 1.1f }), goldFoil, matMetal);
        drawMesh(cmd, meshSphere, glm::scale(glm::translate(baseM, { 0.0f, 0.38f, 0.0f }), glm::vec3(0.42f)), darkMetal, matMetal);
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.35f, 0.90f, 0.0f }), { 0.08f, 1.3f, 0.08f }), alloy, matMetal);
        glm::mat4 dish = glm::rotate(glm::translate(baseM, { 0.35f, 1.55f, 0.0f }), 0.55f, glm::vec3(1.0f, 0.0f, 0.0f));
        drawMesh(cmd, meshCylinder, glm::scale(dish, { 0.68f, 0.08f, 0.68f }), alloy, matMetal);
        if (!shadowPass) drawMesh(cmd, meshSphere, glm::scale(glm::translate(baseM, { 0.35f, 1.72f, 0.0f }), glm::vec3(0.12f)), ledCol, matGlow);
    } else if (s.kind == solar::SiteKind::AtmoMast) {
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.0f, 0.10f, 0.0f }), { 1.1f, 0.20f, 1.1f }), darkMetal, matMetal);
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.0f, 1.95f, 0.0f }), { 0.13f, 3.8f, 0.13f }), alloy, matMetal);
        drawMesh(cmd, meshCube, glm::scale(glm::translate(baseM, { 0.0f, 2.20f, 0.0f }), { 1.7f, 0.07f, 0.55f }), { 0.12f, 0.22f, 0.48f, 1.0f }, matMetal);
        glm::mat4 rot = glm::rotate(glm::translate(baseM, { 0.0f, 3.85f, 0.0f }), game.simTime * 5.0f, glm::vec3(0.0f, 1.0f, 0.0f));
        drawMesh(cmd, meshCube, glm::scale(rot, { 1.15f, 0.06f, 0.08f }), alloy, matMetal);
        drawMesh(cmd, meshCube, glm::scale(rot, { 0.08f, 0.06f, 1.15f }), alloy, matMetal);
        if (!shadowPass) drawMesh(cmd, meshSphere, glm::scale(glm::translate(baseM, { 0.0f, 4.02f, 0.0f }), glm::vec3(0.14f)), ledCol, matGlow);
    } else if (s.kind == solar::SiteKind::OceanBuoy) {
        glm::vec4 orange(0.95f, 0.38f, 0.08f, 1.0f);
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.0f, 0.28f, 0.0f }), { 1.7f, 0.65f, 1.7f }), orange, matMetal);
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.0f, 1.35f, 0.0f }), { 0.14f, 2.0f, 0.14f }), alloy, matMetal);
        drawMesh(cmd, meshCube, glm::scale(glm::translate(baseM, { 0.0f, 1.90f, 0.0f }), { 0.72f, 0.32f, 0.72f }), goldFoil, matMetal);
        if (!shadowPass) drawMesh(cmd, meshSphere, glm::scale(glm::translate(baseM, { 0.0f, 2.45f, 0.0f }), glm::vec3(0.18f)), ledCol, matGlow);
    } else {
        const auto& body = game.bodies[game.tacticalBody];
        glm::vec4 rockMat(static_cast<float>(body.terrainTexLayer), 0.35f, 0.85f, 0.0f);
        drawMesh(cmd, meshSpire, glm::scale(glm::translate(baseM, { 0.0f, 0.65f, 0.0f }), { 1.15f, 1.35f, 1.10f }), { 0.86f, 0.84f, 0.82f, 1.0f }, rockMat);
        drawMesh(cmd, meshCylinder, glm::scale(glm::translate(baseM, { 0.95f, 0.55f, 0.6f }), { 0.08f, 1.1f, 0.08f }), alloy, matMetal);
        if (!shadowPass) drawMesh(cmd, meshOcta, glm::scale(glm::translate(baseM, { 0.95f, 1.22f, 0.6f }), glm::vec3(0.16f)), ledCol, matGlow);
    }
}

void SolarSystemApp::drawPlatformStructure(VkCommandBuffer cmd, const solar::CelestialBody& body) {
    glm::vec4 matDeck(23.0f, 0.14f, 0.45f, 0.0f);
    glm::vec4 matTrim(-1.0f, 1.0f, 0.35f, 0.0f);
    glm::vec4 matGlow(-1.0f, 1.0f, 0.15f, 1.0f);

    glm::mat4 deckM = glm::scale(glm::translate(glm::mat4(1.0f), { 0.0f, -0.65f, 0.0f }), { 48.0f, 1.3f, 48.0f });
    drawMesh(cmd, meshCube, deckM, glm::vec4(0.9f, 0.92f, 0.96f, 1.0f), matDeck);

    glm::vec4 railCol(0.38f, 0.44f, 0.52f, 1.0f);
    for (float s : { -23.6f, 23.6f }) {
        drawMesh(cmd, meshCube, glm::scale(glm::translate(glm::mat4(1.0f), { 0.0f, 0.9f, s }), { 47.2f, 0.14f, 0.14f }), railCol, matTrim);
        drawMesh(cmd, meshCube, glm::scale(glm::translate(glm::mat4(1.0f), { s, 0.9f, 0.0f }), { 0.14f, 0.14f, 47.2f }), railCol, matTrim);
    }
    for (float sx : { -23.2f, 23.2f }) {
        for (float sz : { -23.2f, 23.2f }) {
            drawMesh(cmd, meshCube, glm::scale(glm::translate(glm::mat4(1.0f), { sx, 2.2f, sz }), { 0.85f, 4.4f, 0.85f }), { 0.24f, 0.30f, 0.38f, 1.0f }, matTrim);
            drawMesh(cmd, meshOcta, glm::scale(glm::translate(glm::mat4(1.0f), { sx, 4.65f, sz }), glm::vec3(0.55f)), { 0.24f, 0.90f, 1.0f, 1.0f }, matGlow);
        }
    }
    drawMesh(cmd, meshCylinder, glm::scale(glm::translate(glm::mat4(1.0f), { 0.0f, 0.04f, 16.0f }), { 13.0f, 0.08f, 7.0f }), { 0.26f, 0.32f, 0.40f, 1.0f }, matTrim);
    (void)body;
}

void SolarSystemApp::drawWorldLandmarks(VkCommandBuffer cmd, const solar::CelestialBody& body, bool shadowPass) {
    // 1. MOON (4): Continuous Deep Basalt Lava Tube Tunnel + Collapsed Skylight Rim!
    if (game.tacticalBody == 4) {
        glm::vec4 matTube(15.0f, 0.20f, 0.92f, 0.0f);
        glm::vec4 basaltCol(0.52f, 0.53f, 0.56f, 1.0f);
        for (int i = 0; i < 7; ++i) {
            if (i == 4) continue; // Open volcanic skylight shaft pouring sunlight onto the cave floor!
            float tz = -24.0f + static_cast<float>(i) * 4.2f;
            float ty = game.sampleTerrainHeight(-10.0f, tz, 4) - 0.20f;
            glm::mat4 am = glm::translate(glm::mat4(1.0f), glm::vec3(-10.0f, ty, tz));
            am = glm::rotate(am, 0.04f * (i - 3), glm::vec3(0.0f, 1.0f, 0.0f));
            drawMesh(cmd, meshArch, am, basaltCol, matTube);
        }
    }

    // 2. VENUS (2): Colossal Ribbed Silver-Gold HAVOC Aerostat Balloon + Suspension Tethers!
    if (body.isVenusAerostat) {
        glm::vec3 balloonPos(0.0f, 16.5f, -2.0f);
        glm::mat4 bm = glm::scale(glm::translate(glm::mat4(1.0f), balloonPos), glm::vec3(12.5f, 4.8f, 20.0f));
        drawMesh(cmd, meshSphere, bm, glm::vec4(0.86f, 0.88f, 0.92f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.24f, 0.0f));

        glm::mat4 gond = glm::translate(glm::mat4(1.0f), balloonPos - glm::vec3(0.0f, 5.0f, 0.0f));
        drawMesh(cmd, meshCube, glm::scale(gond, { 4.4f, 1.6f, 7.6f }), glm::vec4(0.26f, 0.30f, 0.36f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.35f, 0.0f));

        if (!shadowPass) {
            for (float sx : { -1.0f, 1.0f }) {
                for (float sz : { -1.0f, 1.0f }) {
                    glm::vec3 top = balloonPos + glm::vec3(sx * 4.5f, -3.8f, sz * 6.8f);
                    glm::vec3 bot(sx * 23.2f, 4.65f, sz * 23.2f);
                    glm::vec3 mid = (top + bot) * 0.5f;
                    glm::vec3 dir = glm::normalize(top - bot);
                    float len = glm::length(top - bot);
                    glm::vec3 up = { 0.0f, 1.0f, 0.0f };
                    glm::vec3 side = glm::normalize(glm::cross(up, dir));
                    glm::vec3 orthoUp = glm::cross(dir, side);
                    glm::mat4 cM(1.0f);
                    cM[0] = glm::vec4(side * 0.09f, 0.0f);
                    cM[1] = glm::vec4(dir * len, 0.0f);
                    cM[2] = glm::vec4(orthoUp * 0.09f, 0.0f);
                    cM[3] = glm::vec4(mid, 1.0f);
                    drawMesh(cmd, meshCylinder, cM, glm::vec4(0.45f, 0.50f, 0.56f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.35f, 0.0f));
                }
            }
        }
    }

    // 3. EUROPA (8): Prominent Cryovolcanic Vent Cone & Massive 24-Meter Erupting Cryo-Geyser Plume!
    if (game.tacticalBody == 8) {
        float gy = game.sampleTerrainHeight(-2.0f, -8.0f, 8);
        glm::mat4 vent = glm::scale(glm::translate(glm::mat4(1.0f), { -2.0f, gy + 0.55f, -8.0f }), { 3.2f, 1.8f, 3.2f });
        drawMesh(cmd, meshSpire, vent, glm::vec4(0.76f, 0.88f, 0.96f, 1.0f), glm::vec4(17.0f, 0.18f, 0.35f, 0.0f));

        if (!shadowPass) {
            // Massive translucent flaring ice-vapor geyser column rising 24m into Europa's sky!
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
            glm::mat4 plumeM = glm::translate(glm::mat4(1.0f), { -2.0f, gy + 12.6f, -8.0f });
            plumeM = glm::scale(plumeM, glm::vec3(2.8f, 24.0f, 2.8f));
            drawMesh(cmd, meshPlumeCone, plumeM, glm::vec4(0.72f, 0.90f, 1.0f, 0.55f), glm::vec4(-1.0f, 1.0f, 0.5f, 13.0f));
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
        }
    }

    if (shadowPass) return;

    // 4. IO (7): Loki Patera Molten Silicate Lava Lake
    if (game.tacticalBody == 7) {
        glm::mat4 lavaM = glm::scale(glm::translate(glm::mat4(1.0f), { 8.0f, -1.35f, -9.0f }), { 0.095f, 1.0f, 0.095f });
        drawMesh(cmd, meshLiquidSea, lavaM, glm::vec4(1.0f, 0.42f, 0.06f, 1.0f), glm::vec4(18.0f, 0.25f, 0.2f, 9.0f));
    }

    // 5. TITAN (10): Kraken Mare Liquid Methane/Ethane Hydrocarbon Sea
    if (game.tacticalBody == 10) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
        glm::mat4 seaM = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.70f, 0.0f));
        drawMesh(cmd, meshLiquidSea, seaM, glm::vec4(0.06f, 0.045f, 0.032f, 0.88f), glm::vec4(19.0f, 0.16f, 0.07f, 8.0f));
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
    }
}

void SolarSystemApp::renderShadowPass(VkCommandBuffer cmd) {
    VkClearValue clearVal{};
    clearVal.depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo rpBI = vks::initializers::renderPassBeginInfo();
    rpBI.renderPass = shadowRenderPass;
    rpBI.framebuffer = shadowFramebuffer;
    rpBI.renderArea.extent = { kShadowRes, kShadowRes };
    rpBI.clearValueCount = 1;
    rpBI.pClearValues = &clearVal;

    vkCmdBeginRenderPass(cmd, &rpBI, VK_SUBPASS_CONTENTS_INLINE);

    if (game.mode != solar::GameMode::Strategic && game.graphicsPreset >= 1) {
        VkViewport vp = vks::initializers::viewport(static_cast<float>(kShadowRes), static_cast<float>(kShadowRes), 0.0f, 1.0f);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        VkRect2D sc = vks::initializers::rect2D(static_cast<int32_t>(kShadowRes), static_cast<int32_t>(kShadowRes), 0, 0);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdSetDepthBias(cmd, 1.2f, 0.0f, 1.6f);

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &descriptorSets[currentBuffer], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);

        const auto& body = game.bodies[game.tacticalBody];
        if (body.isGasGiant) {
            drawPlatformStructure(cmd, body);
        } else {
            drawMesh(cmd, meshTerrain, glm::mat4(1.0f), glm::vec4(1.0f));
        }

        drawWorldLandmarks(cmd, body, true);

        for (const auto& s : game.sites) {
            drawResearchSite(cmd, s, true);
        }

        for (const auto& r : game.rocks) {
            if (body.isGasGiant) {
                glm::mat4 cm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.45f, 0.0f));
                cm = glm::rotate(cm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                cm = glm::scale(cm, glm::vec3(r.scale.x * 0.9f, r.scale.y * 0.9f, r.scale.z * 0.9f));
                drawMesh(cmd, meshCube, cm, glm::vec4(1.0f));
            } else {
                const GpuMesh& bm = (r.variant == 0) ? meshBoulderA : (r.variant == 1) ? meshBoulderB : meshSpire;
                glm::mat4 rm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.25f, 0.0f));
                rm = glm::rotate(rm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                rm = glm::scale(rm, r.scale);
                drawMesh(cmd, bm, rm, glm::vec4(1.0f));
            }
        }
        for (const auto& u : game.units) {
            if (!u.alive) continue;
            if (u.isRover) drawRover(cmd, u);
            else drawAstronaut(cmd, u);
        }
        for (const auto& d : game.drones) {
            if (!d.alive) continue;
            drawMesh(cmd, meshOcta, glm::scale(glm::translate(glm::mat4(1.0f), d.pos), { 0.95f, 0.45f, 0.95f }), glm::vec4(1.0f));
        }
    }

    vkCmdEndRenderPass(cmd);
}

void SolarSystemApp::renderStrategic(VkCommandBuffer cmd) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    glm::mat4 starM = glm::translate(glm::mat4(1.0f), game.getCameraPos());
    glm::vec4 unlitMat(-1.0f, 1.0f, 0.5f, 1.0f);
    drawMesh(cmd, meshStarsWhite, starM, glm::vec4(0.92f, 0.95f, 1.0f, 0.92f), unlitMat);
    drawMesh(cmd, meshStarsBlue,  starM, glm::vec4(0.58f, 0.78f, 1.0f, 0.82f), unlitMat);
    drawMesh(cmd, meshStarsAmber, starM, glm::vec4(1.0f, 0.82f, 0.52f, 0.78f), unlitMat);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
    glm::mat4 beltM = glm::rotate(glm::mat4(1.0f), game.simTime * 0.025f, glm::vec3(0.0f, 1.0f, 0.0f));
    drawMesh(cmd, meshBelt, beltM, glm::vec4(0.52f, 0.48f, 0.44f, 1.0f), glm::vec4(22.0f, 1.0f, 0.92f, 0.0f));

    for (int i = 0; i < static_cast<int>(game.bodies.size()); ++i) {
        const auto& b = game.bodies[i];
        glm::mat4 m = glm::translate(glm::mat4(1.0f), b.worldPos);
        if (b.hasRing) m = glm::rotate(m, 0.38f, glm::vec3(0.0f, 0.0f, 1.0f));
        m = glm::rotate(m, game.simTime * (b.isSun ? 0.08f : 0.18f), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(b.radius));
        float rClass = b.isSun ? 1.0f : 0.0f;
        drawMesh(cmd, meshSphere, m, glm::vec4(1.0f), glm::vec4(static_cast<float>(b.globeTexLayer), 1.0f, 0.75f, rClass));

        if (b.state == solar::BodyState::Outpost && b.landable) {
            glm::mat4 bm = glm::translate(glm::mat4(1.0f), b.worldPos + glm::vec3(0.0f, b.radius + 0.36f, 0.0f));
            bm = glm::rotate(bm, game.simTime * 1.5f, glm::vec3(0.0f, 1.0f, 0.0f));
            bm = glm::scale(bm, glm::vec3(0.18f, 0.28f, 0.18f));
            drawMesh(cmd, meshOcta, bm, glm::vec4(0.22f, 0.96f, 0.62f, 1.0f), unlitMat);
        } else if (b.hasSignal) {
            float pulse = 0.22f + 0.09f * std::sin(game.simTime * 6.0f);
            glm::mat4 sm = glm::translate(glm::mat4(1.0f), b.worldPos + glm::vec3(0.0f, b.radius + 0.46f, 0.0f));
            sm = glm::rotate(sm, game.simTime * 3.0f, glm::vec3(0.0f, 1.0f, 0.0f));
            sm = glm::scale(sm, glm::vec3(pulse));
            drawMesh(cmd, meshOcta, sm, glm::vec4(1.0f, 0.25f, 0.20f, 1.0f), unlitMat);
        }
    }

    if (game.ship.active) {
        glm::mat4 sm = glm::translate(glm::mat4(1.0f), game.ship.pos);
        sm = glm::scale(sm, glm::vec3(0.28f));
        drawMesh(cmd, meshSphere, sm, glm::vec4(0.32f, 0.84f, 1.0f, 1.0f), unlitMat);
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    float sPulse = 1.0f + 0.02f * std::sin(game.simTime * 1.7f);
    drawMesh(cmd, meshSphere, glm::scale(glm::mat4(1.0f), glm::vec3(6.2f * sPulse)),
             glm::vec4(1.0f, 0.68f, 0.20f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 6.0f));

    for (const auto& b : game.bodies) {
        if (b.isSun || b.radius < 0.35f) continue;
        glm::mat4 am = glm::scale(glm::translate(glm::mat4(1.0f), b.worldPos), glm::vec3(b.radius * 1.13f));
        drawMesh(cmd, meshSphere, am, glm::vec4(b.atmoColor, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 7.0f));
    }
    if (game.ship.active) {
        glm::mat4 sg = glm::scale(glm::translate(glm::mat4(1.0f), game.ship.pos), glm::vec3(0.95f));
        drawMesh(cmd, meshSphere, sg, glm::vec4(0.28f, 0.82f, 1.0f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 6.0f));
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    for (int i = 0; i < static_cast<int>(game.bodies.size()); ++i) {
        const auto& b = game.bodies[i];
        if (b.hasRing) {
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), b.worldPos);
            rm = glm::rotate(rm, 0.38f, glm::vec3(0.0f, 0.0f, 1.0f));
            rm = glm::scale(rm, glm::vec3(b.radius));
            drawMesh(cmd, (i == 9) ? meshSaturnRing : meshUranusRing, rm, glm::vec4(b.ringColor, 0.90f),
                     glm::vec4(static_cast<float>(i == 9 ? 9 : 11), 1.0f, 0.7f, 12.0f));
        }
        if (i == game.selectedBody) {
            glm::mat4 selM = glm::scale(glm::translate(glm::mat4(1.0f), b.worldPos), glm::vec3(b.radius * 1.50f));
            drawMesh(cmd, meshSelRing, selM, glm::vec4(0.28f, 0.92f, 1.0f, 0.90f), unlitMat);
        }
    }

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
        drawMesh(cmd, meshCircleLine, om, glm::vec4(orbitCol, 0.65f), unlitMat);
    }
    if (game.ship.active && game.ship.targetIndex >= 0) {
        drawLineSeg(cmd, game.ship.startPos, game.bodies[game.ship.targetIndex].worldPos, { 0.32f, 0.85f, 1.0f });
    }

    drawParticles(cmd);
}

void SolarSystemApp::renderTacticalOrEva(VkCommandBuffer cmd) {
    const auto& body = game.bodies[game.tacticalBody];
    glm::vec3 camPos = game.getCameraPos();
    glm::vec4 unlitMat(-1.0f, 1.0f, 0.5f, 1.0f);

    // 1. Sky dome gradient
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    glm::mat4 skyM = glm::scale(glm::translate(glm::mat4(1.0f), camPos), glm::vec3(215.0f));
    drawMesh(cmd, meshSphere, skyM, glm::vec4(body.skyColor, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 2.0f));

    if (game.tacticalBody == 1 || game.tacticalBody == 4 || game.tacticalBody == 8 || game.tacticalBody == 13 || game.tacticalBody == 14) {
        glm::mat4 stM = glm::scale(glm::translate(glm::mat4(1.0f), camPos), glm::vec3(1.12f));
        float starA = (game.tacticalBody == 8 || game.tacticalBody == 13) ? 0.60f : 0.94f;
        drawMesh(cmd, meshStarsWhite, stM, glm::vec4(0.95f, 0.96f, 1.0f, starA), unlitMat);
        if (game.tacticalBody != 8) drawMesh(cmd, meshStarsBlue, stM, glm::vec4(0.65f, 0.82f, 1.0f, 0.80f), unlitMat);
    }

    // 2. Astronomically scaled Sun by AU distance (huge furnace on Mercury 0.39 AU -> pinpoint star on Pluto 39.5 AU!)
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
    glm::vec3 sunPos = camPos + glm::normalize(body.lightDir) * 175.0f;
    float sunCore = std::clamp(6.0f / std::max(body.auDistance, 0.25f), 0.38f, 17.5f);
    float sunHalo = sunCore * 2.5f;
    drawMesh(cmd, meshSphere, glm::scale(glm::translate(glm::mat4(1.0f), sunPos), glm::vec3(sunHalo)),
             glm::vec4(1.0f, 0.86f, 0.58f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.5f, 6.0f));
    drawMesh(cmd, meshSphere, glm::scale(glm::translate(glm::mat4(1.0f), sunPos), glm::vec3(sunCore * 0.55f)),
             glm::vec4(1.0f, 0.98f, 0.92f, 1.0f), unlitMat);

    // 3. Crisp Sky-Dome Parent Planet + Real Cassini Ring Shader!
    if (body.parentIndex >= 0 && body.parentIndex < static_cast<int>(game.bodies.size())) {
        const auto& parent = game.bodies[body.parentIndex];
        glm::vec3 dir = glm::normalize(glm::vec3(-0.46f, 0.34f, -0.82f));
        glm::vec3 pPos = camPos + dir * 135.0f;
        float pRad = (body.parentIndex == 13) ? 24.0f : parent.isGasGiant ? 27.0f : 18.5f;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
        glm::mat4 baseRot = glm::translate(glm::mat4(1.0f), pPos);
        if (parent.hasRing) baseRot = glm::rotate(baseRot, 0.42f, glm::vec3(0.22f, 0.0f, 1.0f));
        glm::mat4 pm = glm::rotate(baseRot, 0.35f + game.simTime * 0.012f, glm::vec3(0.0f, 1.0f, 0.0f));
        pm = glm::scale(pm, glm::vec3(pRad));
        drawMesh(cmd, meshSphere, pm, glm::vec4(1.0f),
                 glm::vec4(static_cast<float>(parent.globeTexLayer), 1.0f, 0.72f, 10.0f));
        if (parent.hasRing) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
            glm::mat4 rm = glm::scale(baseRot, glm::vec3(pRad));
            drawMesh(cmd, meshSaturnRing, rm, glm::vec4(parent.ringColor, 0.94f),
                     glm::vec4(9.0f, 1.0f, 0.6f, 12.0f));
        }
    } else if (body.hasRing) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
        glm::mat4 rm = glm::translate(glm::mat4(1.0f), camPos + glm::vec3(15.0f, -18.0f, -55.0f));
        rm = glm::rotate(rm, 0.52f, glm::vec3(0.25f, 0.0f, 1.0f));
        rm = glm::scale(rm, glm::vec3(68.0f));
        drawMesh(cmd, (game.tacticalBody == 9) ? meshSaturnRing : meshUranusRing, rm,
                 glm::vec4(body.ringColor, 0.85f),
                 glm::vec4(static_cast<float>(game.tacticalBody == 9 ? 9 : 11), 1.0f, 0.7f, 12.0f));
    }

    // 4. High-Res Textured & Normal-Mapped Planetary Terrain OR Orbital Platform
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
    if (body.isGasGiant) {
        drawMesh(cmd, meshCloudSea, glm::mat4(1.0f), glm::vec4(body.color, 1.0f),
                 glm::vec4(-1.0f, 1.0f, 0.8f, 3.0f));
        drawPlatformStructure(cmd, body);
    } else {
        drawMesh(cmd, meshTerrain, glm::mat4(1.0f), glm::vec4(1.0f),
                 glm::vec4(static_cast<float>(body.terrainTexLayer), 1.6f, 0.88f, 0.0f));
    }

    // 5. Rover Tire Treads & Astronaut Bootprints
    drawTracks(cmd);

    // 6. Real World Landmarks (Moon Lava Tube, Venus Balloon, Europa 24m Geyser, Io Lava Lake, Titan Kraken Mare)
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, triPipeline);
    drawWorldLandmarks(cmd, body, false);

    // 7. Textured Geological Boulders / Platform Crates
    glm::vec4 rockMat(static_cast<float>(body.terrainTexLayer), 0.35f, 0.90f, 0.0f);
    for (const auto& r : game.rocks) {
        if (body.isGasGiant) {
            glm::mat4 cm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.45f, 0.0f));
            cm = glm::rotate(cm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            cm = glm::scale(cm, glm::vec3(r.scale.x * 0.9f, r.scale.y * 0.9f, r.scale.z * 0.9f));
            drawMesh(cmd, meshCube, cm, glm::vec4(r.scanned ? glm::vec3(0.32f, 0.68f, 0.74f) : glm::vec3(0.45f, 0.50f, 0.58f), 1.0f),
                     glm::vec4(23.0f, 0.6f, 0.45f, 0.0f));
            if (r.variant == 2) {
                glm::mat4 ant = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 1.4f, 0.0f));
                ant = glm::scale(ant, glm::vec3(0.10f, r.scale.y * 1.5f, 0.10f));
                drawMesh(cmd, meshCylinder, ant, glm::vec4(0.60f, 0.68f, 0.76f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.35f, 0.0f));
            }
        } else {
            const GpuMesh& bm = (r.variant == 0) ? meshBoulderA : (r.variant == 1) ? meshBoulderB : meshSpire;
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0.0f, r.scale.y * 0.25f, 0.0f));
            rm = glm::rotate(rm, r.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            rm = glm::scale(rm, r.scale);
            glm::vec3 tint = r.scanned ? glm::vec3(0.54f, 0.95f, 0.84f) : glm::vec3(0.84f, 0.82f, 0.80f);
            drawMesh(cmd, bm, rm, glm::vec4(tint, 1.0f), rockMat);
        }
    }

    // 8. Real Scientific Equipment & Geological Research Sites (NO arcade yellow diamond pillars!)
    for (const auto& s : game.sites) {
        drawResearchSite(cmd, s, false);
    }

    // 9. Friendly Units & 6-Wheel Rover
    for (const auto& u : game.units) {
        if (!u.alive) continue;
        if (game.mode == solar::GameMode::FirstPerson && u.id == game.selectedUnit) continue;
        if (u.isRover) drawRover(cmd, u);
        else drawAstronaut(cmd, u);
    }

    // 10. Hostile Drones
    for (const auto& d : game.drones) {
        if (!d.alive) continue;
        glm::mat4 dm = glm::translate(glm::mat4(1.0f), d.pos);
        dm = glm::rotate(dm, game.simTime * 2.2f + d.id, glm::vec3(0.0f, 1.0f, 0.0f));
        dm = glm::scale(dm, glm::vec3(0.95f, 0.45f, 0.95f));
        drawMesh(cmd, meshOcta, dm, glm::vec4(0.92f, 0.18f, 0.20f, 1.0f), glm::vec4(-1.0f, 1.0f, 0.3f, 0.0f));
        glm::mat4 eyeM = glm::scale(glm::translate(glm::mat4(1.0f), d.pos), glm::vec3(0.24f));
        drawMesh(cmd, meshSphere, eyeM, glm::vec4(1.0f, 0.56f, 0.14f, 1.0f), unlitMat);
    }

    // 11. Subtle contact shadows
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipeline);
    for (const auto& u : game.units) {
        if (u.alive) drawContactShadow(cmd, u.pos, u.isRover ? 1.25f : 0.65f);
    }
    for (const auto& d : game.drones) {
        if (d.alive) drawContactShadow(cmd, d.pos, 0.85f);
    }

    // 12. Subtle Tactical selection / waypoint rings ONLY in Tactical Mode (clean EVA views!)
    if (game.mode == solar::GameMode::Tactical) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additivePipeline);
        for (const auto& s : game.sites) {
            if (s.scanned || s.kind == solar::SiteKind::OceanBuoy) continue;
            glm::mat4 ar = glm::scale(glm::translate(glm::mat4(1.0f), s.pos + glm::vec3(0.0f, 0.10f, 0.0f)), glm::vec3(1.45f));
            drawMesh(cmd, meshSelRing, ar, glm::vec4(1.0f, 0.74f, 0.20f, 0.42f), unlitMat);
        }
        for (const auto& u : game.units) {
            if (!u.alive || !u.selected) continue;
            glm::mat4 sm = glm::scale(glm::translate(glm::mat4(1.0f), u.pos + glm::vec3(0.0f, 0.09f, 0.0f)),
                                      glm::vec3(u.isRover ? 1.42f : 0.90f));
            drawMesh(cmd, meshSelRing, sm, glm::vec4(0.24f, 0.92f, 1.0f, 0.82f), unlitMat);
        }
    }

    // 13. Spectroscopy Lasers & Defense Pulse Beams
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, linePipeline);
    for (const auto& b : game.beams) {
        drawLineSeg(cmd, b.start, b.end, b.color);
    }

    // 14. Cryo-Geyser Clouds, Lava Magma Sparks, Methane Drizzle & LIBS Sparks
    drawParticles(cmd);
}

void SolarSystemApp::buildCommandBuffer(VkCommandBuffer cmd) {
    VkCommandBufferBeginInfo cmdBI = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &cmdBI));

    renderShadowPass(cmd);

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
    updateTrackBuffers();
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
#ifdef KEY_L
    else if (key == KEY_L && game.mode == solar::GameMode::FirstPerson) {
        game.evaFlashlight = !game.evaFlashlight;
    }
#endif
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
        float dist = game.nearestSiteDistance();
        if (dist >= 0.0f) ImGui::TextColored(amber, "Nearest Research Target: %.1f m", dist);
        else ImGui::TextColored(cyan, "All Field Research Complete");
        ImGui::TextDisabled("WASD Move | RMB-Drag Look | LMB Scan | F/RMB Pulse | Esc Tactical");
        if (ImGui::Button("Return to Tactical [E/Tab/Esc]")) game.exitFirstPerson();
        ImGui::SameLine();
        if (ImGui::Button(game.evaFlashlight ? "Lamp: ON" : "Lamp: OFF")) game.evaFlashlight = !game.evaFlashlight;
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
        ImGui::TextColored(cyan, "%s - %s", b.name.c_str(), b.biome.c_str());
        ImGui::TextDisabled("Research %d/%d | Hostiles %d",
                            game.scannedSiteCount(), static_cast<int>(game.sites.size()),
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
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 294.0f, 14.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(280.0f, 0.0f), ImGuiCond_Always);
        ImGui::Begin("WORLD INSPECTOR", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        const auto& b = game.bodies[game.selectedBody];
        const char* st = b.isSun ? "STAR"
                       : (!b.landable) ? "LAUNCH HUB"
                       : (b.state == solar::BodyState::Outpost) ? "OUTPOST"
                       : (b.state == solar::BodyState::Scanned) ? "SCANNED" : "UNEXPLORED";
        ImGui::TextColored(cyan, "%s", b.name.c_str());
        ImGui::TextDisabled("%s (%.2f AU)", b.biome.c_str(), b.auDistance);
        ImGui::TextColored((b.state == solar::BodyState::Outpost || !b.landable) ? ImVec4(0.30f, 0.94f, 0.62f, 1.0f) : amber, "%s", st);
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
                                      : b.isVenusAerostat ? "Board Aerostat"
                                      : b.isGasGiant ? "Deploy Sky-Platform"
                                      : "Land & Explore";
                if (ImGui::Button(landLabel)) game.launchTactical(game.selectedBody, b.hasSignal);
            }
        } else if (game.selectedBody == 3) {
            ImGui::TextColored(ImVec4(0.30f, 0.94f, 0.62f, 1.0f), "Homeworld Launch & Telemetry Hub.");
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
            game.stratDist = 58.0f;
            game.stratPitch = 0.56f;
        }
        ImGui::End();
    } else if (game.mode == solar::GameMode::Tactical) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 252.0f, 14.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(238.0f, 0.0f), ImGuiCond_Always);
        ImGui::Begin("EXPEDITION", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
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
        ImGui::TextColored(amber, "Research Sites");
        for (const auto& s : game.sites) {
            if (s.scanned) ImGui::TextDisabled("[OK] %s", s.label.c_str());
            else ImGui::Text("[  ] %s (%.0f%%)", s.label.c_str(), s.scanProgress * 100.0f);
        }
        ImGui::End();
    }
}

