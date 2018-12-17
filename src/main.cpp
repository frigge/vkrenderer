#ifndef PI
#define PI 3.14159265358979323846f
#endif

#include <vector>

#include <unordered_map>
#include <string>
#include <fstream>
#include <thread>
#include <chrono>

#include <vulkan/vulkan.hpp>
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

#include <GLFW/glfw3.h>

#define GLM_FORCE_SWIZZLE
#define GLM_FORCE_RADIANS
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#define DEBUG_LEVEL VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT

#include <tinyformat/tinyformat.h>

#define DEFINE_DBNL
#include "debug_helper.h"

#include "buffer.h"
#include "pipeline.h"
#include "scene.h"
#include "assimploader.h"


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

struct VKContext
{
	static VKAPI_ATTR VkBool32 VKAPI_CALL
	                           debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
	                                         VkDebugUtilsMessageTypeFlagsEXT             messageType,
	                                         const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
	                                         void *                                      pUserData)
	{
		static std::unordered_map<VkDebugUtilsMessageSeverityFlagBitsEXT,
								std::string>
			severityStrings = {
				{VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT, "Verbose"},
				{VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT, "Info"},
				{VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT, "Warning"},
				{VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT, "Error"},
			};

		static std::unordered_map<VkDebugUtilsMessageTypeFlagsEXT, std::string>
			typeStrings = {
				{VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT, "General"},
				{VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT, "Validation"},
				{VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT, "Performance"},
			};

		if (messageSeverity >= DEBUG_LEVEL)
			tfm::printf("[%s %s (%s)]: %s\n",
						typeStrings[messageType],
						severityStrings[messageSeverity],
						pCallbackData->pMessageIdName,
						pCallbackData->pMessage);
		return VK_FALSE;
	}

	vk::UniqueInstance instance;

	vk::DispatchLoaderDynamic dldi;
	vk::UniqueHandle<vk::DebugUtilsMessengerEXT, vk::DispatchLoaderDynamic>
	    debugMessenger;

	vk::SurfaceKHR surface;

	const int                MAX_FRAMES_IN_FLIGHT{2};
	vk::UniqueDevice         logicalDevice;
	vk::PhysicalDevice       physicalDevice;
	vk::UniqueSwapchainKHR   swapchain;
	vk::UniquePipelineLayout pipelineLayout;
	vk::UniqueRenderPass     renderPass;

	vk::UniqueDescriptorPool             descriptorPool;
	std::vector<vk::DescriptorSet>       descriptorSets;
	vk::UniqueDescriptorSetLayout        descriptorSetLayout;

	vk::UniquePipeline               graphicsPipeline;
	vk::UniqueCommandPool            commandPool;
	std::vector<vk::UniqueSemaphore> imageAvailableSemaphore;
	std::vector<vk::UniqueSemaphore> renderFinishedSemaphore;
	std::vector<vk::UniqueFence>     inFlightFences;

	vk::Queue                            graphicsQueue;
	vk::Queue                            presentQueue;
	std::vector<vk::Image>               swapchainImages;
	std::vector<vk::UniqueImageView>     swapchainImageViews;
	std::vector<vk::UniqueFramebuffer>   swapchainFramebuffers;
	std::vector<vk::UniqueCommandBuffer> commandBuffers;

	MeshObject obj;

	DepthImage                           depthImage;

	VmaAllocator allocator;

	uint32_t width;
	uint32_t height;
	uint32_t queueFamily;
	uint32_t defaultDeviceIdx;
	uint32_t currentFrame{0};

	std::vector<const char *> layers;

	VertexBuffer<glm::vec3>                         posBuffer;
	VertexBuffer<glm::vec3>                         colorBuffer;
	IndexBuffer<uint32_t>                           indexBuffer;
	std::vector<UniformBuffer<UniformBufferObject>> uniformBuffers;

	struct SwapchainSupportDetails
	{
		vk::SurfaceCapabilitiesKHR        capabilities;
		std::vector<vk::PresentModeKHR>   presentModes;
		std::vector<vk::SurfaceFormatKHR> formats;
	} swapchainDetails;

	GraphicsPipelineConfigurator config;
	Camera *                     camera{nullptr};

	VKContext(uint32_t idx=0)
		: defaultDeviceIdx(0)
	{
		uint32_t     count;
		const char **glfwext = glfwGetRequiredInstanceExtensions(&count);

		std::vector<const char*> extensions(glfwext, glfwext + count);

#ifdef DEBUG
		layers.push_back("VK_LAYER_LUNARG_standard_validation");
		// layers.push_back("VK_LAYER_RENDERDOC_Capture");
		extensions.push_back("VK_EXT_debug_utils");
#endif

		vk::InstanceCreateInfo instanceCreateInfo = {
		    vk::InstanceCreateFlags(),
		    nullptr,  // const vk::ApplicationInfo* pApplicationInfo;
		    uint32_t(layers.size()),  // uint32_t enabledLayerNameCount;
		    layers.data(),            // const char* const* ppEnabledLayerNames;
		    uint32_t(extensions.size()),  // uint32_t enabledExtensionNameCount;
		    extensions.data(),  // const char* const* ppEnabledExtensionNames;
		};

		instance = vk::createInstanceUnique(instanceCreateInfo);
		dldi = vk::DispatchLoaderDynamic(*instance);

#ifdef DEBUG
		setupDebugCallback();
#endif
	}

	~VKContext()
	{
		logicalDevice->waitIdle();
		posBuffer.destroy();
		colorBuffer.destroy();
		indexBuffer.destroy();

		for (auto &buffer : uniformBuffers) {
			buffer.destroy();
		}

		vmaDestroyAllocator(allocator);
	}

	void checkAvailableExtensions()
	{
		auto extensions = vk::enumerateInstanceExtensionProperties();
		dbout(dbarg(extensions.size()));

		for (auto ext : extensions) {
			dbout(dbarg(ext.extensionName));
		}
	}

	void init()
	{
		setupDevice();
		initAllocator();
		setupSwapchain();
		createRenderPass();
		config = GraphicsPipelineConfigurator{swapchainDetails.capabilities};
		setupDescriptorSetLayout();
		setupGraphicsPipeline();
		setupFramebuffers();
		setupCommandPool();
		initGeometry();
		initUniformBuffers();
		setupDescriptorPool();
		setupDescriptorSets();
		setupCommandBuffers();
		setDepthImageLayoutTransition();
		createSyncObjects();
	}

	void initAllocator()
	{
		VmaAllocatorCreateInfo allocatorInfo = {};
		allocatorInfo.physicalDevice         = physicalDevice;
		allocatorInfo.device                 = *logicalDevice;
		vmaCreateAllocator(&allocatorInfo, &allocator);
	}

	void setupDebugCallback()
	{
		vk::DebugUtilsMessengerCreateInfoEXT createInfo;
		createInfo
		    .setMessageSeverity(
		        vk::DebugUtilsMessageSeverityFlagBitsEXT::eVerbose |
		        vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo |
		        vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
		        vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
		    .setMessageType(vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
		                    vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
		                    vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance)
		    .setPfnUserCallback(debugCallback);

		debugMessenger = instance->createDebugUtilsMessengerEXTUnique(
		    createInfo, nullptr, dldi);
	}

	bool isDeviceSuitable(vk::PhysicalDevice device)
	{
		vk::PhysicalDeviceProperties deviceProperties = device.getProperties();
		vk::PhysicalDeviceFeatures   deviceFeatures   = device.getFeatures();

		return deviceProperties.deviceType ==
			vk::PhysicalDeviceType::eDiscreteGpu &&
		       deviceFeatures.geometryShader;
	}

	uint32_t findSuitableQueueFamily()
	{
		std::vector<vk::QueueFamilyProperties> queueFamilies =
		    physicalDevice.getQueueFamilyProperties();

		tfm::printf("found %i QueueFamilies\n", queueFamilies.size());
		for (uint32_t i = 0; i < queueFamilies.size(); ++i) {
			auto fam = queueFamilies[i];
			if (fam.queueFlags & vk::QueueFlagBits::eGraphics) {
				return i;
			}
		}
		throw std::runtime_error("could not find suitable queue family");
	}

	vk::SurfaceFormatKHR getSwapchainFormat()
	{
		for (auto format : swapchainDetails.formats) {
			if (format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear &&
			    format.format == vk::Format::eB8G8R8A8Unorm) {
				return format;
			}
		}

		return swapchainDetails.formats[0];
	}

	vk::PresentModeKHR getPresentMode()
	{
		// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eFifo;
		// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eMailbox;
		vk::PresentModeKHR bestMode = vk::PresentModeKHR::eImmediate;

		// for (const auto &mode : swapchainDetails.presentModes) {
		// 	if (mode == vk::PresentModeKHR::eMailbox) {
		// 		bestMode = mode;
		// 	}
		// }

		return bestMode;
	}

	bool checkSwapchainSupport()
	{
		swapchainDetails.capabilities =
		    physicalDevice.getSurfaceCapabilitiesKHR(surface);

		swapchainDetails.formats = physicalDevice.getSurfaceFormatsKHR(surface);

		auto formatCnt = swapchainDetails.formats.size();
		tfm::printf("found %i surface formats\n", formatCnt);

		swapchainDetails.presentModes =
		    physicalDevice.getSurfacePresentModesKHR(surface);

		auto presentCnt = swapchainDetails.presentModes.size();
		tfm::printf("found %i presentModes\n",
		            presentCnt);

		return presentCnt > 0 && formatCnt > 0;
	}

	void setupDevice()
	{
		std::vector<vk::PhysicalDevice> devices =
		    instance->enumeratePhysicalDevices();

		if (devices.empty()) {
			throw std::runtime_error("No GPU with Vulkan support available\n");
		}

		tfm::printf("found %i device(s)\n", devices.size());

		// only try to find another device if default one is not suitable
		if (!isDeviceSuitable(devices[defaultDeviceIdx])) {
			for (auto &device : devices) {
				if (isDeviceSuitable(device)) {
					physicalDevice = device;
					break;
				}
			}
		}
		else {
			physicalDevice = devices[defaultDeviceIdx];
		}
		queueFamily = findSuitableQueueFamily();

		vk::DeviceQueueCreateInfo queueCreateInfo = {};
		float                     queuePriority   = 1.0f;
		queueCreateInfo.setQueueFamilyIndex(queueFamily)
		    .setQueueCount(1)
		    .setPQueuePriorities(&queuePriority);

		vk::PhysicalDeviceFeatures deviceFeatures = {};

		std::vector<const char*> deviceExtensions;
		deviceExtensions.push_back("VK_KHR_swapchain");

		vk::DeviceCreateInfo createInfo = {};

		createInfo.setPQueueCreateInfos(&queueCreateInfo);
		createInfo.setQueueCreateInfoCount(1);

		createInfo.setPEnabledFeatures(&deviceFeatures);

		createInfo.enabledExtensionCount   = uint32_t(deviceExtensions.size());
		createInfo.ppEnabledExtensionNames = deviceExtensions.data();

	    createInfo.enabledLayerCount   = static_cast<uint32_t>(layers.size());
	    createInfo.ppEnabledLayerNames = layers.data();

	    logicalDevice = physicalDevice.createDeviceUnique(createInfo);
		graphicsQueue = logicalDevice->getQueue(defaultDeviceIdx, 0);
		presentQueue = graphicsQueue;
	}

	void resetSwapchain()
	{
		swapchain.reset();
		// pipelineLayout.reset();
		renderPass.reset();
		// graphicsPipeline.reset();
		swapchainImages.clear();
		swapchainImageViews.clear();
		swapchainFramebuffers.clear();
		commandBuffers.clear();
	}

	void reset()
	{
		logicalDevice->waitIdle();
		resetSwapchain();

		commandPool.reset();
		imageAvailableSemaphore.clear();
		renderFinishedSemaphore.clear();
		inFlightFences.clear();
	}

	void resize()
	{
		logicalDevice->waitIdle();
		resetSwapchain();

		setupSwapchain();
		createRenderPass();

		setupFramebuffers();
		setupCommandBuffers();
	}

	void setupSwapchain()
	{
		if (!checkSwapchainSupport())
			throw std::runtime_error("no swapchain support\n");

		auto extent = swapchainDetails.capabilities.currentExtent;
		width = extent.width;
		height = extent.height;

		auto format = getSwapchainFormat();
		auto presentMode = getPresentMode();

		uint32_t imageCount = swapchainDetails.capabilities.minImageCount;
		if (swapchainDetails.capabilities.maxImageCount > 0 &&
		    imageCount > swapchainDetails.capabilities.maxImageCount) {
			imageCount = swapchainDetails.capabilities.maxImageCount;
		}

		vk::SwapchainCreateInfoKHR createInfo;
		createInfo.setSurface(surface)
			.setMinImageCount(imageCount)
			.setImageFormat(format.format)
			.setImageColorSpace(format.colorSpace)
			.setImageExtent(extent)
			.setImageArrayLayers(1)
			.setImageUsage(vk::ImageUsageFlagBits::eColorAttachment)
			.setImageSharingMode(vk::SharingMode::eExclusive)
			.setPreTransform(swapchainDetails.capabilities.currentTransform)
			.setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
			.setPresentMode(presentMode)
			.setClipped(VK_TRUE);

		if (!physicalDevice.getSurfaceSupportKHR(queueFamily, surface))
			throw std::runtime_error("getSurfaceSupportKHR failed");

		swapchain = logicalDevice->createSwapchainKHRUnique(createInfo);

		swapchainImages = logicalDevice->getSwapchainImagesKHR(*swapchain);

		for (auto img : swapchainImages) {
			vk::ImageViewCreateInfo createInfo;
			createInfo.setImage(img)
			    .setViewType(vk::ImageViewType::e2D)
			    .setFormat(format.format)
			    .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});

			swapchainImageViews.push_back(
			    logicalDevice->createImageViewUnique(createInfo));
		}

		depthImage = DepthImage(allocator, *logicalDevice, width, height);
	}

	void createRenderPass()
	{
		vk::AttachmentDescription colorAttachment;
		colorAttachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
			.setLoadOp(vk::AttachmentLoadOp::eClear)
			.setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
			.setFinalLayout(vk::ImageLayout::ePresentSrcKHR)
			.setFormat(getSwapchainFormat().format);
		
		vk::AttachmentDescription depthAttachment = colorAttachment;
		depthAttachment.setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
			.setFormat(vk::Format::eD32Sfloat)
			.setStoreOp(vk::AttachmentStoreOp::eDontCare);

		//subpasses
		vk::AttachmentReference colorAttachmentRef;
		colorAttachmentRef.setAttachment(0)
			.setLayout(vk::ImageLayout::eColorAttachmentOptimal);

		vk::AttachmentReference depthAttachmentRef;
		depthAttachmentRef.setAttachment(1)
			.setLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);

		vk::SubpassDescription subpass;
		subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics)
			.setColorAttachmentCount(1)
			.setPColorAttachments(&colorAttachmentRef)
			.setPDepthStencilAttachment(&depthAttachmentRef);

		vk::SubpassDependency dependency;
		dependency.setSrcSubpass(VK_SUBPASS_EXTERNAL)
		    .setDstSubpass(0)
		    .setSrcStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
		    .setDstStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
		    .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
		                      vk::AccessFlagBits::eColorAttachmentWrite);

		std::array<vk::AttachmentDescription, 2> attachments = {
		    colorAttachment, depthAttachment};

		vk::RenderPassCreateInfo renderPassInfo;
		renderPassInfo.setAttachmentCount(attachments.size())
			.setPAttachments(attachments.data())
			.setSubpassCount(1)
			.setPSubpasses(&subpass)
			.setDependencyCount(1)
			.setPDependencies(&dependency);

		renderPass = logicalDevice->createRenderPassUnique(renderPassInfo);
	}

	void initGeometry()
	{
		posBuffer   = VertexBuffer<glm::vec3>(allocator, obj.vertices.size());
		colorBuffer = VertexBuffer<glm::vec3>(allocator, obj.normals.size());
		indexBuffer = IndexBuffer<uint32_t>(allocator, obj.indices.size());

		StagingBuffer<glm::vec3> stagingPositionBuffer(allocator,
		                                               obj.vertices.size());
		StagingBuffer<glm::vec3> stagingColorBuffer(allocator, obj.normals.size());
		StagingBuffer<uint32_t>  stagingIndexBuffer(allocator, obj.indices.size());

		{
			BufferMapper<glm::vec3> posMapper(*logicalDevice,
			                                   stagingPositionBuffer);
			BufferMapper<glm::vec3> colMapper(*logicalDevice,
			                                   stagingColorBuffer);
			BufferMapper<uint32_t>   indexMapper(*logicalDevice,
                                               stagingIndexBuffer);
			std::memcpy(
			    posMapper.data, obj.vertices.data(), (size_t)posBuffer.info.size);
			std::memcpy(
			    colMapper.data, obj.normals.data(), (size_t)colorBuffer.info.size);
			std::memcpy(indexMapper.data,
			            obj.indices.data(),
			            (size_t)indexBuffer.info.size);
		}

		copyBuffer(stagingPositionBuffer.buffer,
		           posBuffer.buffer,
		           posBuffer.info.size);
		copyBuffer(
		    stagingColorBuffer.buffer, colorBuffer.buffer, colorBuffer.info.size);
		copyBuffer(stagingIndexBuffer.buffer,
		           indexBuffer.buffer,
		           indexBuffer.info.size);
	}

	void initUniformBuffers()
	{
		for (size_t i = 0; i < swapchainImages.size(); ++i) {
			uniformBuffers.emplace_back(allocator, 1);
		}
	}

	void setupDescriptorPool()
	{
		vk::DescriptorPoolSize poolSize;
		poolSize.setType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(uint32_t(swapchainImages.size()));

		vk::DescriptorPoolCreateInfo poolInfo;
		poolInfo.setPoolSizeCount(1)
			.setPPoolSizes(&poolSize);
		poolInfo.setMaxSets(swapchainImages.size());

		descriptorPool = logicalDevice->createDescriptorPoolUnique(poolInfo);
	}

	void setupDescriptorSets()
	{
		std::vector<vk::DescriptorSetLayout> layouts(swapchainImages.size(),
		                                             *descriptorSetLayout);

		vk::DescriptorSetAllocateInfo allocInfo;
		allocInfo.setDescriptorPool(*descriptorPool)
			.setDescriptorSetCount(uint32_t(swapchainImages.size()))
			.setPSetLayouts(layouts.data());

		descriptorSets = logicalDevice->allocateDescriptorSets(allocInfo);

		for (size_t i = 0; i < swapchainImages.size(); ++i) {
			vk::DescriptorBufferInfo bufferInfo;
			bufferInfo.setBuffer(uniformBuffers[i].buffer)
				.setRange(sizeof(UniformBufferObject));

			vk::WriteDescriptorSet descriptorWrite;
			descriptorWrite.setDstSet(descriptorSets[i])
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setDescriptorCount(1)
				.setPBufferInfo(&bufferInfo);

			logicalDevice->updateDescriptorSets(1, &descriptorWrite, 0, nullptr);
		}
	}

	void copyBuffer(vk::Buffer     srcBuffer,
	                vk::Buffer     dstBuffer,
	                vk::DeviceSize size)
	{
		vk::CommandBufferAllocateInfo allocInfo;
		allocInfo.setLevel(vk::CommandBufferLevel::ePrimary)
		.setCommandPool(*commandPool)
		.setCommandBufferCount(1);

		std::vector<vk::UniqueCommandBuffer> commandBuffer =
		    logicalDevice->allocateCommandBuffersUnique(allocInfo);

		commandBuffer[0]->begin(
		    {vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
		vk::BufferCopy copyRegion;
		copyRegion.setSize(size);
		commandBuffer[0]->copyBuffer(srcBuffer, dstBuffer, 1, &copyRegion);
		commandBuffer[0]->end();

		vk::SubmitInfo submitInfo;
		submitInfo.setCommandBufferCount(1)
			.setPCommandBuffers(&(*commandBuffer[0]));
		graphicsQueue.submit(submitInfo, nullptr);
		graphicsQueue.waitIdle();
	}

	vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
	vk::DescriptorSetLayoutBinding    uboLayoutBinding;

	void setupDescriptorSetLayout()
	{
		uboLayoutBinding.setBinding(0)
		    .setDescriptorType(vk::DescriptorType::eUniformBuffer)
		    .setDescriptorCount(1)
		    .setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);

		descriptorSetLayoutInfo.setBindingCount(1)
			.setPBindings(&uboLayoutBinding);

		descriptorSetLayout =
		    logicalDevice->createDescriptorSetLayoutUnique(descriptorSetLayoutInfo);
	}

	void setupGraphicsPipeline()
	{
		config.addShader(vk::ShaderStageFlagBits::eVertex,
		                 "shaders/test.vert.spv");
		config.addShader(vk::ShaderStageFlagBits::eFragment,
		                 "shaders/test.frag.spv");

		vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
		pipelineLayoutInfo.setSetLayoutCount(1).setPSetLayouts(
		    &(*descriptorSetLayout));

		pipelineLayout =
		    config.createPipelineLayout(*logicalDevice, pipelineLayoutInfo);

		graphicsPipeline = config.createGraphicsPipeline(
		    *logicalDevice, *renderPass, *pipelineLayout);
	}

	void setupFramebuffers()
	{
		for (auto &img : swapchainImageViews) {
			std::array<vk::ImageView, 2> attachments = {*img, depthImage.view};
			vk::FramebufferCreateInfo    framebufferInfo;
			framebufferInfo.setAttachmentCount(attachments.size())
			    .setPAttachments(attachments.data())
			    .setRenderPass(*renderPass)
			    .setWidth(width)
			    .setHeight(height)
			    .setLayers(1);

			swapchainFramebuffers.push_back(
			    logicalDevice->createFramebufferUnique(framebufferInfo));
		}
	}

	void setupCommandPool()
	{
		vk::CommandPoolCreateInfo poolInfo;
		poolInfo.setQueueFamilyIndex(queueFamily);
		commandPool = logicalDevice->createCommandPoolUnique(poolInfo);
	}

	void setDepthImageLayoutTransition()
	{
		OneShotCommandBuffer   cmd{*logicalDevice, *commandPool, graphicsQueue};
		vk::ImageMemoryBarrier barrier;
		barrier.setOldLayout(vk::ImageLayout::eUndefined)
		    .setNewLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
		    .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
		    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
		    .setImage(depthImage.image)
		    .setSubresourceRange({vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1})
		    .setDstAccessMask(vk::AccessFlagBits::eDepthStencilAttachmentRead |
		                      vk::AccessFlagBits::eDepthStencilAttachmentWrite);
		cmd.cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
		                        vk::PipelineStageFlagBits::eEarlyFragmentTests,
		                        {},
		                        0,
		                        nullptr,
		                        0,
		                        nullptr,
		                        1,
		                        &barrier);
	}

	void setupCommandBuffers()
	{
		vk::CommandBufferAllocateInfo allocInfo;
		allocInfo.setCommandBufferCount(uint32_t(swapchainImages.size()))
		    .setCommandPool(*commandPool)
		    .setLevel(vk::CommandBufferLevel::ePrimary);
		commandBuffers = logicalDevice->allocateCommandBuffersUnique(allocInfo);

		for (uint32_t i = 0; i < swapchainFramebuffers.size(); ++i) {
			commandBuffers[i]->begin(
			    {vk::CommandBufferUsageFlagBits::eSimultaneousUse});

			vk::RenderPassBeginInfo renderPassInfo;
			std::array<vk::ClearValue, 2> clearValues = {};
			clearValues[0].color.setFloat32({0.1f, 0.1f, 0.1f, 1.f});
			clearValues[1].setDepthStencil({1.0f, 0});
			renderPassInfo.setRenderPass(*renderPass)
			    .setFramebuffer(*swapchainFramebuffers[i])
			    .setRenderArea(vk::Rect2D().setExtent({width, height}))
			    .setClearValueCount(clearValues.size())
			    .setPClearValues(clearValues.data());

			commandBuffers[i]->beginRenderPass(renderPassInfo,
			                                   vk::SubpassContents::eInline);

			commandBuffers[i]->bindPipeline(vk::PipelineBindPoint::eGraphics,
			                                *graphicsPipeline);

			vk::Rect2D scissor;
			scissor.setExtent({width, height});
			vk::Viewport viewport{0, 0, float(width), float(height), 0.0f, 1.f};
			commandBuffers[i]->setViewport(0, {viewport});
			commandBuffers[i]->setScissor(0, {scissor});

			commandBuffers[i]->bindVertexBuffers(
			    0, {posBuffer.buffer, colorBuffer.buffer}, config.vertexAttributes.offsets);
			commandBuffers[i]->bindIndexBuffer(
			    indexBuffer.buffer, 0, vk::IndexType::eUint32);
			commandBuffers[i]->bindDescriptorSets(
			    vk::PipelineBindPoint::eGraphics,
			    *pipelineLayout,
			    0,
			    descriptorSets[i],
			    {});
			commandBuffers[i]->drawIndexed(obj.indices.size(), 1, 0, 0, 0);

			commandBuffers[i]->endRenderPass();
			commandBuffers[i]->end();
		}
	}

	void createSyncObjects()
	{
		for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
			imageAvailableSemaphore.push_back(
			    logicalDevice->createSemaphoreUnique({}));
			renderFinishedSemaphore.push_back(
			    logicalDevice->createSemaphoreUnique({}));
			inFlightFences.push_back(logicalDevice->createFenceUnique(
			    {vk::FenceCreateFlagBits::eSignaled}));
		}
	}

	void updateUniformBuffers(uint32_t imageIndex)
	{
		static auto startTime = std::chrono::high_resolution_clock::now();

		auto  currentTime = std::chrono::high_resolution_clock::now();
		float time = std::chrono::duration<float, std::chrono::seconds::period>(
		                 currentTime - startTime)
		                 .count();

		UniformBufferObject ubo = {};

		ubo.model = glm::mat4(1);
		ubo.model[0].x *= -1;
		// ubo.model = glm::rotate(
		//     glm::mat4(1.f), time * glm::radians(90.f), glm::vec3(0, 0, 1));
		ubo.view = glm::inverse(camera->model);
		// ubo.view = glm::mat4(1);
		ubo.proj = glm::perspective(
		    glm::radians(45.f), width / float(height), 0.1f, 100.f);

		ubo.proj[1][1] *= -1.f;

		{
			auto &buffer = uniformBuffers[imageIndex];
			BufferMapper<UniformBufferObject> mapper(*logicalDevice, buffer);
			std::memcpy(mapper.data, &ubo, sizeof(ubo));
		}
	}

	void draw()
	{
		logicalDevice->waitForFences({*inFlightFences[currentFrame]}, VK_TRUE, ~0);
		logicalDevice->resetFences({*inFlightFences[currentFrame]});
		auto imageIndex = logicalDevice->acquireNextImageKHR(
		    *swapchain, ~0u, *imageAvailableSemaphore[currentFrame], nullptr);

		updateUniformBuffers(imageIndex.value);

		vk::SubmitInfo submitInfo;
		vk::PipelineStageFlags waitStages =
		    vk::PipelineStageFlagBits::eColorAttachmentOutput;

		submitInfo.setCommandBufferCount(1)
		    .setPCommandBuffers(&(*commandBuffers[imageIndex.value]))
		    .setWaitSemaphoreCount(1)
		    .setPWaitSemaphores(&(*imageAvailableSemaphore[currentFrame]))
		    .setPWaitDstStageMask(&waitStages)
		    .setSignalSemaphoreCount(1)
		    .setPSignalSemaphores(&(*renderFinishedSemaphore[currentFrame]));

		graphicsQueue.submit({submitInfo}, *inFlightFences[currentFrame]);

		vk::PresentInfoKHR presentInfo;
		presentInfo.setWaitSemaphoreCount(1)
		    .setPWaitSemaphores(&(*renderFinishedSemaphore[currentFrame]))
		    .setSwapchainCount(1)
		    .setPSwapchains(&(*swapchain))
		    .setPImageIndices(&imageIndex.value);

		try {
			presentQueue.presentKHR(presentInfo);
			presentQueue.waitIdle();
		} catch (vk::OutOfDateKHRError &) {
			resize();
		}

		currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
	}
};

std::vector<vk::LayerProperties> getLayers()
{
	std::vector<vk::LayerProperties> layers =
	    vk::enumerateInstanceLayerProperties();

	return layers;
}

GLFWwindow* createWindow(VKContext &ctx)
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

Camera cam;

struct MouseState {
	bool pressed{false};
	bool captured{false};
	glm::vec2 pos;
} mouseState;

struct KeyState {
	int key{-1};
	bool pressed{false};
} keyState;

struct InputState {
	MouseState mouse;
	KeyState keyboard;
} state;

void mouseClicked(GLFWwindow *window)
{
	state.mouse.pressed = false;
	state.mouse.captured = !state.mouse.captured;

	if (state.mouse.captured)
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
		state.keyboard.pressed = true;
	}

	if (action == GLFW_RELEASE) {
		state.keyboard.pressed = false;

		if (key == GLFW_KEY_ESCAPE) {
			state.mouse.captured = false;
			glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
		}
	}

	state.keyboard.key = key;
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

void updateCamera(GLFWwindow *window, float delta)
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
		dist *= 0.5f;

		auto      yaw         = yawCamera(dist.x);
		auto      pitch       = pitchCamera(dist.y);
		glm::mat4 newmodel(yaw * pitch * rotation);

		cam.model             = newmodel;
	}

	if (state.keyboard.pressed) {
		glm::vec3 x = cam.model[0].xyz();
		glm::vec3 z = cam.model[2].xyz();
		float speed{100.f};
		x *= speed * delta;
		z *= speed * delta;
		switch (state.keyboard.key) {
		case GLFW_KEY_W:
			cam.vel -= z;
			break;
		case GLFW_KEY_A:
			cam.vel -= x;
			break;
		case GLFW_KEY_S:
			cam.vel += z;
			break;
		case GLFW_KEY_D:
			cam.vel += x;
			break;
		default:
			break;
		}
		dbout(dbarg(cam.vel), delta);
	}
	cam.vel = glm::min(glm::vec3(10), cam.vel);
	// dbout(dbarg(cam.vel));

	translation += glm::vec4(cam.vel * delta, 0);
	cam.vel *= 0.995f;

	if (glm::length(cam.vel) < 0.000001f) cam.vel = glm::vec3(0);
	cam.model[3] = translation;

	state.mouse.pos = newpos;
}

void mainLoop(GLFWwindow *window, VKContext &ctx)
{
	using namespace std::chrono_literals;
	using clock = std::chrono::high_resolution_clock;
	float delta{0};
	cam.vel = glm::vec3(0);
	auto start = clock::now();
	while (!glfwWindowShouldClose(window)) {
		/* Poll for and process events */
		glfwPollEvents();
		updateCamera(window, delta);
		ctx.draw();
		auto end = clock::now();
		delta    = std::chrono::nanoseconds(end - start).count() /
		        float(std::nano::den);
		start = end;
		// std::this_thread::sleep_for(2ms);
	}

}

int main()
{
	if (!glfwInit()) {
		throw std::runtime_error("ERROR: Could not initialize GLFW");
	}

	if (!glfwVulkanSupported()) {
		throw std::runtime_error("ERROR: GLFW does not support Vulkan");
	}

	cam.model = glm::inverse(
	    glm::lookAt(glm::vec3(1, 2.0, -7), glm::vec3(0), glm::vec3(0, 1, 0)));

	{
		VKContext ctx;
		// auto scene = assimploader::load("living_room.obj");
		// auto scene = assimploader::load("../../cuda_raytracer/scenes/resources/bistro/Bistro_Research_Exterior.fbx");
		// auto scene = assimploader::load("../../cuda_raytracer/scenes/resources/bistro/Bistro_Research_Interior.fbx");
		auto scene = assimploader::load("../../cuda_raytracer/scenes/resources/sun_temple/SunTemple.fbx");

		ctx.obj = scene.meshData;
		// ctx.obj.vertices = {{-0.5f, -0.5f, 0.f},
		//                     {0.5f, -0.5f, 0.f},
		//                     {0.5f, 0.5f, 0.f},
		//                     {-0.5f, 0.5f, 0.f},

		//                     {-0.5f, -0.5f, 1.f},
		//                     {0.5f, -0.5f, 1.f},
		//                     {0.5f, 0.5f, 1.f},
		//                     {-0.5f, 0.5f, 1.f}};

		// ctx.obj.indices = {0, 1, 2, 2, 3, 0, 4, 5, 6, 6, 7, 4};
		// ctx.obj.normals = {{1.0f, 0.0f, 0.0f},
		//                    {0.0f, 1.0f, 0.0f},
		//                    {0.0f, 0.0f, 1.0f},
		//                    {1.0f, 1.0f, 1.0f},

		//                    {1.0f, 0.0f, 0.0f},
		//                    {0.0f, 1.0f, 0.0f},
		//                    {0.0f, 0.0f, 1.0f},
		//                    {1.0f, 1.0f, 1.0f}};

		auto *window = createWindow(ctx);
		glfwSetMouseButtonCallback(window, mousePressCallback);
		glfwSetKeyCallback(window, keyboardCallback);
		ctx.camera = &cam;
		ctx.init();
		mainLoop(window, ctx);
	}
	glfwTerminate();
	return 0;
}
