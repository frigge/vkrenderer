#pragma once

#include "renderpass.h"
#include "assimploader.h"
#include "context.h"

struct UniformBufferObject
{
	glm::mat4 model;
	glm::mat4 view;
	glm::mat4 proj;
};

struct Camera
{
	glm::mat4 model;
	glm::vec3 vel{0};
};

struct Renderer
{
	void init();
	void resize();
	void reset();

	void loadScene(std::string scene);
	void initGeometry();
	void initUniformBuffers();
	void updateUniformBuffers(uint32_t idx);
	void allocateCommandBuffers();
	void setupCommandBuffers();
	void populateDrawCommandBuffer(vk::CommandBuffer cmd, uint32_t i);
	void draw();
	void createRenderPass();

	Device ctx;

	VertexBuffer                         posBuffer;
	VertexBuffer                         normalBuffer;
	VertexBuffer                         coordBuffer;
	IndexBuffer                          indexBuffer;
	std::vector<UniformBuffer>           uniformBuffers;
	std::vector<vk::UniqueCommandBuffer> commandBuffers;
	std::vector<RenderPass>              passes;
	RenderPass                           outputPass;

	ImportedScene obj;
	Camera *      camera;
};
