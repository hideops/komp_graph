#include "application.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
#include <imgui.h>
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lab1 {

struct Vertex {
    glm::vec3 pos;
    glm::vec3 color;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

inline Mesh make_octahedron() {
    Mesh m;
    const glm::vec3 p[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto& v : p) {
        m.vertices.push_back({v, v * 0.5f + 0.5f});
    }
    for (int sx : {1, -1})
        for (int sy : {1, -1})
            for (int sz : {1, -1}) {
                uint32_t X = sx > 0 ? 0 : 1;
                uint32_t Y = sy > 0 ? 2 : 3;
                uint32_t Z = sz > 0 ? 4 : 5;
                if (sx * sy * sz > 0) m.indices.insert(m.indices.end(), {Y, Z, X});
                else                  m.indices.insert(m.indices.end(), {Y, X, Z});
            }
    return m;
}

struct ObjectUBO {
    glm::mat4 mvp;
    glm::vec4 tint;
};

struct Object {
    const char* name;
    glm::vec3 position{0.f};
    glm::vec3 rotation{0.f};
    glm::vec3 scale{1.f};
    glm::vec4 tint{1.f, 1.f, 1.f, 1.f};
    bool  animate = true;
    float radius = 2.0f;
    float height = 0.8f;
    float freqY = 2.0f;  
    float phase = 0.0f;
    float spinSpeed = 60.f;  
    glm::vec3 spinAxis{0.3f, 1.f, 0.2f};
    glm::vec3 worldPos{0.f};
    glm::mat4 model{1.f};
};

struct Scene {
    Object obj[2];
    bool  perspective = true;
    float fovDeg = 60.f;
    float orthoSize = 4.f; 
    float nearZ = 0.1f, farZ = 100.f;
    float camDist = 8.f;
    bool  playing = true;
    float speed = 1.0f;
    float time = 0.f;

    Scene() {
        obj[0].name = "Octahedron A";
        obj[0].position = {0, 0, 0};
        obj[0].tint = {1, 1, 1, 1};

        obj[1].name = "Octahedron B (orbits A)";
        obj[1].position = {0, 0, 0};
        obj[1].scale = {0.4f, 0.4f, 0.4f};
        obj[1].radius = 1.8f;
        obj[1].height = 0.5f;
        obj[1].freqY = 3.f;
        obj[1].spinSpeed = 150.f;
        obj[1].tint = {1.f, 0.8f, 0.4f, 1.f};
    }

    static glm::vec3 trajectory(const Object& o, float t) {
        float a = t + o.phase;
        return {o.radius * std::cos(a), o.height * std::sin(o.freqY * a), o.radius * std::sin(a)};
    }

    static glm::mat4 compose(const glm::vec3& pos, const glm::vec3& rotDeg, const glm::vec3& scl) {
        glm::mat4 m = glm::translate(glm::mat4(1.f), pos);
        m = glm::rotate(m, glm::radians(rotDeg.z), {0, 0, 1});
        m = glm::rotate(m, glm::radians(rotDeg.y), {0, 1, 0});
        m = glm::rotate(m, glm::radians(rotDeg.x), {1, 0, 0});
        return glm::scale(m, scl);
    }

    void update(float dt) {
        if (playing) time += dt * speed;

        for (int i = 0; i < 2; ++i) {
            Object& o = obj[i];
            glm::vec3 pos = o.position;
            glm::mat4 spin(1.f);
            if (o.animate) {
                pos += trajectory(o, time);
                float ax = glm::length(o.spinAxis) > 1e-4f ? 1.f : 0.f;
                if (ax > 0.f)
                    spin = glm::rotate(glm::mat4(1.f), glm::radians(o.spinSpeed * time),
                                       glm::normalize(o.spinAxis));
            }
            if (i == 1) pos += obj[0].worldPos;
            o.worldPos = pos;
            o.model = compose(pos, o.rotation, o.scale) * spin;
        }
    }

    glm::mat4 view() const {
        return glm::lookAt(glm::vec3(0, 2.5f, camDist), glm::vec3(0), glm::vec3(0, 1, 0));
    }

    glm::mat4 projection(float aspect) const {
        glm::mat4 p;
        if (perspective) {
            p = glm::perspectiveRH_ZO(glm::radians(fovDeg), aspect, nearZ, farZ);
        } else {
            float h = orthoSize, w = h * aspect;
            p = glm::orthoRH_ZO(-w, w, -h, h, nearZ, farZ);
        }
        p[1][1] *= -1.f; 
        return p;
    }

    ObjectUBO ubo(int i, float aspect) const {
        return {projection(aspect) * view() * obj[i].model, obj[i].tint};
    }

    void drawUI() {
        ImGui::Begin("Lab 1: Octahedron");

        ImGui::SeparatorText("Projection");
        int mode = perspective ? 0 : 1;
        if (ImGui::RadioButton("Perspective", mode == 0)) perspective = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("Orthographic", mode == 1)) perspective = false;
        if (perspective) ImGui::SliderFloat("FOV", &fovDeg, 20.f, 120.f);
        else             ImGui::SliderFloat("Ortho size", &orthoSize, 1.f, 10.f);
        ImGui::SliderFloat("Near", &nearZ, 0.01f, 5.f);
        ImGui::SliderFloat("Far", &farZ, 10.f, 200.f);
        ImGui::SliderFloat("Camera distance", &camDist, 2.f, 30.f);

        ImGui::SeparatorText("Animation");
        if (ImGui::Button(playing ? "Pause" : "Play")) playing = !playing;
        ImGui::SameLine();
        if (ImGui::Button("Reset time")) time = 0.f;
        ImGui::SliderFloat("Speed", &speed, 0.f, 5.f);

        for (int i = 0; i < 2; ++i) {
            Object& o = obj[i];
            ImGui::PushID(i);
            if (ImGui::CollapsingHeader(o.name, ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::DragFloat3("Position", &o.position.x, 0.05f);
                ImGui::DragFloat3("Rotation (deg)", &o.rotation.x, 0.5f);
                ImGui::DragFloat3("Scale", &o.scale.x, 0.02f, 0.05f, 10.f);
                ImGui::ColorEdit4("Color", &o.tint.x);
                ImGui::Checkbox("Move along trajectory", &o.animate);
                ImGui::SliderFloat("Trajectory radius", &o.radius, 0.f, 6.f);
                ImGui::SliderFloat("Y amplitude", &o.height, 0.f, 3.f);
                ImGui::SliderFloat("Y frequency", &o.freqY, 0.f, 8.f);
                ImGui::SliderFloat("Phase", &o.phase, 0.f, 6.2832f);
                ImGui::SliderFloat("Spin speed (deg/s)", &o.spinSpeed, 0.f, 360.f);
                ImGui::DragFloat3("Spin axis", &o.spinAxis.x, 0.01f);
            }
            ImGui::PopID();
        }
        ImGui::End();
    }
};

}


namespace application {

namespace {

using graphics::internal::context;

constexpr uint32_t object_count = 2;

struct Buffer {
	VkBuffer buffer = VK_NULL_HANDLE;
	VmaAllocation allocation = nullptr;
	void* mapped = nullptr;
};

lab1::Scene scene;
double last_time = 0.0;

uint32_t index_count = 0;
Buffer vertex_buffer;
Buffer index_buffer;
Buffer uniform_buffers[object_count]; 

VkDescriptorSetLayout descriptor_set_layout;
VkDescriptorPool descriptor_pool;
VkDescriptorSet descriptor_sets[object_count];

VkPipelineLayout pipeline_layout;
VkPipeline pipeline;

bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, Buffer& out) {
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
	                    &out.buffer, &out.allocation, &info) != VK_SUCCESS) {
		return false;
	}
	out.mapped = info.pMappedData;
	return true;
}

void upload(Buffer& b, const void* data, size_t size) {
	std::memcpy(b.mapped, data, size);
	vmaFlushAllocation(context.allocator, b.allocation, 0, VK_WHOLE_SIZE);
}

void destroyBuffer(Buffer& b) {
	if (b.buffer != VK_NULL_HANDLE) {
		vmaDestroyBuffer(context.allocator, b.buffer, b.allocation);
	}
	b = {};
}

VkShaderModule loadShader(const char* path) {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		std::cerr << "Failed to open shader " << path
		          << " (working directory must be the project root)\n";
		return VK_NULL_HANDLE;
	}
	std::vector<char> code(size_t(file.tellg()));
	file.seekg(0);
	file.read(code.data(), std::streamsize(code.size()));

	const VkShaderModuleCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
		.codeSize = code.size(),
		.pCode = reinterpret_cast<const uint32_t*>(code.data()),
	};

	VkShaderModule module = VK_NULL_HANDLE;
	if (vkCreateShaderModule(context.device, &info, nullptr, &module) != VK_SUCCESS) {
		std::cerr << "Failed to create shader module " << path << '\n';
	}
	return module;
}

}

bool initialize() {
	VkDevice device = context.device;

	const lab1::Mesh mesh = lab1::make_octahedron();
	index_count = uint32_t(mesh.indices.size());

	const size_t vb_size = mesh.vertices.size() * sizeof(lab1::Vertex);
	const size_t ib_size = mesh.indices.size() * sizeof(uint32_t);

	if (!createBuffer(vb_size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertex_buffer) ||
	    !createBuffer(ib_size, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, index_buffer)) {
		std::cerr << "Failed to create mesh buffers\n";
		return false;
	}
	upload(vertex_buffer, mesh.vertices.data(), vb_size);
	upload(index_buffer, mesh.indices.data(), ib_size);

	for (auto& ub : uniform_buffers) {
		if (!createBuffer(sizeof(lab1::ObjectUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ub)) {
			std::cerr << "Failed to create uniform buffer\n";
			return false;
		}
	}

	const VkDescriptorSetLayoutBinding binding = {
		.binding = 0,
		.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
		.descriptorCount = 1,
		.stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
	};

	const VkDescriptorSetLayoutCreateInfo layout_info = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = 1,
		.pBindings = &binding,
	};

	if (vkCreateDescriptorSetLayout(device, &layout_info, nullptr,
	                                &descriptor_set_layout) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor set layout\n";
		return false;
	}

	const VkDescriptorPoolSize pool_size = {
		.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
		.descriptorCount = object_count,
	};

	const VkDescriptorPoolCreateInfo pool_info = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = object_count,
		.poolSizeCount = 1,
		.pPoolSizes = &pool_size,
	};

	if (vkCreateDescriptorPool(device, &pool_info, nullptr, &descriptor_pool) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor pool\n";
		return false;
	}

	VkDescriptorSetLayout layouts[object_count];
	for (auto& l : layouts) l = descriptor_set_layout;

	const VkDescriptorSetAllocateInfo alloc_info = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = descriptor_pool,
		.descriptorSetCount = object_count,
		.pSetLayouts = layouts,
	};

	if (vkAllocateDescriptorSets(device, &alloc_info, descriptor_sets) != VK_SUCCESS) {
		std::cerr << "Failed to allocate descriptor sets\n";
		return false;
	}

	for (uint32_t i = 0; i < object_count; ++i) {
		const VkDescriptorBufferInfo buffer_info = {
			.buffer = uniform_buffers[i].buffer,
			.offset = 0,
			.range = sizeof(lab1::ObjectUBO),
		};

		const VkWriteDescriptorSet write = {
			.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			.dstSet = descriptor_sets[i],
			.dstBinding = 0,
			.dstArrayElement = 0,
			.descriptorCount = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.pBufferInfo = &buffer_info,
		};
		vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
	}

	const VkPipelineLayoutCreateInfo pipeline_layout_info = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = 1,
		.pSetLayouts = &descriptor_set_layout,
	};

	if (vkCreatePipelineLayout(device, &pipeline_layout_info, nullptr,
	                           &pipeline_layout) != VK_SUCCESS) {
		std::cerr << "Failed to create pipeline layout\n";
		return false;
	}

	VkShaderModule vert = loadShader("shaders/lab1.vert.spv");
	VkShaderModule frag = loadShader("shaders/lab1.frag.spv");
	if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE) {
		return false;
	}

	const VkPipelineShaderStageCreateInfo stages[] = {
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vert,
			.pName = "main",
		},
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = frag,
			.pName = "main",
		},
	};

	const VkVertexInputBindingDescription vertex_binding = {
		.binding = 0,
		.stride = sizeof(lab1::Vertex),
		.inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
	};

	const VkVertexInputAttributeDescription vertex_attributes[] = {
		{ .location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
		  .offset = offsetof(lab1::Vertex, pos) },
		{ .location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
		  .offset = offsetof(lab1::Vertex, color) },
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
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
	};

	const VkPipelineViewportStateCreateInfo viewport_state = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.scissorCount = 1,
	};

	const VkPipelineRasterizationStateCreateInfo rasterization = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_BACK_BIT,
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

	const VkDynamicState dynamic_states[] = {
		VK_DYNAMIC_STATE_VIEWPORT,
		VK_DYNAMIC_STATE_SCISSOR,
	};

	const VkPipelineDynamicStateCreateInfo dynamic = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = 2,
		.pDynamicStates = dynamic_states,
	};

	const VkGraphicsPipelineCreateInfo pipeline_info = {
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
		.layout = pipeline_layout,
		.renderPass = context.render_pass,
		.subpass = 0,
	};

	const VkResult result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1,
	                                                  &pipeline_info, nullptr, &pipeline);

	vkDestroyShaderModule(device, vert, nullptr);
	vkDestroyShaderModule(device, frag, nullptr);

	if (result != VK_SUCCESS) {
		std::cerr << "Failed to create graphics pipeline\n";
		return false;
	}

	return true;
}

void shutdown() {
	vkQueueWaitIdle(context.graphics_queue);

	VkDevice device = context.device;

	vkDestroyPipeline(device, pipeline, nullptr);
	vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
	vkDestroyDescriptorPool(device, descriptor_pool, nullptr); 
	vkDestroyDescriptorSetLayout(device, descriptor_set_layout, nullptr);

	for (auto& ub : uniform_buffers) destroyBuffer(ub);
	destroyBuffer(index_buffer);
	destroyBuffer(vertex_buffer);
}

void update(double time) {
	float dt = float(time - last_time);
	last_time = time;
	if (dt > 0.1f) dt = 0.1f;

	scene.update(dt);
	scene.drawUI();
}

void render(const graphics::internal::FrameData& fd) {
	if (fd.command_buffer == VK_NULL_HANDLE) {
		return;
	}

	const VkExtent2D extent = context.swapchain_extent;
	const float aspect = float(extent.width) / float(extent.height);

	for (uint32_t i = 0; i < object_count; ++i) {
		const lab1::ObjectUBO ubo = scene.ubo(int(i), aspect);
		upload(uniform_buffers[i], &ubo, sizeof(ubo));
	}

	VkCommandBuffer cmd = fd.command_buffer;

	const VkCommandBufferBeginInfo begin = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
	};
	vkBeginCommandBuffer(cmd, &begin);

	VkClearValue clear_values[2] = {};
	clear_values[0].color = {{0.08f, 0.09f, 0.11f, 1.0f}};
	clear_values[1].depthStencil = {1.0f, 0};

	const VkRenderPassBeginInfo render_pass_begin = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
		.renderPass = context.render_pass,
		.framebuffer = fd.framebuffer,
		.renderArea = { .offset = {0, 0}, .extent = extent },
		.clearValueCount = 2,
		.pClearValues = clear_values,
	};
	vkCmdBeginRenderPass(cmd, &render_pass_begin, VK_SUBPASS_CONTENTS_INLINE);

	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

	const VkViewport viewport = {
		0.0f, 0.0f, float(extent.width), float(extent.height), 0.0f, 1.0f
	};
	const VkRect2D scissor = { {0, 0}, extent };
	vkCmdSetViewport(cmd, 0, 1, &viewport);
	vkCmdSetScissor(cmd, 0, 1, &scissor);

	const VkDeviceSize offset = 0;
	vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer.buffer, &offset);
	vkCmdBindIndexBuffer(cmd, index_buffer.buffer, 0, VK_INDEX_TYPE_UINT32);

	for (uint32_t i = 0; i < object_count; ++i) {
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout,
		                        0, 1, &descriptor_sets[i], 0, nullptr);
		vkCmdDrawIndexed(cmd, index_count, 1, 0, 0, 0);
	}

	vkCmdEndRenderPass(cmd);
	vkEndCommandBuffer(cmd);
}

}
