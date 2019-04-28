#include <vector>
#include <string>
#include <chrono>

#include <vulkan/vulkan.hpp>
#include "renderer.h"

void Renderer::init()
{
	ctx.init();
	initUniformBuffers();
	ctx.setupDescriptorSets(uniformBuffers);
	createRenderPass();
	setupCommandBuffers();
}

void Renderer::loadScene(std::string scene)
{
	obj = assimploader::load(scene);

	initGeometry();
}

void Renderer::initUniformBuffers()
{
	for (size_t i = 0; i < ctx.swapchain.images.size(); ++i) {
		uniformBuffers.emplace_back(ctx.allocator, sizeof(UniformBufferObject));
	}
}

void Renderer::updateUniformBuffers(uint32_t idx)
{
	UniformBufferObject ubo = {};

	// convert LH to RH system
	ubo.model = glm::mat4(1);
	ubo.model[0].x *= -1;
	// ubo.model = glm::rotate(
	//     glm::mat4(1.f), time * glm::radians(90.f), glm::vec3(0, 0, 1));
	ubo.view = glm::inverse(camera->model);
	// ubo.view = glm::mat4(1);
	ubo.proj =
	    glm::perspective(glm::radians(45.f),
	                     ctx.swapchain.width / float(ctx.swapchain.height),
	                     0.1f,
	                     100.f);

	ubo.proj[1][1] *= -1.f;

	{
		auto device =  *ctx.dev;
		BufferMapper<UniformBufferObject> mapper(device, uniformBuffers[idx]);
		std::memcpy(mapper.data, &ubo, sizeof(ubo));
	}
}

void Renderer::initGeometry()
{
	auto device =  *ctx.dev;
	auto allocator = ctx.allocator;

	posBuffer    = VertexBuffer(ctx.allocator, obj.vertices.size() * sizeof(glm::vec3));
	normalBuffer = VertexBuffer(ctx.allocator, obj.normals.size() * sizeof(glm::vec3));
	indexBuffer  = IndexBuffer(ctx.allocator, obj.indices.size() * sizeof(uint32_t));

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
		    posMapper.data, obj.vertices.data(), (size_t)posBuffer.info.size);
		std::memcpy(normalMapper.data,
		            obj.normals.data(),
		            (size_t)normalBuffer.info.size);
		std::memcpy(indexMapper.data,
		            obj.indices.data(),
		            (size_t)indexBuffer.info.size);
	}

	ctx.copyBuffer(
	    stagingPositionBuffer.buffer, posBuffer.buffer, posBuffer.info.size);
	ctx.copyBuffer(stagingNormalBuffer.buffer,
	               normalBuffer.buffer,
	               normalBuffer.info.size);
	ctx.copyBuffer(
	    stagingIndexBuffer.buffer, indexBuffer.buffer, indexBuffer.info.size);

	outputPass.pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
	outputPass.pipeline.addVertexAttribute(sizeof(glm::vec3),
	                                       vk::Format::eR32G32B32Sfloat);
}

void Renderer::setupCommandBuffers()
{
	vk::CommandBufferAllocateInfo allocInfo;
	allocInfo.setCommandBufferCount(uint32_t(ctx.swapchain.images.size()))
	    .setCommandPool(*ctx.commandPool)
	    .setLevel(vk::CommandBufferLevel::ePrimary);
	commandBuffers = ctx.dev->allocateCommandBuffersUnique(allocInfo);

	for (uint32_t i = 0; i < outputPass.framebuffers.size(); ++i) {
		populateDrawCommandBuffer(*commandBuffers[i], i);
	}
}

void Renderer::populateDrawCommandBuffer(vk::CommandBuffer cmd, uint32_t i)
{
	cmd.begin({vk::CommandBufferUsageFlagBits::eSimultaneousUse});

	vk::RenderPassBeginInfo       renderPassInfo;
	std::array<vk::ClearValue, 2> clearValues = {};
	clearValues[0].color.setFloat32({0.1f, 0.1f, 0.1f, 1.f});
	clearValues[1].setDepthStencil({1.0f, 0});
	renderPassInfo.setRenderPass(*outputPass.renderPass)
	    .setFramebuffer(*outputPass.framebuffers[i])
	    .setRenderArea(vk::Rect2D().setExtent({ctx.swapchain.width, ctx.swapchain.height}))
	    .setClearValueCount(clearValues.size())
	    .setPClearValues(clearValues.data());

	cmd.beginRenderPass(renderPassInfo, vk::SubpassContents::eInline);

	cmd.bindPipeline(vk::PipelineBindPoint::eGraphics,
	                 *outputPass.pipeline.pipeline);

	vk::Rect2D scissor;
	scissor.setExtent({ctx.swapchain.width, ctx.swapchain.height});
	vk::Viewport viewport{0,
	                      0,
	                      float(ctx.swapchain.width),
	                      float(ctx.swapchain.height),
	                      0.0f,
	                      1.f};
	cmd.setViewport(0, {viewport});
	cmd.setScissor(0, {scissor});

	cmd.bindVertexBuffers(0,
	                      {posBuffer.buffer, normalBuffer.buffer},
	                      outputPass.pipeline.vertexAttributes.offsets);
	cmd.bindIndexBuffer(indexBuffer.buffer, 0, vk::IndexType::eUint32);
	cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
	                       *outputPass.pipeline.pipelineLayout,
	                       0,
	                       ctx.descriptorSets[i],
	                       {});
	cmd.drawIndexed(obj.indices.size(), 1, 0, 0, 0);

	cmd.endRenderPass();
	cmd.end();
}

void Renderer::resize()
{
	ctx.swapchain.setup(ctx);
	setupCommandBuffers();
	createRenderPass();
}

void Renderer::reset()
{
	outputPass.renderPass.reset();
	ctx.reset();
}

void Renderer::createRenderPass()
{
	vk::AttachmentDescription colorAttachment;
	colorAttachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(vk::AttachmentLoadOp::eClear)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(vk::ImageLayout::ePresentSrcKHR)
	    .setFormat(ctx.getSwapchainFormat().format);

	vk::AttachmentReference colorAttachmentRef;
	colorAttachmentRef.setAttachment(0).setLayout(
	    vk::ImageLayout::eColorAttachmentOptimal);

	outputPass.addColorAttachment({colorAttachment, colorAttachmentRef});

	vk::AttachmentDescription depthAttachment = colorAttachment;
	depthAttachment
	    .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
	    .setFormat(vk::Format::eD32Sfloat)
	    .setStoreOp(vk::AttachmentStoreOp::eDontCare);

	vk::AttachmentReference depthAttachmentRef;
	depthAttachmentRef.setAttachment(1).setLayout(
	    vk::ImageLayout::eDepthStencilAttachmentOptimal);

	outputPass.setDepthAttachment({depthAttachment, depthAttachmentRef});

	for (auto &view : ctx.swapchain.views) {
		dbout("create image view of swapchain image");
		outputPass.framebufferOutputs.push_back(*view);
	}
	outputPass.init(ctx, ctx.swapchain.width, ctx.swapchain.height);
}

void Renderer::draw()
{
	auto imageIndex = ctx.prepareDraw();
	updateUniformBuffers(imageIndex);

	vk::SubmitInfo         submitInfo;
	vk::PipelineStageFlags waitStages =
	    vk::PipelineStageFlagBits::eColorAttachmentOutput;

	submitInfo.setCommandBufferCount(1)
	    .setPCommandBuffers(&(*commandBuffers[imageIndex]))
	    .setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&(*ctx.imageAvailableSemaphore[ctx.currentFrame]))
	    .setPWaitDstStageMask(&waitStages)
	    .setSignalSemaphoreCount(1)
	    .setPSignalSemaphores(&(*ctx.renderFinishedSemaphore[ctx.currentFrame]));

	try {
		ctx.submitDraw(submitInfo, imageIndex);
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}
