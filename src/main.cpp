#ifndef PI
#define PI 3.14159265358979323846f
#endif

#include <vector>

#include <thread>
#include <chrono>

#include <vulkan/vulkan.hpp>
#include <GLFW/glfw3.h>

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include <tinyformat/tinyformat.h>

#include "debug_helper.h"

#include "scene.h"
#include "assimploader.h"
#include "vkmesh.h"
#include "buffer.h"
#include "renderer.h"


std::vector<vk::LayerProperties> getLayers()
{
	std::vector<vk::LayerProperties> layers =
	    vk::enumerateInstanceLayerProperties();

	return layers;
}

GLFWwindow* createWindow(Device &ctx)
{
	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	GLFWwindow *window =
	    glfwCreateWindow(640, 480, "Vulkan Hello World", NULL, NULL);

	if (!window) {
		throw std::runtime_error("ERROR: Could not create GLFW Window");
	}

	VkResult err = glfwCreateWindowSurface(
	    *ctx.instance,
	    window,
	    nullptr,
	    reinterpret_cast<VkSurfaceKHR *>(&(ctx.surface)));

	if (err) {
		throw std::runtime_error("ERROR: Could not create Vulkan Surface on GLFW Window");
		return nullptr;
	}

	return window;
}

struct Camera
{
	glm::mat4 model;
	glm::vec3 vel{0};
} cam;

struct UniformBufferObject
{
	glm::mat4 model;
	glm::mat4 view;
	glm::mat4 proj;
};

struct MouseState {
	bool pressed{false};
	bool captured{false};
	glm::vec2 pos;
} mouseState;

struct KeyState {
	bool pressed[GLFW_KEY_LAST];
} keyState;

struct InputState {
	MouseState mouse;
	KeyState keyboard;
} state;

void mouseClicked(GLFWwindow *window)
{
	state.mouse.pressed = false;
	state.mouse.captured = true;
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
}

void mousePressCallback(GLFWwindow *window, int button, int action, int mods)
{
	if (action == GLFW_PRESS) {
		state.mouse.pressed = true;
	}

	if (action == GLFW_RELEASE) {
		mouseClicked(window);
	}
}

void keyboardCallback(
    GLFWwindow *window, int key, int scancode, int action, int mods)
{
	if (action == GLFW_PRESS) {
		state.keyboard.pressed[key] = true;
	}

	if (action == GLFW_RELEASE) {
		state.keyboard.pressed[key] = false;

		if (key == GLFW_KEY_ESCAPE) {
			state.mouse.captured = false;
			glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
		}
	}
}

glm::mat3 yawCamera(float value)
{
	auto axis = glm::vec3(0, 1, 0);

	glm::mat3 rotation =
	    glm::mat3(glm::rotate(glm::mat4(1), value * PI * -2.f, axis));

	return rotation;
}

glm::mat3 pitchCamera(float value)
{
	auto axis = cam.model[0].xyz();

	glm::mat3 rotation =
	    glm::mat3(glm::rotate(glm::mat4(1), value * PI * -1.f, axis));

	return rotation;
}

void updateCamera(GLFWwindow *window, float delta, float sensitivity = 0.2f)
{
	glm::dvec2 pos;
	glfwGetCursorPos(window, &pos.x, &pos.y);
	glm::vec2 newpos(pos);

	glm::mat3 rotation(cam.model);
	glm::vec4 translation = cam.model[3];

	if (state.mouse.captured) {
		glm::ivec2 size;
		glfwGetWindowSize(window, &size.x, &size.y);
		glm::vec2 dist = newpos - state.mouse.pos;
		dist /= glm::vec2(size);
		dist *= sensitivity;

		auto yaw   = yawCamera(dist.x);
		auto pitch = pitchCamera(dist.y);
		cam.model  = yaw * pitch * rotation;
	}

	glm::vec3 x = rotation[0];
	glm::vec3 y = rotation[1];
	glm::vec3 z = rotation[2];
	float     speed{100.f};
	x *= speed * delta;
	y *= speed * delta;
	z *= speed * delta;

	bool key_pressed = false;
	if (state.keyboard.pressed[GLFW_KEY_W]) {
		cam.vel -= z;
		key_pressed = true;
	}
	if (state.keyboard.pressed[GLFW_KEY_S]) {
		cam.vel += z;
		key_pressed = true;
	}
	if (state.keyboard.pressed[GLFW_KEY_A]) {
		cam.vel -= x;
		key_pressed = true;
	}
	if (state.keyboard.pressed[GLFW_KEY_D]) {
		cam.vel += x;
		key_pressed = true;
	}
	if (state.keyboard.pressed[GLFW_KEY_Q]) {
		cam.vel -= y;
		key_pressed = true;
	}
	if (state.keyboard.pressed[GLFW_KEY_E]) {
		cam.vel += y;
		key_pressed = true;
	}

	if (glm::length(cam.vel) > 10.f) cam.vel = glm::normalize(cam.vel) * 10.f;

	translation += glm::vec4(cam.vel * delta, 0);
	if (!key_pressed) cam.vel *= 0.95f;

	if (glm::length(cam.vel) < 0.000001f) cam.vel = glm::vec3(0);
	cam.model[3] = translation;

	state.mouse.pos = newpos;
}

void initKeyState()
{
	for (int i = 0; i < GLFW_KEY_LAST; ++i) {
		state.keyboard.pressed[i] = false;
	}
}

void updateUniformBuffers(Renderer &renderer, uint32_t idx)
{
	const auto &device = renderer.ctx;
	UniformBufferObject ubo = {};

	// convert LH to RH system
	ubo.model = glm::mat4(1);
	ubo.model[0].x *= -1;
	ubo.view = glm::inverse(cam.model);
	ubo.proj =
	    glm::perspective(glm::radians(45.f),
	                     device.swapchain.width / float(device.swapchain.height),
	                     0.1f,
	                     100.f);

	ubo.proj[1][1] *= -1.f;

	{
		auto device = *renderer.ctx.dev;

		BufferMapper<UniformBufferObject> mapper(
		    device, renderer.passes[0].uniformBuffers[idx]);
		std::memcpy(mapper.data, &ubo, sizeof(ubo));
	}
}

void mainLoop(GLFWwindow *window, Renderer &renderer)
{
	using namespace std::chrono_literals;
	using clock = std::chrono::high_resolution_clock;
	float delta{0};
	cam.vel = glm::vec3(0);
	auto start = clock::now();
	initKeyState();
	while (!glfwWindowShouldClose(window)) {
		/* Poll for and process events */
		glfwPollEvents();
		updateCamera(window, delta);
		auto idx = renderer.ctx.prepareDraw();
		updateUniformBuffers(renderer, idx);
		renderer.draw(idx);
		auto end = clock::now();
		delta    = std::chrono::nanoseconds(end - start).count() /
		        float(std::nano::den);
		start = end;
		// std::this_thread::sleep_for(2ms);
	}

}

void initGeometry(Renderer &renderer, VkMesh &mesh, std::string scene)
{
	auto device =  *renderer.ctx.dev;
	auto allocator = renderer.ctx.allocator;

	auto obj = assimploader::load(scene);

	mesh.posBuffer    = VertexBuffer(renderer.ctx.allocator, obj.vertices.size() * sizeof(glm::vec3));
	mesh.normalBuffer = VertexBuffer(renderer.ctx.allocator, obj.normals.size() * sizeof(glm::vec3));
	mesh.indexBuffer  = IndexBuffer(renderer.ctx.allocator, obj.indices.size() * sizeof(uint32_t));

	StagingBuffer stagingPositionBuffer(
	    allocator, obj.vertices.size() * sizeof(glm::vec3));
	StagingBuffer stagingNormalBuffer(allocator,
	                                  obj.normals.size() * sizeof(glm::vec3));
	StagingBuffer  stagingIndexBuffer(allocator, obj.indices.size() * sizeof(uint32_t));

	{
		BufferMapper<glm::vec3> posMapper(device,
		                                  stagingPositionBuffer);
		BufferMapper<glm::vec3> normalMapper(device,
		                                     stagingNormalBuffer);
		BufferMapper<uint32_t>  indexMapper(device, stagingIndexBuffer);
		std::memcpy(
		    posMapper.data, obj.vertices.data(), (size_t)mesh.posBuffer.info.size);
		std::memcpy(normalMapper.data,
		            obj.normals.data(),
		            (size_t)mesh.normalBuffer.info.size);
		std::memcpy(indexMapper.data,
		            obj.indices.data(),
		            (size_t)mesh.indexBuffer.info.size);
	}

	renderer.ctx.copyBuffer(
	    stagingPositionBuffer.buffer, mesh.posBuffer.buffer, mesh.posBuffer.info.size);
	renderer.ctx.copyBuffer(stagingNormalBuffer.buffer,
	               mesh.normalBuffer.buffer,
	               mesh.normalBuffer.info.size);
	renderer.ctx.copyBuffer(
	    stagingIndexBuffer.buffer, mesh.indexBuffer.buffer, mesh.indexBuffer.info.size);

	renderer.passes[0].pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
	renderer.passes[0].pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
}

void fillCommandBuffers(Renderer &renderer, VkMesh &mesh)
{
	renderer.passes[0].setupCommandBuffers(renderer.ctx);
	for (int i = 0; i < renderer.passes[0].framebuffers.size(); ++i){
		auto cmd = renderer.passes[0].beginRecordCommandBuffer(i);
		cmd.bindVertexBuffers(0,
		                      {mesh.posBuffer.buffer, mesh.normalBuffer.buffer},
		                      renderer.passes[0].pipeline.vertexAttributes.offsets);
		cmd.bindIndexBuffer(mesh.indexBuffer.buffer, 0, vk::IndexType::eUint32);
		cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
		                       *renderer.passes[0].pipeline.pipelineLayout,
		                       0,
		                       renderer.passes[0].descriptorSets[i],
		                       {});

		cmd.drawIndexed(mesh.indexBuffer.size / sizeof(uint32_t), 1, 0, 0, 0);

		renderer.passes[0].endRecordCommandBuffer(cmd);
	}
}

std::vector<vk::ImageView> setupGBufferRenderPass(Renderer &renderer, VkMesh &mesh, std::string scene)
{
	static std::vector<Image> position;
	static std::vector<Image> normal;
	std::vector<vk::ImageView> gbufferViews;

	auto width  = renderer.ctx.swapchain.width;
	auto height = renderer.ctx.swapchain.height;

	vk::Format posNormalFormat = vk::Format::eR32G32B32Sfloat;
	if (normal.empty()) {
		for (int i = 0; i < renderer.ctx.swapchain.images.size(); ++i) {
			position.emplace_back(renderer.ctx.allocator,
			                      *renderer.ctx.dev,
			                      width,
			                      height,
			                      posNormalFormat,
			                      vk::ImageUsageFlagBits::eColorAttachment |
			                          vk::ImageUsageFlagBits::eSampled,
			                      vk::ImageAspectFlagBits::eColor);

			normal.emplace_back(renderer.ctx.allocator,
			                    *renderer.ctx.dev,
			                    width,
			                    height,
			                    posNormalFormat,
			                    vk::ImageUsageFlagBits::eColorAttachment
								| vk::ImageUsageFlagBits::eSampled,
			                    vk::ImageAspectFlagBits::eColor);

			gbufferViews.push_back(position.back().view);
			gbufferViews.push_back(normal.back().view);
		}
	}

	initGeometry(renderer, mesh, scene);
	renderer.passes[0].addOutput(posNormalFormat);

	renderer.passes[0].addShaderBinding(renderer.ctx,
	                                    ShaderBindingType::UNIFORMBUFFER,
	                                    sizeof(UniformBufferObject));
	return gbufferViews;
}

void setupOutputPass(Renderer &renderer, VkMesh &mesh)
{
	renderer.passes[1].addOutput(renderer.ctx.getSwapchainFormat().format);

	auto width  = renderer.ctx.swapchain.width;
	auto height = renderer.ctx.swapchain.height;

	renderer.passes[1].addShaderBinding(renderer.ctx,
	                                    ShaderBindingType::COMBINED_IMAGE_SAMPLER,
	                                    0);
}

void setupRenderer(Renderer &renderer, VkMesh &mesh, std::string scene)
{
	renderer.passes.emplace_back(&renderer.ctx, "gbuffer");
	renderer.passes.emplace_back(&renderer.ctx, "output");

	renderer.init();
	auto w = renderer.ctx.swapchain.width;
	auto h = renderer.ctx.swapchain.height;

	std::vector<vk::ImageView> swapchainImageViews;
	for (auto &view : renderer.ctx.swapchain.views) {
		dbout("create image view of swapchain image");
		swapchainImageViews.push_back(*view);
	}

	auto gbufferViews = setupGBufferRenderPass(renderer, mesh, scene);
	setupOutputPass(renderer, mesh);
	for (auto &view : gbufferViews) {
		renderer.passes[1].addInput(view);
	}

	renderer.ctx.setupDescriptorPool();
	renderer.passes[0].init(renderer.ctx, w, h, gbufferViews, true);
	renderer.passes[1].init(renderer.ctx, w, h, swapchainImageViews, false);
	fillCommandBuffers(renderer, mesh);
}

void resizeRenderer(GLFWwindow* window, int width, int height)
{
}

int main(int argc, char **argv)
{
	if (!glfwInit()) {
		throw std::runtime_error("ERROR: Could not initialize GLFW");
	}

	if (!glfwVulkanSupported()) {
		throw std::runtime_error("ERROR: GLFW does not support Vulkan");
	}

	cam.model = glm::inverse(
	    glm::lookAt(glm::vec3(1, 2.0, -7), glm::vec3(0), glm::vec3(0, 1, 0)));

	if (argc < 2)
		throw std::runtime_error("please specify a scene");

	std::string scene = argv[1];

	{
		Renderer renderer;
		VkMesh mesh;

		auto *window = createWindow(renderer.ctx);
		glfwSetMouseButtonCallback(window, mousePressCallback);
		glfwSetKeyCallback(window, keyboardCallback);
		glfwSetFramebufferSizeCallback(window, resizeRenderer);
		setupRenderer(renderer, mesh, scene);
		mainLoop(window, renderer);
	}
	glfwTerminate();
	return 0;
}
