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

#include "renderer.h"
#include "rendergraph.h"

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
	    glfwCreateWindow(640, 480, "vkrenderer", NULL, NULL);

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

struct UniformBufferObject
{
	glm::mat4 model;
	glm::mat4 view;
	glm::mat4 proj;
};

void updateUniformBuffers(RenderGraph::Graph &graph, uint32_t idx)
{
	const auto &device = graph.renderer->ctx;
	UniformBufferObject ubo = {};

	// convert LH to RH system
	ubo.model = glm::mat4(1);
	// ubo.model[0].x *= -1;
	ubo.view = glm::inverse(cam.model);
	ubo.proj =
	    glm::perspective(glm::radians(45.f),
	                     device.swapchain.width / float(device.swapchain.height),
	                     0.1f,
	                     100.f);

	ubo.proj[1][1] *= -1.f;

	{
		auto device = *graph.renderer->ctx.dev;

		BufferMapper<UniformBufferObject> mapper(
		    device, graph.uniformBufferNodes[0].buffers[idx]);
		std::memcpy(mapper.data, &ubo, sizeof(ubo));
	}
}

void mainLoop(GLFWwindow *window, RenderGraph::Graph &graph)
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
		auto idx = graph.renderer->ctx.prepareDraw();
		updateUniformBuffers(graph, idx);
		graph.renderer->draw(idx);
		auto end = clock::now();
		delta    = std::chrono::nanoseconds(end - start).count() /
		        float(std::nano::den);
		start = end;
	}

}

void setupGBufferRenderPass(RenderGraph::Graph *graph, RenderGraph::RenderPassNode &node)
{
	auto width  = graph->renderer->ctx.swapchain.width;
	auto height = graph->renderer->ctx.swapchain.height;

	node.addOutput(graph->renderer,
	               "normal",
	               width,
	               height,
	               vk::Format::eR16G16B16A16Sfloat);
	node.addOutput(
	    graph->renderer, "albedo", width, height, vk::Format::eR8G8B8A8Snorm);
	node.addOutput(
	    graph->renderer, "specular", width, height, vk::Format::eR8G8B8A8Snorm);

	node.createOutputTextures(graph);

	auto shaderNodeIdx = graph->shaderNodes.size();
	graph->shaderNodes.emplace_back();
	graph->shaderNodes.back().vertexShader = "shaders/gbuffer.vert.spv";
	graph->shaderNodes.back().fragmentShader = "shaders/gbuffer.frag.spv";
	node.setShaderNode(graph, shaderNodeIdx);

	uint32_t uboNodeIdx = 0;
	node.addUniformInput(graph, uboNodeIdx);

	uint32_t assetNodeIdx = 0;
	auto &assetNode = graph->assetNodes[assetNodeIdx];
	assetNode.initGeometry(graph);
	assetNode.initTextures(graph);

	node.addAsset(graph, assetNodeIdx);
}

void setupOutputPass(RenderGraph::Graph *graph, RenderGraph::RenderPassNode &node)
{
	auto width  = graph->renderer->ctx.swapchain.width;
	auto height = graph->renderer->ctx.swapchain.height;

	node.addOutput(graph->renderer,
	               "output",
	               width,
	               height,
	               graph->renderer->ctx.getSwapchainFormat().format,
	               true);

	for (auto &view : graph->renderer->ctx.swapchain.views) {
		node.outputs[0].views.push_back(*view);
	}

	auto shaderNodeIdx = graph->shaderNodes.size();
	graph->shaderNodes.emplace_back();
	graph->shaderNodes.back().vertexShader = "shaders/deferred.vert.spv";
	graph->shaderNodes.back().fragmentShader = "shaders/deferred.frag.spv";
	node.setShaderNode(graph, shaderNodeIdx);

	uint32_t uboNodeIdx = 0;
	node.addUniformInput(graph, uboNodeIdx);

	// normal
	graph->renderer->passes[node.idx].clearSettings.color = glm::vec4(1, 1, 1, 1);

	uint32_t assetNodeIdx = 1;
	auto &imagePlaneAsset = graph->assetNodes[assetNodeIdx];
	imagePlaneAsset.objects.meshData.perVertex.positions = {
	    {-1, 1, 0},
	    {1, 1, 0},
	    {1, -1, 0},
	    {-1, -1, 0},
	};

	imagePlaneAsset.objects.meshData.perTriangle.indices = {0, 1, 2, 2, 3, 0};
	imagePlaneAsset.objects.meshData.perVertex.uvs       = {
        {0, 1}, {1, 1}, {1, 0}, {0, 0}};

	RenderGraph::AssetNode::uploadGeometry(
	    graph->renderer, imagePlaneAsset.mesh, imagePlaneAsset.objects);
	node.addAsset(graph, assetNodeIdx);
}

void setupRenderGraph(RenderGraph::Graph &graph, std::string scene)
{
	graph.assetNodes.push_back(RenderGraph::AssetNode::fromFile(graph.renderer, scene));
	graph.assetNodes.emplace_back();

	auto w = graph.renderer->ctx.swapchain.width;
	auto h = graph.renderer->ctx.swapchain.height;

	graph.uniformBufferNodes.emplace_back(graph.renderer, sizeof(UniformBufferObject));

	graph.renderPassNodes.emplace_back(graph.renderer, "gbuffer");
	graph.renderPassNodes.emplace_back(graph.renderer, "output");

	auto &gbufferNode = graph.renderPassNodes[0];
	auto &outputNode = graph.renderPassNodes[1];

	setupGBufferRenderPass(&graph, gbufferNode);
	setupOutputPass(&graph, outputNode);

	outputNode.connectTexture(graph.renderer, gbufferNode.outputs[0].views);
	outputNode.connectTexture(graph.renderer, gbufferNode.outputs[1].views);
	outputNode.connectTexture(graph.renderer, gbufferNode.outputs[2].views);

	graph.renderer->ctx.setupDescriptorPool();

	gbufferNode.initRenderPass(graph.renderer, true);
	outputNode.initRenderPass(graph.renderer, false);

	graph.fillCommandBuffers();
}

int main(int argc, char **argv)
{
	if (!glfwInit()) {
		throw std::runtime_error("ERROR: Could not initialize GLFW");
	}

	if (!glfwVulkanSupported()) {
		throw std::runtime_error("ERROR: GLFW does not support Vulkan");
	}

	cam.model = glm::inverse(glm::lookAt(glm::vec3(1, 2.0, -7), glm::vec3(0), glm::vec3(0, 1, 0)));

	if (argc < 2)
		throw std::runtime_error("please specify a scene");

	std::string scene = argv[1];

	{
		Renderer renderer;
		auto *window = createWindow(renderer.ctx);
		renderer.init();

		{

			RenderGraph::Graph graph(&renderer);
			setupRenderGraph(graph, scene);
			glfwSetMouseButtonCallback(window, mousePressCallback);
			glfwSetKeyCallback(window, keyboardCallback);
			mainLoop(window, graph);
		}
	}
	glfwTerminate();
	return 0;
}
