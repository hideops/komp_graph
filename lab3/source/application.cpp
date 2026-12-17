#include "application.hpp"

#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <functional>
#include <limits>

#include <imgui.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace lab
{

    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;
    };

    struct Mesh
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    Mesh make_octahedron()
    {
        Mesh mesh;
        const glm::vec3 p[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (int sx : {1, -1})
            for (int sy : {1, -1})
                for (int sz : {1, -1})
                {
                    const uint32_t X = sx > 0 ? 0 : 1;
                    const uint32_t Y = sy > 0 ? 2 : 3;
                    const uint32_t Z = sz > 0 ? 4 : 5;
                    const std::array<uint32_t, 3> tri = (sx * sy * sz > 0) ? std::array<uint32_t, 3>{Y, Z, X} : std::array<uint32_t, 3>{Y, X, Z};
                    const glm::vec3 a = p[tri[0]], b = p[tri[1]], c = p[tri[2]];
                    glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
                    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
                    mesh.vertices.push_back({a, n, {0.5f, 0.0f}});
                    mesh.vertices.push_back({b, n, {0.0f, 1.0f}});
                    mesh.vertices.push_back({c, n, {1.0f, 1.0f}});
                    mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2});
                }
        return mesh;
    }

    Mesh make_floor(float size)
    {
        Mesh mesh;
        const float h = size * 0.5f;
        const glm::vec3 n(0.0f, 1.0f, 0.0f);
        mesh.vertices = {
            {{-h, 0.0f, -h}, n, {0.0f, 0.0f}},
            {{h, 0.0f, -h}, n, {8.0f, 0.0f}},
            {{h, 0.0f, h}, n, {8.0f, 8.0f}},
            {{-h, 0.0f, h}, n, {0.0f, 8.0f}}};
        mesh.indices = {0, 2, 1, 0, 3, 2};
        return mesh;
    }

    struct ObjectUBO
    {
        glm::mat4 mvp;
        glm::mat4 model;
        glm::vec4 tint;
        glm::vec4 lightPos;
        glm::vec4 viewPos;
        glm::mat4 lightVP;
    };

    struct Buffer
    {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        void *mapped = nullptr;
    };

    struct Texture
    {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
    };

    struct Material
    {
        std::string name;
        Texture albedo;
        Texture specular;
        Texture emissive;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    struct Object
    {
        std::string name;
        glm::vec3 position{0.0f};
        glm::vec3 rotation{0.0f};
        glm::vec3 scale{1.0f};
        glm::vec4 tint{1.0f};
        int material = 0;
        bool animate = true;
        bool advancedSampling = false;
        float orbitRadius = 2.0f;
        float orbitHeight = 0.6f;
        float orbitFrequency = 2.0f;
        float phase = 0.0f;
        float spinSpeed = 50.0f;
        glm::vec3 spinAxis{0.3f, 1.0f, 0.2f};
        glm::vec3 worldPosition{0.0f};
        glm::mat4 model{1.0f};
    };

    struct Scene
    {
        std::array<Object, 2> objects;
        bool perspective = true;
        float fov = 60.0f;
        float orthoSize = 4.0f;
        float nearPlane = 0.1f;
        float farPlane = 100.0f;
        float cameraDistance = 8.0f;
        float shadowArea = 7.0f;
        float depthBias = 0.0015f;
        bool playing = true;
        float speed = 1.0f;
        float time = 0.0f;
        glm::vec3 lightPosition{2.0f, 3.0f, 2.0f};

        Scene()
        {
            objects[0].name = "Octahedron A";
            objects[0].orbitRadius = 0.0f;
            objects[0].advancedSampling = false;
            objects[0].material = 0;
            objects[1].name = "Octahedron B";
            objects[1].scale = glm::vec3(0.45f);
            objects[1].orbitRadius = 2.0f;
            objects[1].orbitHeight = 0.6f;
            objects[1].orbitFrequency = 2.6f;
            objects[1].spinSpeed = 140.0f;
            objects[1].tint = {1.0f, 0.85f, 0.55f, 1.0f};
            objects[1].material = 1;
            objects[1].advancedSampling = true;
        }

        glm::vec3 orbit(const Object &o) const
        {
            const float t = time + o.phase;
            return {o.orbitRadius * std::cos(t), o.orbitHeight * std::sin(o.orbitFrequency * t), o.orbitRadius * std::sin(t)};
        }

        glm::mat4 modelMatrix(Object &o, int i)
        {
            glm::vec3 pos = o.position;
            glm::mat4 spin(1.0f);
            if (o.animate)
            {
                pos += orbit(o);
                if (glm::length(o.spinAxis) > 0.0001f)
                    spin = glm::rotate(glm::mat4(1.0f), glm::radians(o.spinSpeed * time), glm::normalize(o.spinAxis));
            }
            if (i == 1)
                pos += objects[0].worldPosition;
            o.worldPosition = pos;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
            m = glm::rotate(m, glm::radians(o.rotation.x), {1, 0, 0});
            m = glm::rotate(m, glm::radians(o.rotation.y), {0, 1, 0});
            m = glm::rotate(m, glm::radians(o.rotation.z), {0, 0, 1});
            return glm::scale(m, o.scale) * spin;
        }

        glm::mat4 view() const
        {
            return glm::lookAt(glm::vec3(0.0f, 2.3f, cameraDistance), glm::vec3(0.0f), glm::vec3(0, 1, 0));
        }

        glm::mat4 projection(float aspect) const
        {
            glm::mat4 p;
            if (perspective)
                p = glm::perspectiveRH_ZO(glm::radians(fov), aspect, nearPlane, farPlane);
            else
                p = glm::orthoRH_ZO(-orthoSize * aspect, orthoSize * aspect, -orthoSize, orthoSize, nearPlane, farPlane);
            p[1][1] *= -1.0f;
            return p;
        }

        void update(float dt)
        {
            if (playing)
                time += dt * speed;
            objects[0].worldPosition = objects[0].position + (objects[0].animate ? orbit(objects[0]) : glm::vec3(0.0f));
            objects[0].model = modelMatrix(objects[0], 0);
            objects[1].model = modelMatrix(objects[1], 1);
        }

        void ui(const std::vector<Material> &materials)
        {
            ImGui::Begin("Textured Vulkan Lab");
            ImGui::Text("Albedo / Specular / Emissive textures");
            ImGui::Separator();
            if (ImGui::Button(playing ? "Pause animation" : "Resume animation"))
                playing = !playing;
            ImGui::SameLine();
            if (ImGui::Button("Reset time"))
                time = 0.0f;
            ImGui::SliderFloat("Animation speed", &speed, 0.0f, 4.0f);
            ImGui::SliderFloat("Camera distance", &cameraDistance, 3.0f, 20.0f);
            ImGui::SliderFloat("Shadow orthographic half-size", &shadowArea, 2.0f, 20.0f);
            ImGui::SliderFloat("Shadow depth bias", &depthBias, -0.01f, 0.01f, "%.5f");
            ImGui::SliderFloat("Light X", &lightPosition.x, -8.0f, 8.0f);
            ImGui::SliderFloat("Light Y", &lightPosition.y, -8.0f, 8.0f);
            ImGui::SliderFloat("Light Z", &lightPosition.z, -8.0f, 8.0f);
            for (int i = 0; i < static_cast<int>(objects.size()); ++i)
            {
                Object &o = objects[i];
                ImGui::PushID(i);
                if (ImGui::CollapsingHeader(o.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
                {
                    ImGui::Combo("Material", &o.material, [](void *data, int idx) -> const char *
                                 {
                    auto* m = static_cast<const std::vector<Material>*>(data);
                    if (idx < 0 || idx >= static_cast<int>(m->size())) return "";
                    return (*m)[idx].name.c_str(); }, const_cast<std::vector<Material> *>(&materials), static_cast<int>(materials.size()));
                    ImGui::ColorEdit4("Tint", glm::value_ptr(o.tint));
                    ImGui::DragFloat3("Position", glm::value_ptr(o.position), 0.05f);
                    ImGui::DragFloat3("Rotation", glm::value_ptr(o.rotation), 0.5f);
                    ImGui::DragFloat3("Scale", glm::value_ptr(o.scale), 0.02f, 0.05f, 4.0f);
                    ImGui::Checkbox("Animate", &o.animate);
                    ImGui::Checkbox("Advanced animated sampling", &o.advancedSampling);
                    ImGui::SliderFloat("Orbit radius", &o.orbitRadius, 0.0f, 5.0f);
                    ImGui::SliderFloat("Orbit height", &o.orbitHeight, 0.0f, 2.5f);
                    ImGui::SliderFloat("Orbit frequency", &o.orbitFrequency, 0.0f, 8.0f);
                    ImGui::SliderFloat("Spin speed", &o.spinSpeed, 0.0f, 360.0f);
                    ImGui::SliderFloat("Phase", &o.phase, 0.0f, 6.28318f);
                }
                ImGui::PopID();
            }
            ImGui::End();
        }
    };

}

namespace application
{
    namespace
    {
        using graphics::internal::context;
        constexpr uint32_t objectCount = 3;
        constexpr uint32_t materialCount = 4;

        lab::Scene scene;
        std::vector<lab::Material> materials;
        uint32_t indexCount = 0;
        lab::Buffer vertexBuffer, indexBuffer, uniformBuffer;
        lab::Buffer floorVertexBuffer, floorIndexBuffer;
        uint32_t floorIndexCount = 0;
        VkImage shadowImage = VK_NULL_HANDLE;
        VmaAllocation shadowAllocation = nullptr;
        VkImageView shadowView = VK_NULL_HANDLE;
        VkSampler shadowSampler = VK_NULL_HANDLE;
        VkPipeline shadowPipeline = VK_NULL_HANDLE;
        VkPipelineLayout shadowPipelineLayout = VK_NULL_HANDLE;
        bool shadowInitialized = false;
        constexpr uint32_t shadowResolution = 2048;
        VkDeviceSize uniformStride = 0;
        VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        VkPipeline pipeline = VK_NULL_HANDLE;
        float previousTime = 0.0f;

        bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VmaMemoryUsage memoryUsage, VmaAllocationCreateFlags flags, lab::Buffer &out, bool map = false)
        {
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            bi.size = size;
            bi.usage = usage;
            bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            VmaAllocationCreateInfo ai{};
            ai.usage = memoryUsage;
            ai.flags = flags;
            VmaAllocationInfo allocationInfo{};
            if (vmaCreateBuffer(context.allocator, &bi, &ai, &out.buffer, &out.allocation, &allocationInfo) != VK_SUCCESS)
                return false;
            if (map)
                out.mapped = allocationInfo.pMappedData;
            return true;
        }

        void destroyBuffer(lab::Buffer &b)
        {
            if (b.buffer)
                vmaDestroyBuffer(context.allocator, b.buffer, b.allocation);
            b = {};
        }

        void writeBuffer(lab::Buffer &b, const void *data, VkDeviceSize size, VkDeviceSize offset = 0)
        {
            std::memcpy(static_cast<char *>(b.mapped) + offset, data, static_cast<size_t>(size));
            vmaFlushAllocation(context.allocator, b.allocation, offset, size);
        }

        VkCommandPool makeTransientCommandPool()
        {
            VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
            info.queueFamilyIndex = context.graphics_queue_index;
            VkCommandPool pool = VK_NULL_HANDLE;
            if (vkCreateCommandPool(context.device, &info, nullptr, &pool) != VK_SUCCESS)
                return VK_NULL_HANDLE;
            return pool;
        }

        bool submitImmediate(const std::function<void(VkCommandBuffer)> &record)
        {
            VkCommandPool pool = makeTransientCommandPool();
            if (!pool)
                return false;
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = pool;
            ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ai.commandBufferCount = 1;
            VkCommandBuffer cmd = VK_NULL_HANDLE;
            if (vkAllocateCommandBuffers(context.device, &ai, &cmd) != VK_SUCCESS)
            {
                vkDestroyCommandPool(context.device, pool, nullptr);
                return false;
            }
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vkBeginCommandBuffer(cmd, &bi);
            record(cmd);
            vkEndCommandBuffer(cmd);
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.commandBufferCount = 1;
            si.pCommandBuffers = &cmd;
            VkResult r = vkQueueSubmit(context.graphics_queue, 1, &si, VK_NULL_HANDLE);
            if (r == VK_SUCCESS)
                r = vkQueueWaitIdle(context.graphics_queue);
            vkDestroyCommandPool(context.device, pool, nullptr);
            return r == VK_SUCCESS;
        }

        bool uploadDeviceBuffer(const void *data, VkDeviceSize size, VkBufferUsageFlags usage, lab::Buffer &destination)
        {
            lab::Buffer staging;
            if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY, VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT, staging, true))
                return false;
            std::memcpy(staging.mapped, data, static_cast<size_t>(size));
            vmaFlushAllocation(context.allocator, staging.allocation, 0, size);
            if (!createBuffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_ONLY, 0, destination))
            {
                destroyBuffer(staging);
                return false;
            }
            const bool ok = submitImmediate([&](VkCommandBuffer cmd)
                                            {
        VkBufferCopy copy{};
        copy.size=size;
        vkCmdCopyBuffer(cmd,staging.buffer,destination.buffer,1,&copy); });
            destroyBuffer(staging);
            return ok;
        }

        bool createTexture(const char *filename, lab::Texture &texture)
        {
            int w = 0, h = 0, channels = 0;
            stbi_uc *pixels = stbi_load(filename, &w, &h, &channels, STBI_rgb_alpha);
            if (!pixels)
            {
                std::cerr << "Image load failed: " << filename << " : " << stbi_failure_reason() << '\n';
                return false;
            }
            const VkDeviceSize size = VkDeviceSize(w) * VkDeviceSize(h) * 4;
            lab::Buffer staging;
            if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY, VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT, staging, true))
            {
                stbi_image_free(pixels);
                return false;
            }
            std::memcpy(staging.mapped, pixels, static_cast<size_t>(size));
            vmaFlushAllocation(context.allocator, staging.allocation, 0, size);
            stbi_image_free(pixels);

            VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            imageInfo.imageType = VK_IMAGE_TYPE_2D;
            imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
            imageInfo.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
            imageInfo.mipLevels = 1;
            imageInfo.arrayLayers = 1;
            imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
            imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
            imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            VmaAllocationCreateInfo allocationInfo{};
            allocationInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;
            if (vmaCreateImage(context.allocator, &imageInfo, &allocationInfo, &texture.image, &texture.allocation, nullptr) != VK_SUCCESS)
            {
                destroyBuffer(staging);
                return false;
            }

            const bool copied = submitImmediate([&](VkCommandBuffer cmd)
                                                {
        VkImageMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toTransfer.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        toTransfer.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransfer.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image=texture.image;
        toTransfer.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        toTransfer.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&toTransfer);
        VkBufferImageCopy copy{};
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent={static_cast<uint32_t>(w),static_cast<uint32_t>(h),1};
        vkCmdCopyBufferToImage(cmd,staging.buffer,texture.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        VkImageMemoryBarrier toShader{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toShader.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toShader.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toShader.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        toShader.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        toShader.image=texture.image;
        toShader.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        toShader.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        toShader.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&toShader); });
            destroyBuffer(staging);
            if (!copied)
                return false;

            VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            viewInfo.image = texture.image;
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = imageInfo.format;
            viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (vkCreateImageView(context.device, &viewInfo, nullptr, &texture.view) != VK_SUCCESS)
                return false;
            VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            samplerInfo.magFilter = VK_FILTER_LINEAR;
            samplerInfo.minFilter = VK_FILTER_LINEAR;
            samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.maxAnisotropy = 1.0f;
            samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
            samplerInfo.minLod = 0.0f;
            samplerInfo.maxLod = 0.0f;
            return vkCreateSampler(context.device, &samplerInfo, nullptr, &texture.sampler) == VK_SUCCESS;
        }

        void destroyTexture(lab::Texture &t)
        {
            if (t.sampler)
                vkDestroySampler(context.device, t.sampler, nullptr);
            if (t.view)
                vkDestroyImageView(context.device, t.view, nullptr);
            if (t.image)
                vmaDestroyImage(context.allocator, t.image, t.allocation);
            t = {};
        }

        void addMaterial(const std::string &name, const char *albedo, const char *specular, const char *emissive)
        {
            lab::Material m;
            m.name = name;
            if (!createTexture(albedo, m.albedo) || !createTexture(specular, m.specular) || !createTexture(emissive, m.emissive))
            {
                destroyTexture(m.albedo);
                destroyTexture(m.specular);
                destroyTexture(m.emissive);
                return;
            }
            materials.push_back(std::move(m));
        }

        VkShaderModule loadShader(const char *path)
        {
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (!f)
            {
                std::cerr << "Shader file not found: " << path << '\n';
                return VK_NULL_HANDLE;
            }
            std::vector<char> bytes(static_cast<size_t>(f.tellg()));
            f.seekg(0);
            f.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            ci.codeSize = bytes.size();
            ci.pCode = reinterpret_cast<const uint32_t *>(bytes.data());
            VkShaderModule module = VK_NULL_HANDLE;
            if (vkCreateShaderModule(context.device, &ci, nullptr, &module) != VK_SUCCESS)
                return VK_NULL_HANDLE;
            return module;
        }

        bool createShadowResources()
        {
            VkFormatProperties formatProperties{};
            vkGetPhysicalDeviceFormatProperties(context.physical_device, VK_FORMAT_D32_SFLOAT, &formatProperties);
            const VkFormatFeatureFlags requiredFeatures = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if ((formatProperties.optimalTilingFeatures & requiredFeatures) != requiredFeatures)
            {
                std::cerr << "D32_SFLOAT does not support depth attachment and sampling on this device\n";
                return false;
            }
            VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            imageInfo.imageType = VK_IMAGE_TYPE_2D;
            imageInfo.format = VK_FORMAT_D32_SFLOAT;
            imageInfo.extent = {shadowResolution, shadowResolution, 1};
            imageInfo.mipLevels = 1;
            imageInfo.arrayLayers = 1;
            imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
            imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
            imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            VmaAllocationCreateInfo allocationInfo{};
            allocationInfo.usage = VMA_MEMORY_USAGE_AUTO;
            if (vmaCreateImage(context.allocator, &imageInfo, &allocationInfo, &shadowImage, &shadowAllocation, nullptr) != VK_SUCCESS)
                return false;

            VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            viewInfo.image = shadowImage;
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = VK_FORMAT_D32_SFLOAT;
            viewInfo.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            if (vkCreateImageView(context.device, &viewInfo, nullptr, &shadowView) != VK_SUCCESS)
                return false;

            VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            samplerInfo.magFilter = VK_FILTER_LINEAR;
            samplerInfo.minFilter = VK_FILTER_LINEAR;
            samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
            samplerInfo.compareEnable = VK_TRUE;
            samplerInfo.compareOp = VK_COMPARE_OP_LESS;
            samplerInfo.minLod = 0.0f;
            samplerInfo.maxLod = 0.0f;
            if (vkCreateSampler(context.device, &samplerInfo, nullptr, &shadowSampler) != VK_SUCCESS)
                return false;
            return true;
        }

        bool createShadowPipeline()
        {
            VkPushConstantRange range{};
            range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
            range.offset = 0;
            range.size = sizeof(glm::mat4) * 2;
            VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            layoutInfo.pushConstantRangeCount = 1;
            layoutInfo.pPushConstantRanges = &range;
            if (vkCreatePipelineLayout(context.device, &layoutInfo, nullptr, &shadowPipelineLayout) != VK_SUCCESS)
                return false;

            VkShaderModule vert = loadShader("shaders/shadow.vert.spv");
            if (!vert)
                return false;
            VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
            stage.module = vert;
            stage.pName = "main";

            VkVertexInputBindingDescription binding{0, sizeof(lab::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
            VkVertexInputAttributeDescription attribute{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(lab::Vertex, position)};
            VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            vertexInput.vertexBindingDescriptionCount = 1;
            vertexInput.pVertexBindingDescriptions = &binding;
            vertexInput.vertexAttributeDescriptionCount = 1;
            vertexInput.pVertexAttributeDescriptions = &attribute;
            VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            viewport.viewportCount = 1;
            viewport.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            raster.polygonMode = VK_POLYGON_MODE_FILL;
            raster.cullMode = VK_CULL_MODE_NONE;
            raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            raster.depthBiasEnable = VK_TRUE;
            raster.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            depth.depthTestEnable = VK_TRUE;
            depth.depthWriteEnable = VK_TRUE;
            depth.depthCompareOp = VK_COMPARE_OP_LESS;
            VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
            VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dynamic.dynamicStateCount = 3;
            dynamic.pDynamicStates = dynamicStates;
            VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
            rendering.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
            VkGraphicsPipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            pipelineInfo.pNext = &rendering;
            pipelineInfo.stageCount = 1;
            pipelineInfo.pStages = &stage;
            pipelineInfo.pVertexInputState = &vertexInput;
            pipelineInfo.pInputAssemblyState = &assembly;
            pipelineInfo.pViewportState = &viewport;
            pipelineInfo.pRasterizationState = &raster;
            pipelineInfo.pMultisampleState = &multisample;
            pipelineInfo.pDepthStencilState = &depth;
            pipelineInfo.pColorBlendState = &blend;
            pipelineInfo.pDynamicState = &dynamic;
            pipelineInfo.layout = shadowPipelineLayout;
            pipelineInfo.renderPass = VK_NULL_HANDLE;
            const VkResult result = vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &shadowPipeline);
            vkDestroyShaderModule(context.device, vert, nullptr);
            return result == VK_SUCCESS;
        }

        bool createDescriptors()
        {
            std::array<VkDescriptorSetLayoutBinding, 5> bindings{};
            bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
            for (uint32_t i = 1; i < 5; ++i)
                bindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
            VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
            li.bindingCount = static_cast<uint32_t>(bindings.size());
            li.pBindings = bindings.data();
            if (vkCreateDescriptorSetLayout(context.device, &li, nullptr, &descriptorSetLayout) != VK_SUCCESS)
                return false;
            std::array<VkDescriptorPoolSize, 2> poolSizes{{{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, static_cast<uint32_t>(materials.size())},
                                                           {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, static_cast<uint32_t>(materials.size() * 4)}}};
            VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            pi.maxSets = static_cast<uint32_t>(materials.size());
            pi.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
            pi.pPoolSizes = poolSizes.data();
            if (vkCreateDescriptorPool(context.device, &pi, nullptr, &descriptorPool) != VK_SUCCESS)
                return false;
            std::vector<VkDescriptorSetLayout> layouts(materials.size(), descriptorSetLayout);
            std::vector<VkDescriptorSet> sets(materials.size());
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = descriptorPool;
            ai.descriptorSetCount = static_cast<uint32_t>(layouts.size());
            ai.pSetLayouts = layouts.data();
            if (vkAllocateDescriptorSets(context.device, &ai, sets.data()) != VK_SUCCESS)
                return false;
            for (size_t i = 0; i < materials.size(); ++i)
            {
                materials[i].set = sets[i];
                VkDescriptorBufferInfo bufferInfo{uniformBuffer.buffer, 0, sizeof(lab::ObjectUBO)};
                std::array<VkDescriptorImageInfo, 4> imageInfos{{{materials[i].albedo.sampler, materials[i].albedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                                 {materials[i].specular.sampler, materials[i].specular.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                                 {materials[i].emissive.sampler, materials[i].emissive.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                                 {shadowSampler, shadowView, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}}};
                std::array<VkWriteDescriptorSet, 5> writes{};
                writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                writes[0].dstSet = sets[i];
                writes[0].dstBinding = 0;
                writes[0].descriptorCount = 1;
                writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
                writes[0].pBufferInfo = &bufferInfo;
                for (uint32_t j = 1; j < 5; ++j)
                {
                    writes[j] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                    writes[j].dstSet = sets[i];
                    writes[j].dstBinding = j;
                    writes[j].descriptorCount = 1;
                    writes[j].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                    writes[j].pImageInfo = &imageInfos[j - 1];
                }
                vkUpdateDescriptorSets(context.device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
            }
            return true;
        }

        bool createPipeline()
        {
            VkPushConstantRange pushRange{};
            pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            pushRange.offset = 0;
            pushRange.size = 16;
            VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            pli.setLayoutCount = 1;
            pli.pSetLayouts = &descriptorSetLayout;
            pli.pushConstantRangeCount = 1;
            pli.pPushConstantRanges = &pushRange;
            if (vkCreatePipelineLayout(context.device, &pli, nullptr, &pipelineLayout) != VK_SUCCESS)
                return false;
            VkShaderModule vert = loadShader("shaders/lab1.vert.spv");
            VkShaderModule frag = loadShader("shaders/lab1.frag.spv");
            if (!vert || !frag)
                return false;
            VkPipelineShaderStageCreateInfo stages[2]{};
            stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
            stages[0].module = vert;
            stages[0].pName = "main";
            stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[1].module = frag;
            stages[1].pName = "main";
            VkVertexInputBindingDescription vertexBinding{0, sizeof(lab::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
            std::array<VkVertexInputAttributeDescription, 3> attrs{{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(lab::Vertex, position)},
                                                                    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(lab::Vertex, normal)},
                                                                    {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(lab::Vertex, uv)}}};
            VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            vi.vertexBindingDescriptionCount = 1;
            vi.pVertexBindingDescriptions = &vertexBinding;
            vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
            vi.pVertexAttributeDescriptions = attrs.data();
            VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            vs.viewportCount = 1;
            vs.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.polygonMode = VK_POLYGON_MODE_FILL;
            rs.cullMode = VK_CULL_MODE_NONE;
            rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            rs.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            ds.depthTestEnable = VK_TRUE;
            ds.depthWriteEnable = VK_TRUE;
            ds.depthCompareOp = VK_COMPARE_OP_LESS;
            VkPipelineColorBlendAttachmentState cb{};
            cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
            VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            cbs.attachmentCount = 1;
            cbs.pAttachments = &cb;
            std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dyn.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
            dyn.pDynamicStates = dynamicStates.data();
            VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            gp.stageCount = 2;
            gp.pStages = stages;
            gp.pVertexInputState = &vi;
            gp.pInputAssemblyState = &ia;
            gp.pViewportState = &vs;
            gp.pRasterizationState = &rs;
            gp.pMultisampleState = &ms;
            gp.pDepthStencilState = &ds;
            gp.pColorBlendState = &cbs;
            gp.pDynamicState = &dyn;
            gp.layout = pipelineLayout;
            gp.renderPass = context.render_pass;
            gp.subpass = 0;
            const VkResult result = vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &gp, nullptr, &pipeline);
            vkDestroyShaderModule(context.device, vert, nullptr);
            vkDestroyShaderModule(context.device, frag, nullptr);
            return result == VK_SUCCESS;
        }
    }

    bool initialize()
    {
        const lab::Mesh mesh = lab::make_octahedron();
        indexCount = static_cast<uint32_t>(mesh.indices.size());
        if (!uploadDeviceBuffer(mesh.vertices.data(), mesh.vertices.size() * sizeof(lab::Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertexBuffer))
            return false;
        if (!uploadDeviceBuffer(mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, indexBuffer))
            return false;
        const lab::Mesh floorMesh = lab::make_floor(18.0f);
        floorIndexCount = static_cast<uint32_t>(floorMesh.indices.size());
        if (!uploadDeviceBuffer(floorMesh.vertices.data(), floorMesh.vertices.size() * sizeof(lab::Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, floorVertexBuffer))
            return false;
        if (!uploadDeviceBuffer(floorMesh.indices.data(), floorMesh.indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, floorIndexBuffer))
            return false;
        if (!createShadowResources())
            return false;
        const VkDeviceSize alignment = context.physical_device ? 256 : 256;
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(context.physical_device, &properties);
        uniformStride = (sizeof(lab::ObjectUBO) + properties.limits.minUniformBufferOffsetAlignment - 1) / properties.limits.minUniformBufferOffsetAlignment * properties.limits.minUniformBufferOffsetAlignment;
        if (uniformStride < alignment)
            uniformStride = (sizeof(lab::ObjectUBO) + alignment - 1) / alignment * alignment;
        if (!createBuffer(uniformStride * objectCount, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT, uniformBuffer, true))
            return false;
        addMaterial("Stone", "textures/stone_albedo.ppm", "textures/stone_specular.ppm", "textures/black.ppm");
        addMaterial("Neon", "textures/neon_albedo.ppm", "textures/black.ppm", "textures/neon_emissive.ppm");
        addMaterial("Metal", "textures/metal_albedo.ppm", "textures/metal_specular.ppm", "textures/black.ppm");
        addMaterial("Magma", "textures/magma_albedo.ppm", "textures/magma_specular.ppm", "textures/magma_emissive.ppm");
        if (materials.empty())
            return false;
        for (auto &o : scene.objects)
            o.material = std::min(o.material, static_cast<int>(materials.size() - 1));
        if (!createDescriptors())
            return false;
        if (!createPipeline())
            return false;
        if (!createShadowPipeline())
            return false;
        previousTime = 0.0f;
        return true;
    }

    void shutdown()
    {
        vkQueueWaitIdle(context.graphics_queue);
        if (pipeline)
            vkDestroyPipeline(context.device, pipeline, nullptr);
        if (shadowPipeline)
            vkDestroyPipeline(context.device, shadowPipeline, nullptr);
        if (shadowPipelineLayout)
            vkDestroyPipelineLayout(context.device, shadowPipelineLayout, nullptr);
        if (shadowSampler)
            vkDestroySampler(context.device, shadowSampler, nullptr);
        if (shadowView)
            vkDestroyImageView(context.device, shadowView, nullptr);
        if (shadowImage)
            vmaDestroyImage(context.allocator, shadowImage, shadowAllocation);
        shadowSampler = VK_NULL_HANDLE;
        shadowView = VK_NULL_HANDLE;
        shadowImage = VK_NULL_HANDLE;
        if (pipelineLayout)
            vkDestroyPipelineLayout(context.device, pipelineLayout, nullptr);
        if (descriptorPool)
            vkDestroyDescriptorPool(context.device, descriptorPool, nullptr);
        if (descriptorSetLayout)
            vkDestroyDescriptorSetLayout(context.device, descriptorSetLayout, nullptr);
        for (auto &m : materials)
        {
            destroyTexture(m.albedo);
            destroyTexture(m.specular);
            destroyTexture(m.emissive);
        }
        materials.clear();
        destroyBuffer(uniformBuffer);
        destroyBuffer(floorIndexBuffer);
        destroyBuffer(floorVertexBuffer);
        destroyBuffer(indexBuffer);
        destroyBuffer(vertexBuffer);
    }

    void update(double time)
    {
        float dt = static_cast<float>(time - previousTime);
        previousTime = static_cast<float>(time);
        if (dt > 0.1f)
            dt = 0.1f;
        scene.update(dt);
        scene.ui(materials);
    }

    void render(const graphics::internal::FrameData &fd)
    {
        if (!fd.command_buffer)
            return;
        const VkExtent2D extent = context.swapchain_extent;
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
        glm::mat4 lightView = glm::lookAtRH(scene.lightPosition, glm::vec3(0.0f), glm::vec3(0, 1, 0));
        glm::mat4 lightProjection = glm::orthoRH_ZO(-scene.shadowArea, scene.shadowArea,
                                                    -scene.shadowArea, scene.shadowArea, 0.1f, 35.0f);
        lightProjection[1][1] *= -1.0f;
        const glm::mat4 lightVP = lightProjection * lightView;
        const glm::mat4 vp = scene.projection(aspect) * scene.view();
        const glm::mat4 floorModel = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.25f, 0.0f));

        for (uint32_t i = 0; i < objectCount; ++i)
        {
            lab::ObjectUBO ubo{};
            if (i < 2)
            {
                lab::Object &o = scene.objects[i];
                ubo.mvp = vp * o.model;
                ubo.model = o.model;
                ubo.tint = o.tint;
                ubo.lightPos = glm::vec4(scene.lightPosition, 1.0f);
            }
            else
            {
                ubo.mvp = vp * floorModel;
                ubo.model = floorModel;
                ubo.tint = glm::vec4(0.62f, 0.66f, 0.72f, 1.0f);
                ubo.lightPos = glm::vec4(scene.lightPosition, 1.0f);
            }
            ubo.viewPos = glm::vec4(0.0f, 2.3f, scene.cameraDistance, 1.0f);
            ubo.lightVP = lightVP;
            writeBuffer(uniformBuffer, &ubo, sizeof(ubo), uniformStride * i);
        }

        VkCommandBuffer cmd = fd.command_buffer;
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);

        VkImageMemoryBarrier toDepth{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toDepth.srcAccessMask = shadowInitialized ? VK_ACCESS_SHADER_READ_BIT : 0;
        toDepth.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        toDepth.oldLayout = shadowInitialized ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
        toDepth.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        toDepth.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDepth.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDepth.image = shadowImage;
        toDepth.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd,
                             shadowInitialized ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toDepth);

        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depthAttachment.imageView = shadowView;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo shadowRendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        shadowRendering.renderArea = {{0, 0}, {shadowResolution, shadowResolution}};
        shadowRendering.layerCount = 1;
        shadowRendering.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering(cmd, &shadowRendering);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
        VkViewport shadowViewport{0.0f, 0.0f, static_cast<float>(shadowResolution), static_cast<float>(shadowResolution), 0.0f, 1.0f};
        VkRect2D shadowScissor{{0, 0}, {shadowResolution, shadowResolution}};
        vkCmdSetViewport(cmd, 0, 1, &shadowViewport);
        vkCmdSetScissor(cmd, 0, 1, &shadowScissor);
        vkCmdSetDepthBias(cmd, scene.depthBias, 0.0f, 1.0f);
        VkDeviceSize vertexOffset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer.buffer, &vertexOffset);
        vkCmdBindIndexBuffer(cmd, indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
        struct ShadowPush
        {
            glm::mat4 lightVP;
            glm::mat4 model;
        } shadowPush{};
        shadowPush.lightVP = lightVP;
        for (uint32_t i = 0; i < 2; ++i)
        {
            shadowPush.model = scene.objects[i].model;
            vkCmdPushConstants(cmd, shadowPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(shadowPush), &shadowPush);
            vkCmdDrawIndexed(cmd, indexCount, 1, 0, 0, 0);
        }
        vkCmdBindVertexBuffers(cmd, 0, 1, &floorVertexBuffer.buffer, &vertexOffset);
        vkCmdBindIndexBuffer(cmd, floorIndexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
        shadowPush.model = floorModel;
        vkCmdPushConstants(cmd, shadowPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(shadowPush), &shadowPush);
        vkCmdDrawIndexed(cmd, floorIndexCount, 1, 0, 0, 0);
        vkCmdEndRendering(cmd);

        VkImageMemoryBarrier toSample{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toSample.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        toSample.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        toSample.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        toSample.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        toSample.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSample.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSample.image = shadowImage;
        toSample.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toSample);
        shadowInitialized = true;

        std::array<VkClearValue, 2> clear{};
        clear[0].color = {{0.025f, 0.03f, 0.055f, 1.0f}};
        clear[1].depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass = context.render_pass;
        rp.framebuffer = fd.framebuffer;
        rp.renderArea = {{0, 0}, extent};
        rp.clearValueCount = static_cast<uint32_t>(clear.size());
        rp.pClearValues = clear.data();
        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
        VkRect2D scissor{{0, 0}, extent};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        struct PushData
        {
            float time;
            int sampling;
            float blend;
            float padding;
        } push{scene.time, 0, 0.5f, 0.0f};
        for (uint32_t i = 0; i < 2; ++i)
        {
            lab::Object &o = scene.objects[i];
            if (materials.empty())
                continue;
            const int materialIndex = std::clamp(o.material, 0, static_cast<int>(materials.size() - 1));
            uint32_t dynamicOffset = static_cast<uint32_t>(uniformStride * i);
            vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer.buffer, &vertexOffset);
            vkCmdBindIndexBuffer(cmd, indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &materials[materialIndex].set, 1, &dynamicOffset);
            push.time = scene.time;
            push.sampling = o.advancedSampling ? 1 : 0;
            push.blend = 0.5f;
            vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
            vkCmdDrawIndexed(cmd, indexCount, 1, 0, 0, 0);
        }
        if (!materials.empty())
        {
            const uint32_t dynamicOffset = static_cast<uint32_t>(uniformStride * 2);
            vkCmdBindVertexBuffers(cmd, 0, 1, &floorVertexBuffer.buffer, &vertexOffset);
            vkCmdBindIndexBuffer(cmd, floorIndexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &materials[0].set, 1, &dynamicOffset);
            push.time = scene.time;
            push.sampling = 0;
            push.blend = 0.5f;
            vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
            vkCmdDrawIndexed(cmd, floorIndexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);
    }
}
