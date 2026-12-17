#include "application.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

#include <imgui.h>

#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace lab2
{

    constexpr int kObjects = 3;
    constexpr int kMaxLights = 64;

    struct Vertex
    {
        glm::vec3 pos;
        glm::vec3 normal;
    };

    struct Mesh
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    inline Mesh make_octahedron()
    {
        Mesh m;
        const glm::vec3 p[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

        for (int sx : {1, -1})
            for (int sy : {1, -1})
                for (int sz : {1, -1})
                {
                    uint32_t X = sx > 0 ? 0 : 1;
                    uint32_t Y = sy > 0 ? 2 : 3;
                    uint32_t Z = sz > 0 ? 4 : 5;

                    uint32_t tri[3];
                    if (sx * sy * sz > 0)
                    {
                        tri[0] = Y;
                        tri[1] = Z;
                        tri[2] = X;
                    }
                    else
                    {
                        tri[0] = Y;
                        tri[1] = X;
                        tri[2] = Z;
                    }

                    const glm::vec3 a = p[tri[0]], b = p[tri[1]], c = p[tri[2]];

                    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));

                    for (int k = 0; k < 3; ++k)
                    {
                        m.indices.push_back(uint32_t(m.vertices.size()));
                        m.vertices.push_back({p[tri[k]], n});
                    }
                }
        return m;
    }

    inline Mesh make_floor(float s)
    {
        Mesh m;
        const glm::vec3 n(0, 1, 0);
        m.vertices = {{{-s, 0, -s}, n}, {{-s, 0, s}, n}, {{s, 0, s}, n}, {{s, 0, -s}, n}};
        m.indices = {0, 1, 2, 0, 2, 3};
        return m;
    }

    inline Mesh make_cube()
    {
        Mesh m;

        const glm::vec3 faces[6][4] = {
            {{-1, -1, -1}, {-1, 1, -1}, {1, 1, -1}, {1, -1, -1}},
            {{1, -1, 1}, {1, 1, 1}, {-1, 1, 1}, {-1, -1, 1}},
            {{-1, -1, -1}, {-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}},
            {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}},
            {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}},
            {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}}};

        const glm::vec3 normals[6] = {
            {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}};

        for (int i = 0; i < 6; ++i)
        {
            for (int j = 0; j < 4; ++j)
            {
                m.vertices.push_back({faces[i][j], normals[i]});
            }

            uint32_t k = i * 4;
            m.indices.insert(m.indices.end(), {k, k + 1, k + 2,
                                               k, k + 2, k + 3});
        }

        return m;
    }
    inline Mesh make_cone_lines(int seg = 32)
    {
        Mesh m;
        m.vertices.push_back({{0, 0, 0}, {0, 0, 0}});
        for (int i = 0; i < seg; ++i)
        {
            float t = 2.f * 3.14159265f * float(i) / float(seg);
            m.vertices.push_back({{std::cos(t), std::sin(t), 1.f}, {0, 0, 0}});
        }
        for (int i = 0; i < seg; ++i)
        {
            m.indices.push_back(1 + i);
            m.indices.push_back(1 + (i + 1) % seg);
            if (i % (seg / 4) == 0)
            {
                m.indices.push_back(0);
                m.indices.push_back(1 + i);
            }
        }
        return m;
    }

    struct SceneUBO
    {
        glm::mat4 viewProj;
        glm::vec4 cameraPos;
        glm::vec4 ambient;
        glm::vec4 dirLightDir;
        glm::vec4 dirLightColor;
        glm::ivec4 counts;
    };

    struct ModelUBO
    {
        glm::mat4 model;
        glm::mat4 normalMat;
        glm::vec4 albedo;
        glm::vec4 specular;
    };

    struct GpuPointLight
    {
        glm::vec4 position;
        glm::vec4 color;
    };

    struct GpuSpotLight
    {
        glm::vec4 position;
        glm::vec4 direction;
        glm::vec4 color;
        glm::vec4 cone;
    };

    struct UnlitPC
    {
        glm::mat4 mvp;
        glm::vec4 color;
    };

    struct Material
    {
        glm::vec3 albedo{0.8f};
        glm::vec3 specular{1.f};
        float shininess = 32.f;
    };

    struct Object
    {
        const char *name = "";
        int mesh = 0;
        glm::vec3 position{0.f};
        glm::vec3 rotation{0.f};
        glm::vec3 scale{1.f};
        Material mat;

        bool animate = false;
        float spinSpeed = 0.f;
        int orbitParent = -1;
        float orbitRadius = 3.f;
        float orbitSpeed = 1.f;
        float orbitHeight = 0.f;

        glm::vec3 worldPos{0.f};
        glm::mat4 model{1.f};
    };

    struct DirLight
    {
        glm::vec3 direction{-0.4f, -1.f, -0.3f};
        glm::vec3 color{1.f, 0.95f, 0.9f};
        float intensity = 0.45f;
    };

    struct PointLight
    {
        glm::vec3 pos{0.f, 1.f, 0.f};
        glm::vec3 color{1.f};
        float intensity = 10.f;
        bool orbit = false;
        float orbitRadius = 3.f;
        float orbitSpeed = 0.6f;
        glm::vec3 worldPos{0.f};
    };

    struct SpotLight
    {
        glm::vec3 pos{0.f, 4.f, 3.f};
        glm::vec3 dir{0.f, -1.f, -0.5f};
        glm::vec3 color{1.f};
        float intensity = 25.f;
        float innerDeg = 12.f;
        float outerDeg = 22.f;
    };

    struct Camera
    {
        glm::vec3 pos{0.f, 2.f, 9.f};
        float yawDeg = 0.f;
        float pitchDeg = -12.f;
        float fovDeg = 60.f;
        float nearZ = 0.1f, farZ = 100.f;
        float moveSpeed = 4.f;

        glm::vec3 forward() const
        {
            float y = glm::radians(yawDeg), p = glm::radians(pitchDeg);
            return {std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)};
        }
    };

    inline glm::vec3 safeNormalize(const glm::vec3 &v, const glm::vec3 &fallback)
    {
        float l = glm::length(v);
        return l > 1e-4f ? v / l : fallback;
    }

    struct Scene
    {
        Object obj[kObjects];
        Camera cam;
        glm::vec3 ambientColor{0.12f, 0.13f, 0.18f};
        float ambientIntensity = 1.f;
        DirLight dirLight;
        std::vector<PointLight> pointLights;
        std::vector<SpotLight> spotLights;

        bool showLights = true;
        bool showCones = true;
        bool playing = true;
        float speed = 1.f;
        float time = 0.f;

        Scene()
        {
            obj[0].name = "Octahedron A";
            obj[0].scale = glm::vec3(1.3f);
            obj[0].animate = true;
            obj[0].spinSpeed = 30.f;
            obj[0].mat.albedo = {0.85f, 0.35f, 0.3f};
            obj[0].mat.shininess = 64.f;

            obj[1].name = "Octahedron B";
            obj[1].scale = glm::vec3(0.6f);
            obj[1].animate = true;
            obj[1].spinSpeed = 90.f;
            obj[1].orbitParent = 0;
            obj[1].orbitRadius = 3.2f;
            obj[1].orbitSpeed = 0.8f;
            obj[1].orbitHeight = 0.3f;
            obj[1].mat.albedo = {0.3f, 0.6f, 0.9f};
            obj[1].mat.shininess = 128.f;

            obj[2].name = "Floor";
            obj[2].mesh = 1;
            obj[2].position = {0.f, -1.5f, 0.f};
            obj[2].scale = glm::vec3(1.f);
            obj[2].mat.albedo = glm::vec3(0.55f);
            obj[2].mat.specular = glm::vec3(0.2f);
            obj[2].mat.shininess = 16.f;

            PointLight pl;
            pl.pos = {0.f, 1.2f, 0.f};
            pl.color = {1.f, 0.55f, 0.3f};
            pl.intensity = 7.f;
            pl.orbit = true;
            pl.orbitRadius = 4.f;
            pointLights.push_back(pl);

            SpotLight sl;
            sl.color = {0.45f, 0.65f, 1.f};
            sl.dir = glm::normalize(glm::vec3(0.f, 0.f, 0.f) - sl.pos);
            spotLights.push_back(sl);
        }

        glm::mat4 view() const
        {
            return glm::lookAt(cam.pos, cam.pos + cam.forward(), glm::vec3(0, 1, 0));
        }

        glm::mat4 projection(float aspect) const
        {
            glm::mat4 p = glm::perspectiveRH_ZO(glm::radians(cam.fovDeg), aspect, cam.nearZ, cam.farZ);
            p[1][1] *= -1.f;
            return p;
        }

        void updateCamera(float dt)
        {
            ImGuiIO &io = ImGui::GetIO();
            if (!io.WantCaptureMouse && ImGui::IsMouseDown(ImGuiMouseButton_Right))
            {
                cam.yawDeg += io.MouseDelta.x * 0.15f;
                cam.pitchDeg -= io.MouseDelta.y * 0.15f;
                cam.pitchDeg = glm::clamp(cam.pitchDeg, -89.f, 89.f);
            }
            if (!io.WantCaptureKeyboard)
            {
                const glm::vec3 f = cam.forward();
                const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
                glm::vec3 d(0.f);
                if (ImGui::IsKeyDown(ImGuiKey_W))
                    d += f;
                if (ImGui::IsKeyDown(ImGuiKey_S))
                    d -= f;
                if (ImGui::IsKeyDown(ImGuiKey_D))
                    d += r;
                if (ImGui::IsKeyDown(ImGuiKey_A))
                    d -= r;
                if (ImGui::IsKeyDown(ImGuiKey_E))
                    d.y += 1.f;
                if (ImGui::IsKeyDown(ImGuiKey_Q))
                    d.y -= 1.f;
                if (glm::length(d) > 1e-4f)
                    cam.pos += glm::normalize(d) * cam.moveSpeed * dt;
            }
        }

        void update(float dt)
        {
            if (playing)
                time += dt * speed;

            for (int i = 0; i < kObjects; ++i)
            {
                Object &o = obj[i];
                glm::vec3 pos = o.position;
                float spin = 0.f;
                if (o.animate)
                {
                    if (o.orbitParent >= 0)
                    {
                        float a = time * o.orbitSpeed;
                        pos += obj[o.orbitParent].worldPos +
                               glm::vec3(std::cos(a) * o.orbitRadius, o.orbitHeight,
                                         std::sin(a) * o.orbitRadius);
                    }
                    spin = o.spinSpeed * time;
                }
                o.worldPos = pos;

                glm::mat4 m = glm::translate(glm::mat4(1.f), pos);
                m = glm::rotate(m, glm::radians(o.rotation.z), {0, 0, 1});
                m = glm::rotate(m, glm::radians(o.rotation.y), {0, 1, 0});
                m = glm::rotate(m, glm::radians(o.rotation.x), {1, 0, 0});
                m = glm::rotate(m, glm::radians(spin), {0, 1, 0});
                o.model = glm::scale(m, o.scale);
            }

            for (auto &l : pointLights)
            {
                l.worldPos = l.pos;
                if (l.orbit)
                {
                    float a = time * l.orbitSpeed;
                    l.worldPos += glm::vec3(std::cos(a) * l.orbitRadius, 0.f, std::sin(a) * l.orbitRadius);
                }
            }

            updateCamera(dt);
        }

        SceneUBO sceneUbo(float aspect) const
        {
            SceneUBO u;
            u.viewProj = projection(aspect) * view();
            u.cameraPos = glm::vec4(cam.pos, 1.f);
            u.ambient = glm::vec4(ambientColor * ambientIntensity, 1.f);
            u.dirLightDir = glm::vec4(safeNormalize(dirLight.direction, {0, -1, 0}), 0.f);
            u.dirLightColor = glm::vec4(dirLight.color, dirLight.intensity);
            u.counts = glm::ivec4(int(pointLights.size()), int(spotLights.size()), 0, 0);
            return u;
        }

        ModelUBO modelUbo(int i) const
        {
            const Object &o = obj[i];
            ModelUBO u;
            u.model = o.model;

            u.normalMat = glm::mat4(glm::transpose(glm::inverse(glm::mat3(o.model))));
            u.albedo = glm::vec4(o.mat.albedo, 1.f);
            u.specular = glm::vec4(o.mat.specular, o.mat.shininess);
            return u;
        }

        void gpuPointLights(std::vector<GpuPointLight> &out) const
        {
            out.clear();
            for (const auto &l : pointLights)
                out.push_back({glm::vec4(l.worldPos, 1.f), glm::vec4(l.color, l.intensity)});
        }

        void gpuSpotLights(std::vector<GpuSpotLight> &out) const
        {
            out.clear();
            for (const auto &l : spotLights)
            {
                float outer = std::cos(glm::radians(l.outerDeg));

                float inner = std::max(std::cos(glm::radians(l.innerDeg)), outer + 1e-4f);
                out.push_back({glm::vec4(l.pos, 1.f),
                               glm::vec4(safeNormalize(l.dir, {0, -1, 0}), 0.f),
                               glm::vec4(l.color, l.intensity),
                               glm::vec4(inner, outer, 0.f, 0.f)});
            }
        }

        glm::mat4 coneModel(const SpotLight &l, float length) const
        {
            glm::vec3 f = safeNormalize(l.dir, {0, -1, 0});
            glm::vec3 up = std::abs(f.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
            glm::vec3 r = glm::normalize(glm::cross(f, up));
            glm::vec3 u = glm::cross(r, f);
            float rad = length * std::tan(glm::radians(std::min(l.outerDeg, 85.f)));
            return glm::mat4(glm::vec4(r * rad, 0.f), glm::vec4(u * rad, 0.f),
                             glm::vec4(f * length, 0.f), glm::vec4(l.pos, 1.f));
        }

        void drawUI()
        {
            ImGui::Begin("Lab 2: Camera and lighting");

            if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::TextWrapped("Hold RMB + mouse: look, W/A/S/D: move, Q/E: down/up");
                ImGui::DragFloat3("Position##cam", &cam.pos.x, 0.05f);
                ImGui::SliderFloat("Yaw (deg)", &cam.yawDeg, -180.f, 180.f);
                ImGui::SliderFloat("Pitch (deg)", &cam.pitchDeg, -89.f, 89.f);
                ImGui::SliderFloat("FOV (deg)", &cam.fovDeg, 20.f, 120.f);
                ImGui::SliderFloat("Near", &cam.nearZ, 0.01f, 5.f);
                ImGui::SliderFloat("Far", &cam.farZ, 10.f, 200.f);
                ImGui::SliderFloat("Move speed", &cam.moveSpeed, 0.5f, 20.f);
                if (ImGui::Button("Reset camera"))
                    cam = Camera();
            }

            if (ImGui::CollapsingHeader("Animation"))
            {
                if (ImGui::Button(playing ? "Pause" : "Play"))
                    playing = !playing;
                ImGui::SameLine();
                if (ImGui::Button("Reset time"))
                    time = 0.f;
                ImGui::SliderFloat("Speed", &speed, 0.f, 5.f);
            }

            if (ImGui::CollapsingHeader("Ambient + directional light", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::ColorEdit3("Ambient color", &ambientColor.x);
                ImGui::SliderFloat("Ambient intensity", &ambientIntensity, 0.f, 3.f);
                ImGui::DragFloat3("Direction", &dirLight.direction.x, 0.01f);
                ImGui::ColorEdit3("Color##dir", &dirLight.color.x);
                ImGui::SliderFloat("Intensity##dir", &dirLight.intensity, 0.f, 5.f);
            }

            if (ImGui::CollapsingHeader("Point lights", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool full = int(pointLights.size()) >= kMaxLights;
                ImGui::BeginDisabled(full);
                if (ImGui::Button("Add point light##add"))
                    pointLights.push_back(PointLight());
                ImGui::EndDisabled();

                int remove = -1;
                for (int i = 0; i < int(pointLights.size()); ++i)
                {
                    PointLight &l = pointLights[i];
                    char label[32];
                    std::snprintf(label, sizeof label, "Point light %d", i);
                    ImGui::PushID(i);
                    if (ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen))
                    {
                        ImGui::DragFloat3("Position", &l.pos.x, 0.05f);
                        ImGui::ColorEdit3("Color", &l.color.x);
                        ImGui::SliderFloat("Intensity", &l.intensity, 0.f, 100.f, "%.2f",
                                           ImGuiSliderFlags_Logarithmic);
                        ImGui::Checkbox("Orbit", &l.orbit);
                        if (l.orbit)
                        {
                            ImGui::SliderFloat("Orbit radius", &l.orbitRadius, 0.f, 8.f);
                            ImGui::SliderFloat("Orbit speed", &l.orbitSpeed, -3.f, 3.f);
                        }
                        if (ImGui::Button("Remove"))
                            remove = i;
                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                }
                if (remove >= 0)
                    pointLights.erase(pointLights.begin() + remove);
            }

            if (ImGui::CollapsingHeader("Spot lights", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool full = int(spotLights.size()) >= kMaxLights;
                ImGui::BeginDisabled(full);
                if (ImGui::Button("Add spot light##add"))
                    spotLights.push_back(SpotLight());
                ImGui::EndDisabled();

                int remove = -1;
                for (int i = 0; i < int(spotLights.size()); ++i)
                {
                    SpotLight &l = spotLights[i];
                    char label[32];
                    std::snprintf(label, sizeof label, "Spot light %d", i);
                    ImGui::PushID(1000 + i);
                    if (ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen))
                    {
                        ImGui::DragFloat3("Position", &l.pos.x, 0.05f);
                        ImGui::DragFloat3("Direction", &l.dir.x, 0.01f);
                        if (ImGui::Button("Aim at origin"))
                            l.dir = safeNormalize(-l.pos, {0, -1, 0});
                        ImGui::ColorEdit3("Color", &l.color.x);
                        ImGui::SliderFloat("Intensity", &l.intensity, 0.f, 300.f, "%.2f",
                                           ImGuiSliderFlags_Logarithmic);
                        ImGui::SliderFloat("Outer angle (deg)", &l.outerDeg, 1.f, 85.f);
                        ImGui::SliderFloat("Inner angle (deg)", &l.innerDeg, 0.f, l.outerDeg);
                        if (l.innerDeg > l.outerDeg)
                            l.innerDeg = l.outerDeg;
                        if (ImGui::Button("Remove"))
                            remove = i;
                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                }
                if (remove >= 0)
                    spotLights.erase(spotLights.begin() + remove);
            }

            if (ImGui::CollapsingHeader("Light visualization", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Checkbox("Show light sources (cubes)", &showLights);
                ImGui::Checkbox("Show spot light cones", &showCones);
            }

            for (int i = 0; i < kObjects; ++i)
            {
                Object &o = obj[i];
                ImGui::PushID(2000 + i);
                if (ImGui::CollapsingHeader(o.name))
                {
                    ImGui::DragFloat3("Position", &o.position.x, 0.05f);
                    ImGui::DragFloat3("Rotation (deg)", &o.rotation.x, 0.5f);
                    ImGui::DragFloat3("Scale", &o.scale.x, 0.02f, 0.05f, 20.f);
                    ImGui::ColorEdit3("Albedo", &o.mat.albedo.x);
                    ImGui::ColorEdit3("Specular color", &o.mat.specular.x);
                    ImGui::SliderFloat("Shininess", &o.mat.shininess, 1.f, 512.f, "%.1f",
                                       ImGuiSliderFlags_Logarithmic);
                    ImGui::Checkbox("Animate", &o.animate);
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
        constexpr int kModelCount = lab2::kObjects + 2 * lab2::kMaxLights;

        struct Buffer
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            VmaAllocation allocation = nullptr;
            void *mapped = nullptr;
        };

        struct GpuMesh
        {
            Buffer vertices;
            Buffer indices;
            uint32_t indexCount = 0;
        };

        enum MeshId
        {
            MeshOctahedron = 0,
            MeshFloor,
            MeshCube,
            MeshCone,
            MeshCount
        };

        lab2::Scene scene;
        double last_time = 0.0;

        GpuMesh meshes[MeshCount];

        Buffer scene_ubo;
        Buffer point_lights_buffer;
        Buffer spot_lights_buffer;
        Buffer model_ubos[kModelCount];

        VkDescriptorSetLayout scene_set_layout;
        VkDescriptorSetLayout model_set_layout;
        VkDescriptorPool descriptor_pool;
        VkDescriptorSet scene_set;
        VkDescriptorSet model_sets[kModelCount];

        VkPipelineLayout lit_layout;
        VkPipelineLayout unlit_layout;
        VkPipeline lit_pipeline;
        VkPipeline unlit_triangles_pipeline;
        VkPipeline unlit_lines_pipeline;

        bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, Buffer &out)
        {
            const VkBufferCreateInfo buffer_info = {
                .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                .size = size,
                .usage = usage,
                .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            };
            const VmaAllocationCreateInfo alloc_info = {
                .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                         VMA_ALLOCATION_CREATE_MAPPED_BIT,
                .usage = VMA_MEMORY_USAGE_AUTO,
            };
            VmaAllocationInfo info;
            if (vmaCreateBuffer(context.allocator, &buffer_info, &alloc_info,
                                &out.buffer, &out.allocation, &info) != VK_SUCCESS)
            {
                return false;
            }
            out.mapped = info.pMappedData;
            return true;
        }

        void upload(Buffer &b, const void *data, size_t size)
        {
            std::memcpy(b.mapped, data, size);
            vmaFlushAllocation(context.allocator, b.allocation, 0, VK_WHOLE_SIZE);
        }

        void destroyBuffer(Buffer &b)
        {
            if (b.buffer != VK_NULL_HANDLE)
                vmaDestroyBuffer(context.allocator, b.buffer, b.allocation);
            b = {};
        }

        bool createMesh(const lab2::Mesh &m, GpuMesh &out)
        {
            const size_t vb = m.vertices.size() * sizeof(lab2::Vertex);
            const size_t ib = m.indices.size() * sizeof(uint32_t);
            if (!createBuffer(vb, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, out.vertices) ||
                !createBuffer(ib, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, out.indices))
            {
                return false;
            }
            upload(out.vertices, m.vertices.data(), vb);
            upload(out.indices, m.indices.data(), ib);
            out.indexCount = uint32_t(m.indices.size());
            return true;
        }

        VkShaderModule loadShader(const char *path)
        {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file)
            {
                std::cerr << "Failed to open shader " << path << " (working directory must be the project root)\n";
                return VK_NULL_HANDLE;
            }
            std::vector<char> code(size_t(file.tellg()));
            file.seekg(0);
            file.read(code.data(), std::streamsize(code.size()));

            const VkShaderModuleCreateInfo info = {
                .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                .codeSize = code.size(),
                .pCode = reinterpret_cast<const uint32_t *>(code.data()),
            };
            VkShaderModule module = VK_NULL_HANDLE;
            if (vkCreateShaderModule(context.device, &info, nullptr, &module) != VK_SUCCESS)
            {
                std::cerr << "Failed to create shader module " << path << '\n';
            }
            return module;
        }

        VkPipeline createPipeline(VkPipelineLayout layout, const char *vs_path, const char *fs_path,
                                  VkPrimitiveTopology topology, VkCullModeFlags cull)
        {
            VkShaderModule vert = loadShader(vs_path);
            VkShaderModule frag = loadShader(fs_path);
            if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE)
            {
                if (vert != VK_NULL_HANDLE)
                    vkDestroyShaderModule(context.device, vert, nullptr);
                if (frag != VK_NULL_HANDLE)
                    vkDestroyShaderModule(context.device, frag, nullptr);
                return VK_NULL_HANDLE;
            }

            const VkPipelineShaderStageCreateInfo stages[] = {
                {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                 .stage = VK_SHADER_STAGE_VERTEX_BIT,
                 .module = vert,
                 .pName = "main"},
                {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                 .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
                 .module = frag,
                 .pName = "main"},
            };

            const VkVertexInputBindingDescription vertex_binding = {
                .binding = 0, .stride = sizeof(lab2::Vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX};

            const VkVertexInputAttributeDescription vertex_attributes[] = {
                {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = offsetof(lab2::Vertex, pos)},
                {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = offsetof(lab2::Vertex, normal)},
            };

            const VkPipelineVertexInputStateCreateInfo vertex_input = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
                .vertexBindingDescriptionCount = 1,
                .pVertexBindingDescriptions = &vertex_binding,
                .vertexAttributeDescriptionCount = 2,
                .pVertexAttributeDescriptions = vertex_attributes,
            };

            const VkPipelineInputAssemblyStateCreateInfo input_assembly = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
                .topology = topology,
            };

            const VkPipelineViewportStateCreateInfo viewport_state = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
                .viewportCount = 1,
                .scissorCount = 1,
            };

            const VkPipelineRasterizationStateCreateInfo rasterization = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
                .polygonMode = VK_POLYGON_MODE_FILL,
                .cullMode = cull,
                .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
                .lineWidth = 1.0f,
            };

            const VkPipelineMultisampleStateCreateInfo multisample = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
                .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            };

            const VkPipelineDepthStencilStateCreateInfo depth_stencil = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
                .depthTestEnable = VK_TRUE,
                .depthWriteEnable = VK_TRUE,
                .depthCompareOp = VK_COMPARE_OP_LESS,
            };

            const VkPipelineColorBlendAttachmentState blend_attachment = {
                .blendEnable = VK_FALSE,
                .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                  VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
            };

            const VkPipelineColorBlendStateCreateInfo blend = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                .attachmentCount = 1,
                .pAttachments = &blend_attachment,
            };

            const VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            const VkPipelineDynamicStateCreateInfo dynamic = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
                .dynamicStateCount = 2,
                .pDynamicStates = dynamic_states,
            };

            const VkGraphicsPipelineCreateInfo info = {
                .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                .stageCount = 2,
                .pStages = stages,
                .pVertexInputState = &vertex_input,
                .pInputAssemblyState = &input_assembly,
                .pViewportState = &viewport_state,
                .pRasterizationState = &rasterization,
                .pMultisampleState = &multisample,
                .pDepthStencilState = &depth_stencil,
                .pColorBlendState = &blend,
                .pDynamicState = &dynamic,
                .layout = layout,
                .renderPass = context.render_pass,
                .subpass = 0,
            };

            VkPipeline pipeline = VK_NULL_HANDLE;
            const VkResult result =
                vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);

            vkDestroyShaderModule(context.device, vert, nullptr);
            vkDestroyShaderModule(context.device, frag, nullptr);

            if (result != VK_SUCCESS)
            {
                std::cerr << "Failed to create graphics pipeline (" << vs_path << ")\n";
                return VK_NULL_HANDLE;
            }
            return pipeline;
        }

    }

    bool initialize()
    {
        VkDevice device = context.device;

        if (!createMesh(lab2::make_octahedron(), meshes[MeshOctahedron]) ||
            !createMesh(lab2::make_floor(10.f), meshes[MeshFloor]) ||
            !createMesh(lab2::make_cube(), meshes[MeshCube]) ||
            !createMesh(lab2::make_cone_lines(), meshes[MeshCone]))
        {
            std::cerr << "Failed to create mesh buffers\n";
            return false;
        }

        bool ok = createBuffer(sizeof(lab2::SceneUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, scene_ubo);
        ok = ok && createBuffer(lab2::kMaxLights * sizeof(lab2::GpuPointLight),
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, point_lights_buffer);
        ok = ok && createBuffer(lab2::kMaxLights * sizeof(lab2::GpuSpotLight),
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, spot_lights_buffer);
        for (auto &b : model_ubos)
            ok = ok && createBuffer(sizeof(lab2::ModelUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, b);
        if (!ok)
        {
            std::cerr << "Failed to create data buffers\n";
            return false;
        }

        const VkShaderStageFlags both = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        const VkDescriptorSetLayoutBinding scene_bindings[] = {
            {.binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = 1, .stageFlags = both},
            {.binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
            {.binding = 2, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
        };
        const VkDescriptorSetLayoutCreateInfo scene_layout_info = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .bindingCount = 3,
            .pBindings = scene_bindings,
        };
        if (vkCreateDescriptorSetLayout(device, &scene_layout_info, nullptr, &scene_set_layout) !=
            VK_SUCCESS)
        {
            std::cerr << "Failed to create scene descriptor set layout\n";
            return false;
        }

        const VkDescriptorSetLayoutBinding model_binding = {
            .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = 1, .stageFlags = both};
        const VkDescriptorSetLayoutCreateInfo model_layout_info = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .bindingCount = 1,
            .pBindings = &model_binding,
        };
        if (vkCreateDescriptorSetLayout(device, &model_layout_info, nullptr, &model_set_layout) !=
            VK_SUCCESS)
        {
            std::cerr << "Failed to create model descriptor set layout\n";
            return false;
        }

        const VkDescriptorPoolSize pool_sizes[] = {
            {.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = 1 + kModelCount},
            {.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 2},
        };
        const VkDescriptorPoolCreateInfo pool_info = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = 1 + kModelCount,
            .poolSizeCount = 2,
            .pPoolSizes = pool_sizes,
        };
        if (vkCreateDescriptorPool(device, &pool_info, nullptr, &descriptor_pool) != VK_SUCCESS)
        {
            std::cerr << "Failed to create descriptor pool\n";
            return false;
        }

        const VkDescriptorSetAllocateInfo scene_alloc = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = descriptor_pool,
            .descriptorSetCount = 1,
            .pSetLayouts = &scene_set_layout,
        };
        if (vkAllocateDescriptorSets(device, &scene_alloc, &scene_set) != VK_SUCCESS)
        {
            std::cerr << "Failed to allocate scene descriptor set\n";
            return false;
        }

        VkDescriptorSetLayout model_layouts[kModelCount];
        for (auto &l : model_layouts)
            l = model_set_layout;
        const VkDescriptorSetAllocateInfo model_alloc = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = descriptor_pool,
            .descriptorSetCount = kModelCount,
            .pSetLayouts = model_layouts,
        };
        if (vkAllocateDescriptorSets(device, &model_alloc, model_sets) != VK_SUCCESS)
        {
            std::cerr << "Failed to allocate model descriptor sets\n";
            return false;
        }

        const VkDescriptorBufferInfo scene_infos[] = {
            {scene_ubo.buffer, 0, sizeof(lab2::SceneUBO)},
            {point_lights_buffer.buffer, 0, VK_WHOLE_SIZE},
            {spot_lights_buffer.buffer, 0, VK_WHOLE_SIZE},
        };
        const VkWriteDescriptorSet scene_writes[] = {
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = scene_set, .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .pBufferInfo = &scene_infos[0]},
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = scene_set, .dstBinding = 1, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &scene_infos[1]},
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = scene_set, .dstBinding = 2, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &scene_infos[2]},
        };
        vkUpdateDescriptorSets(device, 3, scene_writes, 0, nullptr);

        for (uint32_t i = 0; i < kModelCount; ++i)
        {
            const VkDescriptorBufferInfo info = {model_ubos[i].buffer, 0, sizeof(lab2::ModelUBO)};
            const VkWriteDescriptorSet write = {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = model_sets[i], .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .pBufferInfo = &info};
            vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
        }

        const VkDescriptorSetLayout lit_set_layouts[] = {scene_set_layout, model_set_layout};
        const VkPipelineLayoutCreateInfo lit_layout_info = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .setLayoutCount = 2,
            .pSetLayouts = lit_set_layouts,
        };
        if (vkCreatePipelineLayout(device, &lit_layout_info, nullptr, &lit_layout) != VK_SUCCESS)
        {
            std::cerr << "Failed to create lit pipeline layout\n";
            return false;
        }

        const VkPushConstantRange push_range = {
            .stageFlags = VK_SHADER_STAGE_VERTEX_BIT, .offset = 0, .size = sizeof(lab2::UnlitPC)};
        const VkPipelineLayoutCreateInfo unlit_layout_info = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .pushConstantRangeCount = 1,
            .pPushConstantRanges = &push_range,
        };
        if (vkCreatePipelineLayout(device, &unlit_layout_info, nullptr, &unlit_layout) != VK_SUCCESS)
        {
            std::cerr << "Failed to create unlit pipeline layout\n";
            return false;
        }

        lit_pipeline = createPipeline(lit_layout, "shaders/lit.vert.spv", "shaders/lit.frag.spv",
                                      VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_CULL_MODE_BACK_BIT);
        unlit_triangles_pipeline =
            createPipeline(unlit_layout, "shaders/unlit.vert.spv", "shaders/unlit.frag.spv",
                           VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_CULL_MODE_NONE);
        unlit_lines_pipeline =
            createPipeline(unlit_layout, "shaders/unlit.vert.spv", "shaders/unlit.frag.spv",
                           VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_CULL_MODE_NONE);

        return lit_pipeline != VK_NULL_HANDLE && unlit_triangles_pipeline != VK_NULL_HANDLE &&
               unlit_lines_pipeline != VK_NULL_HANDLE;
    }

    void shutdown()
    {
        vkQueueWaitIdle(context.graphics_queue);
        VkDevice device = context.device;

        vkDestroyPipeline(device, lit_pipeline, nullptr);
        vkDestroyPipeline(device, unlit_triangles_pipeline, nullptr);
        vkDestroyPipeline(device, unlit_lines_pipeline, nullptr);
        vkDestroyPipelineLayout(device, lit_layout, nullptr);
        vkDestroyPipelineLayout(device, unlit_layout, nullptr);
        vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
        vkDestroyDescriptorSetLayout(device, scene_set_layout, nullptr);
        vkDestroyDescriptorSetLayout(device, model_set_layout, nullptr);

        for (auto &b : model_ubos)
            destroyBuffer(b);
        destroyBuffer(spot_lights_buffer);
        destroyBuffer(point_lights_buffer);
        destroyBuffer(scene_ubo);
        for (auto &m : meshes)
        {
            destroyBuffer(m.vertices);
            destroyBuffer(m.indices);
        }
    }

    void update(double time)
    {
        float dt = float(time - last_time);
        last_time = time;
        if (dt > 0.1f)
            dt = 0.1f;

        scene.update(dt);
        scene.drawUI();
    }

    void render(const graphics::internal::FrameData &fd)
    {
        if (fd.command_buffer == VK_NULL_HANDLE)
            return;

        const VkExtent2D extent = context.swapchain_extent;
        const float aspect = float(extent.width) / float(extent.height);

        const lab2::SceneUBO sceneData = scene.sceneUbo(aspect);
        upload(scene_ubo, &sceneData, sizeof(sceneData));

        std::vector<lab2::GpuPointLight> points;
        std::vector<lab2::GpuSpotLight> spots;
        scene.gpuPointLights(points);
        scene.gpuSpotLights(spots);
        if (!points.empty())
            upload(point_lights_buffer, points.data(), points.size() * sizeof(points[0]));
        if (!spots.empty())
            upload(spot_lights_buffer, spots.data(), spots.size() * sizeof(spots[0]));

        for (int i = 0; i < lab2::kObjects; ++i)
        {
            const lab2::ModelUBO m = scene.modelUbo(i);
            upload(model_ubos[i], &m, sizeof(m));
        }
        auto uploadLightModel = [&](int slot, const glm::vec3 &pos, const glm::vec3 &color)
        {
            lab2::ModelUBO m{};

            m.model = glm::scale(
                glm::translate(glm::mat4(1.f), pos),
                glm::vec3(0.12f));

            m.normalMat = glm::mat4(
                glm::transpose(glm::inverse(glm::mat3(m.model))));

            m.albedo = glm::vec4(color, 1.f);
            m.specular = glm::vec4(1.f, 1.f, 1.f, 32.f);

            upload(model_ubos[slot], &m, sizeof(m));
        };

        for (int i = 0; i < static_cast<int>(scene.pointLights.size()); ++i)
        {
            uploadLightModel(
                lab2::kObjects + i,
                scene.pointLights[i].worldPos,
                scene.pointLights[i].color);
        }

        for (int i = 0; i < static_cast<int>(scene.spotLights.size()); ++i)
        {
            uploadLightModel(
                lab2::kObjects + lab2::kMaxLights + i,
                scene.spotLights[i].pos,
                scene.spotLights[i].color);
        }
        VkCommandBuffer cmd = fd.command_buffer;

        const VkCommandBufferBeginInfo begin = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        vkBeginCommandBuffer(cmd, &begin);

        VkClearValue clear_values[2] = {};
        clear_values[0].color = {{0.02f, 0.02f, 0.03f, 1.0f}};
        clear_values[1].depthStencil = {1.0f, 0};

        const VkRenderPassBeginInfo render_pass_begin = {
            .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
            .renderPass = context.render_pass,
            .framebuffer = fd.framebuffer,
            .renderArea = {.offset = {0, 0}, .extent = extent},
            .clearValueCount = 2,
            .pClearValues = clear_values,
        };
        vkCmdBeginRenderPass(cmd, &render_pass_begin, VK_SUBPASS_CONTENTS_INLINE);

        const VkViewport viewport = {0.f, 0.f, float(extent.width), float(extent.height), 0.f, 1.f};
        const VkRect2D scissor = {{0, 0}, extent};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        const VkDeviceSize offset = 0;

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lit_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lit_layout, 0, 1, &scene_set,
                                0, nullptr);
        for (int i = 0; i < lab2::kObjects; ++i)
        {
            const GpuMesh &mesh = meshes[scene.obj[i].mesh == 1 ? MeshFloor : MeshOctahedron];
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lit_layout, 1, 1,
                                    &model_sets[i], 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &mesh.vertices.buffer, &offset);
            vkCmdBindIndexBuffer(cmd, mesh.indices.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, mesh.indexCount, 1, 0, 0, 0);
        }

        const glm::mat4 viewProj = scene.projection(aspect) * scene.view();

        auto drawUnlit = [&](const GpuMesh &mesh, const glm::mat4 &model, const glm::vec4 &color)
        {
            const lab2::UnlitPC pc = {viewProj * model, color};
            vkCmdPushConstants(cmd, unlit_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &mesh.vertices.buffer, &offset);
            vkCmdBindIndexBuffer(cmd, mesh.indices.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, mesh.indexCount, 1, 0, 0, 0);
        };

        auto bright = [](const glm::vec3 &c)
        {
            float m = std::max(std::max(c.r, c.g), std::max(c.b, 1e-3f));
            return glm::vec4(c / m, 1.f);
        };

        if (scene.showLights)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lit_pipeline);

            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    lit_layout, 0, 1, &scene_set, 0, nullptr);

            const GpuMesh &mesh = meshes[MeshCube];

            vkCmdBindVertexBuffers(cmd, 0, 1, &mesh.vertices.buffer, &offset);
            vkCmdBindIndexBuffer(cmd, mesh.indices.buffer, 0, VK_INDEX_TYPE_UINT32);

            for (int i = 0; i < static_cast<int>(scene.pointLights.size()); ++i)
            {
                int slot = lab2::kObjects + i;

                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                        lit_layout, 1, 1, &model_sets[slot], 0, nullptr);

                vkCmdDrawIndexed(cmd, mesh.indexCount, 1, 0, 0, 0);
            }

            for (int i = 0; i < static_cast<int>(scene.spotLights.size()); ++i)
            {
                int slot = lab2::kObjects + lab2::kMaxLights + i;

                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                        lit_layout, 1, 1, &model_sets[slot], 0, nullptr);

                vkCmdDrawIndexed(cmd, mesh.indexCount, 1, 0, 0, 0);
            }
        }

        if (scene.showCones)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, unlit_lines_pipeline);
            for (const auto &l : scene.spotLights)
            {
                drawUnlit(meshes[MeshCone], scene.coneModel(l, 3.f), glm::vec4(1.f));
            }
        }

        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);
    }

}