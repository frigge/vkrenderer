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

#include "texture.h"

#include "debug_helper.h"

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

struct UniformBufferObject
{
	glm::mat4 model;
	glm::mat4 view;
	glm::mat4 proj;
};

#define MAX_TEXTURES 256
struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
	uint32_t roughness[MAX_TEXTURES];
	uint32_t metalness[MAX_TEXTURES];
} textureIndices;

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
	// ubo.model[0].x *= -1;
	ubo.view = glm::inverse(cam.model);
	ubo.proj =
	    glm::perspective(glm::radians(45.f),
	                     device.swapchain.width / float(device.swapchain.height),
	                     0.1f,
	                     100.f);

	ubo.proj[1][1] *= -1.f;

	{
		auto device = *renderer.ctx.dev;

		BufferMapper<UniformBufferObject> mapper(device, renderer.passes[0].uniformBuffers[idx]);
		std::memcpy(mapper.data, &ubo, sizeof(ubo));
	}

	{
		auto device = *renderer.ctx.dev;

		BufferMapper<UniformBufferObject> mapper(
		    device, renderer.passes[1].uniformBuffers[idx]);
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
	}

}

template<typename T, typename Buffer>
void uploadData(Renderer &renderer, std::vector<T> &data, Buffer &buffer)
{
	auto device =  *renderer.ctx.dev;
	auto allocator = renderer.ctx.allocator;

	size_t sizeInBytes = data.size() * sizeof(T);
	StagingBuffer stagingBuffer(allocator, sizeInBytes);

	{
		BufferMapper<T> mapper(device, stagingBuffer);
		std::memcpy(mapper.data, data.data(), buffer.info.size);
	}

	renderer.ctx.copyBuffer(
	    stagingBuffer.buffer, buffer.buffer, buffer.info.size);
}

void uploadTexture(Renderer &renderer, Texture &tx, Image &img)
{
	auto device =  *renderer.ctx.dev;
	auto allocator = renderer.ctx.allocator;

	StagingBuffer stagingBuffer(allocator, tx.size());

	{
		BufferMapper<uint8_t> mapper(device, stagingBuffer);
		std::memcpy(mapper.data, tx.data(), stagingBuffer.info.size);
	}

	renderer.ctx.setColorImageLayoutTransition(
	    img.image,
		tx.levels(),
	    vk::ImageLayout::eUndefined,
	    vk::ImageLayout::eTransferDstOptimal);

	std::vector<vk::BufferImageCopy> copyRegions;
	vk::DeviceSize                   offset{0};
	for (int i = 0; i < tx.levels(); ++i) {
		copyRegions.push_back(renderer.ctx.copyImageRegion(
		    tx.width(i), tx.height(i), offset));
		offset += tx.size(i);
	}

	renderer.ctx.copyBufferToImage(
	    stagingBuffer.buffer, img.image, copyRegions);

	renderer.ctx.setColorImageLayoutTransition(
	    img.image,
		tx.levels(),
	    vk::ImageLayout::eTransferDstOptimal,
	    vk::ImageLayout::eShaderReadOnlyOptimal);
}

struct TextureStorage
{
	std::vector<Image> albedo;
} textures;

vk::ImageView loadTexture(Renderer &          renderer,
                          const TextureMap &  txnames,
                          std::vector<Image> &texture_storage)
{
	Texture albedotx(txnames.albedo);
	vk::Format format = (vk::Format)albedotx.format();

	texture_storage.emplace_back(
	    renderer.ctx.allocator,
	    *renderer.ctx.dev,
	    albedotx.width(),
	    albedotx.height(),
		albedotx.levels(),
	    format,
	    vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
	    vk::ImageAspectFlagBits::eColor);

	uploadTexture(renderer, albedotx, texture_storage.back());

	return texture_storage.back().view;
}

void initTextures(Renderer &renderer, ImportedScene &objects)
{
	std::vector<InputImage> views;
	for (const auto &tx : objects.textures)
	{
		auto v = loadTexture(renderer, tx, textures.albedo);
		for (int i = 0; i < renderer.ctx.swapchain.images.size(); ++i) {
			views.push_back({"albedo", v});
		}
	}
	auto lastView = views.back().view;

	//fill up views so that we have the expected amount of descriptors
	for (int i = 0; i < (MAX_TEXTURES - objects.textures.size()); ++i) {
		for (int i = 0; i < renderer.ctx.swapchain.images.size(); ++i) {
			views.push_back({"albedo", lastView});
		}
	}

	renderer.passes[0].addTextureBinding(renderer.ctx, views);
}

void uploadGeometry(Renderer &renderer, VkMesh &mesh, ImportedScene objects)
{
	mesh.posBuffer = VertexBuffer(renderer.ctx.allocator,
	                              objects.meshData.vertices.size() * sizeof(glm::vec3));
	uploadData(renderer, objects.meshData.vertices, mesh.posBuffer);

	mesh.indexBuffer = IndexBuffer(renderer.ctx.allocator,
	                               objects.meshData.indices.size() * sizeof(uint32_t));
	uploadData(renderer, objects.meshData.indices, mesh.indexBuffer);

	if (!objects.meshData.normals.empty()) {
		mesh.normalBuffer = VertexBuffer(
		    renderer.ctx.allocator, objects.meshData.normals.size() * sizeof(glm::vec3));
		uploadData(renderer, objects.meshData.normals, mesh.normalBuffer);
	}
	if (!objects.meshData.uvs.empty()) {
		mesh.coordBuffer = VertexBuffer(renderer.ctx.allocator,
		                                objects.meshData.uvs.size() * sizeof(glm::vec2));
		uploadData(renderer, objects.meshData.uvs, mesh.coordBuffer);
	}
}

struct RenderData
{
	GPUBuffer<HostVisible> indirectBuffer;

	UniformBuffer txIndicesBuffer;
} renderData;

void initGeometry(Renderer &renderer, VkMesh &mesh, std::string scene)
{
	auto objects = geometryloader::load(scene);
	std::vector<VkDrawIndexedIndirectCommand> hostIndirectBuffer(objects.meshData.objects.size());

	std::memset(textureIndices.albedo, ~0, MAX_TEXTURES * sizeof(uint32_t));
	std::memset(textureIndices.specular, ~0, MAX_TEXTURES * sizeof(uint32_t));
	std::memset(textureIndices.roughness, ~0, MAX_TEXTURES * sizeof(uint32_t));
	std::memset(textureIndices.metalness, ~0, MAX_TEXTURES * sizeof(uint32_t));

	for (int i = 0; i < objects.meshData.objects.size(); ++i) {
		uint32_t currentOffset = objects.meshData.objects[i];
		uint32_t nextOffset    = i < (objects.meshData.objects.size() - 1)
		                          ? objects.meshData.objects[i + 1]
		                          : objects.meshData.vertices.size();

		uint32_t drawCnt = nextOffset - currentOffset;
		dbout(dbarg(drawCnt));

		//TODO correct indexbuffer
		hostIndirectBuffer[i] = VkDrawIndexedIndirectCommand{
		    drawCnt, 1, currentOffset, 0, 0};

		//associate materials / textures
		auto matIdx = objects.meshData.materials[currentOffset];
		textureIndices.albedo[i] = matIdx;
	}

	size_t indirectBufferSize =
	    objects.meshData.objects.size() * sizeof(VkDrawIndexedIndirectCommand);
	renderData.indirectBuffer =
	    GPUBuffer<HostVisible>(renderer.ctx.allocator,
	                           indirectBufferSize,
	                           vk::BufferUsageFlagBits::eIndirectBuffer);

	{
		auto device = *renderer.ctx.dev;

		BufferMapper<VkDrawIndexedIndirectCommand> mapper(
		    device, renderData.indirectBuffer);
		std::memcpy(mapper.data, hostIndirectBuffer.data(), indirectBufferSize);
	}

	uploadGeometry(renderer, mesh, objects);
	initTextures(renderer, objects);
	renderer.passes[0].pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
	renderer.passes[0].pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
	renderer.passes[0].pipeline.addVertexAttribute(sizeof(glm::vec2),
	                                       vk::Format::eR32G32Sfloat);
}

void initImagePlane(Renderer &renderer, VkMesh &mesh)
{
	ImportedScene scene;
	scene.meshData.vertices = {
	    {-1, 1, 0},
	    {1, 1, 0},
	    {1, -1, 0},
	    {-1, -1, 0},
	};

	scene.meshData.indices = {0, 1, 2, 2, 3, 0};
	scene.meshData.uvs = { {0, 1}, {1, 1}, {1, 0}, {0, 0} };

	uploadGeometry(renderer, mesh, scene);
	renderer.passes[1].pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
	renderer.passes[1].pipeline.addVertexAttribute(sizeof(glm::vec2),
	                                       vk::Format::eR32G32Sfloat);
}

void fillCommandBuffers(Renderer &renderer, VkMesh &mesh, VkMesh &imagePlane)
{
	renderer.setupCommandBuffers();
	for (int i = 0; i < renderer.ctx.swapchain.images.size(); ++i){
		auto cmd = renderer.beginRecordCommandBuffer(i);
		renderer.passes[0].beginRenderPass(cmd, i);
		cmd.bindVertexBuffers(0,
		                      {mesh.posBuffer.buffer, mesh.normalBuffer.buffer, mesh.coordBuffer.buffer},
		                      renderer.passes[0].pipeline.vertexAttributes.offsets);
		cmd.bindIndexBuffer(mesh.indexBuffer.buffer, 0, vk::IndexType::eUint32);
		cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
		                       *renderer.passes[0].pipeline.pipelineLayout,
		                       0,
		                       renderer.passes[0].descriptorSets[i],
		                       {});

		// cmd.drawIndexedIndirect(renderData.indirectBuffer.buffer,
		//                         0,
		//                         renderData.indirectBuffer.size /
		//                             sizeof(VkDrawIndexedIndirectCommand),
		//                         sizeof(VkDrawIndexedIndirectCommand));
		cmd.endRenderPass();

		renderer.passes[1].beginRenderPass(cmd, i);
		cmd.bindVertexBuffers(0,
		                      {imagePlane.posBuffer.buffer, imagePlane.coordBuffer.buffer},
		                      renderer.passes[1].pipeline.vertexAttributes.offsets);
		cmd.bindIndexBuffer(imagePlane.indexBuffer.buffer, 0, vk::IndexType::eUint32);
		cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
		                       *renderer.passes[1].pipeline.pipelineLayout,
		                       0,
		                       renderer.passes[1].descriptorSets[i],
		                       {});

		// cmd.draWindexedindirect(renderData.indirectBuffer.buffer,
		//                         0,
		//                         renderData.indirectBuffer.size /
		//                             sizeof(VkDrawIndexedIndirectCommand),
		//                         sizeof(VkDrawIndexedIndirectCommand));
		cmd.endRenderPass();

		renderer.endRecordCommandBuffer(cmd);
	}
}

struct GBuffer
{
	Image normal;
	Image albedo;
} gbuffer;

std::vector<GBuffer> gbuffer_images;

std::tuple<std::vector<InputImage>, std::vector<InputImage>>
setupGBufferRenderPass(Renderer &renderer, VkMesh &mesh, std::string scene)
{
	std::vector<InputImage> gbNormalViews;
	std::vector<InputImage> gbAlbedoViews;

	auto width  = renderer.ctx.swapchain.width;
	auto height = renderer.ctx.swapchain.height;

	vk::Format posNormalFormat = vk::Format::eR16G16B16A16Sfloat;
	for (int i = 0; i < renderer.ctx.swapchain.images.size(); ++i) {
		gbuffer_images.emplace_back(
		    GBuffer{Image{renderer.ctx.allocator,
		                  *renderer.ctx.dev,
		                  width,
		                  height,
						  1,
		                  posNormalFormat,
		                  vk::ImageUsageFlagBits::eColorAttachment |
		                      vk::ImageUsageFlagBits::eSampled,
		                  vk::ImageAspectFlagBits::eColor},

		            Image{renderer.ctx.allocator,
		                  *renderer.ctx.dev,
		                  width,
		                  height,
						  1,
		                  posNormalFormat,
		                  vk::ImageUsageFlagBits::eColorAttachment |
		                      vk::ImageUsageFlagBits::eSampled,
		                  vk::ImageAspectFlagBits::eColor}});

		renderer.ctx.setColorImageLayoutTransition(
		    gbuffer_images[i].normal.image,
		    1,
		    vk::ImageLayout::eUndefined,
		    vk::ImageLayout::eShaderReadOnlyOptimal);

		renderer.ctx.setColorImageLayoutTransition(
		    gbuffer_images[i].albedo.image,
			1,
			vk::ImageLayout::eUndefined,
			vk::ImageLayout::eShaderReadOnlyOptimal);
	}

	for (int i = 0; i < renderer.ctx.swapchain.images.size(); ++i) {
		gbNormalViews.push_back({"normal", gbuffer_images[i].normal.view});
		gbAlbedoViews.push_back({"abedo", gbuffer_images[i].albedo.view});
	}

	renderer.passes[0].addShader(vk::ShaderStageFlagBits::eVertex, "shaders/gbuffer.vert.spv");
	renderer.passes[0].addShader(vk::ShaderStageFlagBits::eFragment, "shaders/gbuffer.frag.spv");
	initGeometry(renderer, mesh, scene);
	renderer.passes[0].addOutput(posNormalFormat, false);
	renderer.passes[0].addOutput(posNormalFormat, false);

	//mvp matrices
	renderer.passes[0].addUniformBufferBinding(renderer.ctx,
	                                           sizeof(UniformBufferObject));

	//texture indices
	renderer.passes[0].addUniformBufferBinding(
	    renderer.ctx, sizeof(textureIndices), 1, false);
	renderData.txIndicesBuffer =
	    UniformBuffer(renderer.ctx.allocator, sizeof(textureIndices));

	//upload texture indices
	//albedo
	{
		auto device = *renderer.ctx.dev;
		BufferMapper<UniformBufferObject> mapper(device, renderData.txIndicesBuffer);
		std::memcpy(mapper.data, &textureIndices, sizeof(textureIndices));
	}

	return {gbNormalViews, gbAlbedoViews};
}

void setupOutputPass(Renderer &              renderer,
                     VkMesh &                mesh,
                     std::vector<InputImage> gbNormalViews,
                     std::vector<InputImage> gbAlbedoViews)
{
	renderer.passes[1].addOutput(renderer.ctx.getSwapchainFormat().format, true);

	auto width  = renderer.ctx.swapchain.width;
	auto height = renderer.ctx.swapchain.height;

	renderer.passes[1].addShader(vk::ShaderStageFlagBits::eVertex, "shaders/deferred.vert.spv");
	renderer.passes[1].addShader(vk::ShaderStageFlagBits::eFragment, "shaders/deferred.frag.spv");

	renderer.passes[1].addUniformBufferBinding(renderer.ctx,
	                                           sizeof(UniformBufferObject));
	//normal
	renderer.passes[1].addTextureBinding(renderer.ctx, gbNormalViews);
	//albedo
	renderer.passes[1].addTextureBinding(renderer.ctx, gbAlbedoViews);

	renderer.passes[1].clearSettings.color = glm::vec4(1, 1, 1, 1);
	initImagePlane(renderer, mesh);
}

void setupRenderer(Renderer &renderer, VkMesh &mesh, VkMesh &imagePlane, std::string scene)
{
	renderer.passes.reserve(2);
	renderer.passes.emplace_back(&renderer.ctx, "gbuffer");
	renderer.passes.emplace_back(&renderer.ctx, "output");

	renderer.init();
	auto w = renderer.ctx.swapchain.width;
	auto h = renderer.ctx.swapchain.height;

	std::vector<vk::ImageView> swapchainImageViews;
	for (auto &view : renderer.ctx.swapchain.views) {
		swapchainImageViews.push_back(*view);
	}

	auto gbufferViews = setupGBufferRenderPass(renderer, mesh, scene);
	setupOutputPass(renderer,
	                imagePlane,
	                std::get<0>(gbufferViews),
	                std::get<1>(gbufferViews));

	renderer.ctx.setupDescriptorPool();
	std::vector<vk::ImageView> gbufferOutputViews;
	auto gbNormalViews = std::get<0>(gbufferViews);
	auto gbAlbedoViews = std::get<1>(gbufferViews);
	for (int i = 0; i < gbNormalViews.size(); ++i) {
		gbufferOutputViews.push_back(gbNormalViews[i].view);
		gbufferOutputViews.push_back(gbAlbedoViews[i].view);
	}
	renderer.passes[0].init(renderer.ctx, w, h, gbufferOutputViews, true);
	renderer.passes[1].init(renderer.ctx, w, h, swapchainImageViews, false);
	fillCommandBuffers(renderer, mesh, imagePlane);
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

	cam.model = glm::inverse(glm::lookAt(glm::vec3(1, 2.0, -7), glm::vec3(0), glm::vec3(0, 1, 0)));

	if (argc < 2)
		throw std::runtime_error("please specify a scene");

	std::string scene = argv[1];

	{
		Renderer renderer;
		VkMesh sceneGeometry;
		VkMesh imagePlane;
		auto *window = createWindow(renderer.ctx);
		glfwSetMouseButtonCallback(window, mousePressCallback);
		glfwSetKeyCallback(window, keyboardCallback);
		glfwSetFramebufferSizeCallback(window, resizeRenderer);
		setupRenderer(renderer, sceneGeometry, imagePlane, scene);
		mainLoop(window, renderer);
		gbuffer_images.clear();
		textures.albedo.clear();
	}
	glfwTerminate();
	return 0;
}
