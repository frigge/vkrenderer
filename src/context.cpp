#include <string>
#include <fstream>

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
#include <GLFW/glfw3.h>

#include "glm_include.h"

#define DEFINE_DBNL
#include "debug_helper.h"

#define DEBUG_LEVEL VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT

#include "context.h"

namespace
{
void findSupportedDeviceExtensions(hashset<String> &   extensions,
                                   vk::PhysicalDevice physicalDevice)
{
	auto properties = physicalDevice.enumerateDeviceExtensionProperties();
	for (auto &prop : properties) {
		extensions.insert(prop.extensionName);
	}
}

void findSupportedInstanceExtensions(hashset<String> &extensions)
{
	auto properties = vk::enumerateInstanceExtensionProperties();
	for (auto &prop : properties) extensions.insert(prop.extensionName);
}
}  // namespace

VKAPI_ATTR VkBool32 VKAPI_CALL Device::debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT             messageType,
    const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
    void *                                      pUserData)
{
	const char *typeString{nullptr};
	const char *severityString{nullptr};

	switch (messageType) {
	case VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT:
		typeString = "General";
		break;
	case VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT:
		typeString = "Validation";
		break;
	case VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT:
		typeString = "Performance";
		break;
	default:
		break;
	}

	switch (messageSeverity) {
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
		severityString = "Verbose";
		break;
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
		severityString = "Info";
		break;
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
		severityString = "Warning";
		break;
	case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
		severityString = "Error";
		break;
	default:
		break;
	}

	if (messageSeverity >= DEBUG_LEVEL)
		printf("[%s %s (%s)]: %s\n",
		       typeString,
		       severityString,
		       pCallbackData->pMessageIdName,
		       pCallbackData->pMessage);
	return VK_FALSE;
}

Device::Device(uint32_t idx) : defaultDeviceIdx(0)
{
	uint32_t     count;
	const char **glfwext = glfwGetRequiredInstanceExtensions(&count);

	findSupportedInstanceExtensions(instanceExtensions);
	std::vector<const char *> enabledInstanceExtensions(glfwext,
	                                                    glfwext + count);

#ifdef DEBUG
	layers.push_back("VK_LAYER_LUNARG_standard_validation");
	layers.push_back("VK_LAYER_KHRONOS_validation");
	enabledInstanceExtensions.push_back("VK_EXT_debug_utils");
#endif

	enableExtension(enabledInstanceExtensions,
	                "VK_KHR_get_physical_device_properties2");

	appInfo.setPApplicationName("mtstudio")
	    .setPEngineName("mtstudio")
	    .setApiVersion(VK_API_VERSION_1_1);
	vk::InstanceCreateInfo instanceCreateInfo = {
	    vk::InstanceCreateFlags(),
	    &appInfo,
	    uint32_t(layers.size()),  // uint32_t enabledLayerNameCount;
	    layers.data(),            // const char* const* ppEnabledLayerNames;
	    uint32_t(enabledInstanceExtensions
	                 .size()),  // uint32_t enabledExtensionNameCount;
	    enabledInstanceExtensions
	        .data(),  // const char* const* ppEnabledExtensionNames;
	};

	instance = vk::createInstanceUnique(instanceCreateInfo);

	setupDevice();
	dldi = vk::DispatchLoaderDynamic(*instance, *dev);

#ifdef DEBUG
	setupDebugCallback();
#endif

	initAllocator();
	setupCommandPool();
}

Device::~Device()
{
	dev->waitIdle();
	reset();

#ifdef DEBUG
	instance->destroyDebugUtilsMessengerEXT(debugMessenger, nullptr, dldi);
#endif

	vmaDestroyAllocator(vma_allocator);
	instance->destroySurfaceKHR(surface);
}

void Device::init()
{
	swapchain.setup(*this);
	createSyncObjects();
}

void Device::initAllocator()
{
	VmaAllocatorCreateInfo allocatorInfo = {};
	allocatorInfo.physicalDevice         = physicalDevice;
	allocatorInfo.device                 = *dev;
	vmaCreateAllocator(&allocatorInfo, &vma_allocator);

	simple_allocator.device         = *dev;
	simple_allocator.physicalDevice = physicalDevice;
	simple_allocator.dldi           = dldi;
}

void Device::setupDebugCallback()
{
	vk::DebugUtilsMessengerCreateInfoEXT createInfo;
	createInfo
	    .setMessageSeverity(vk::DebugUtilsMessageSeverityFlagBitsEXT::eVerbose |
	                        vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo |
	                        vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
	                        vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
	    .setMessageType(vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
	                    vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
	                    vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance)
	    .setPfnUserCallback(debugCallback);

	debugMessenger = instance->createDebugUtilsMessengerEXT(createInfo, nullptr, dldi);
}

bool Device::isDeviceSuitable(vk::PhysicalDevice device)
{
	vk::PhysicalDeviceProperties deviceProperties = device.getProperties();
	vk::PhysicalDeviceFeatures   deviceFeatures   = device.getFeatures();

	return deviceProperties.deviceType ==
	           vk::PhysicalDeviceType::eDiscreteGpu &&
	       deviceFeatures.geometryShader;
}

uint32_t Device::findSuitableQueueFamily()
{
	std::vector<vk::QueueFamilyProperties> queueFamilies =
	    physicalDevice.getQueueFamilyProperties();

	printf("found %lu QueueFamilies\n", queueFamilies.size());
	for (uint32_t i = 0; i < queueFamilies.size(); ++i) {
		auto fam = queueFamilies[i];
		if (fam.queueFlags &
		    (vk::QueueFlagBits::eGraphics | vk::QueueFlagBits::eCompute |
		     vk::QueueFlagBits::eTransfer)) {
			return i;
		}
	}
	throw std::runtime_error("could not find suitable queue family");
}

vk::SurfaceFormatKHR Device::getSwapchainFormat()
{
	for (auto format : swapchain.details.formats) {
		if (format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear &&
		    format.format == vk::Format::eB8G8R8A8Unorm) {
			return format;
		}
	}

	return swapchain.details.formats[0];
}

vk::PresentModeKHR Device::getPresentMode()
{
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eFifo;
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eMailbox;
	//not the best mode but works pretty much everywhere ...
	vk::PresentModeKHR bestMode = vk::PresentModeKHR::eImmediate;

	// for (const auto &mode : swapchainDetails.presentModes) {
	// 	if (mode == vk::PresentModeKHR::eMailbox) {
	// 		bestMode = mode;
	// 	}
	// }

	return bestMode;
}

bool Device::checkSwapchainSupport()
{
	swapchain.details.capabilities =
	    physicalDevice.getSurfaceCapabilitiesKHR(surface);

	swapchain.details.formats = physicalDevice.getSurfaceFormatsKHR(surface);

	auto formatCnt = swapchain.details.formats.size();
	printf("found %lu surface formats\n", formatCnt);

	swapchain.details.presentModes =
	    physicalDevice.getSurfacePresentModesKHR(surface);

	auto presentCnt = swapchain.details.presentModes.size();
	printf("found %lu presentModes\n", presentCnt);

	return presentCnt > 0 && formatCnt > 0;
}

void Device::enableExtension(std::vector<const char *> &extensions,
                             const char *               extname)
{
	String extnamestr(extname);
	if (deviceExtensions.contains(extnamestr) ||
	    instanceExtensions.contains(extnamestr)) {
		extensions.push_back(extname);
	}
}

void Device::setupDevice()
{
	std::vector<vk::PhysicalDevice> devices =
	    instance->enumeratePhysicalDevices();

	if (devices.empty()) {
		throw std::runtime_error("No GPU with Vulkan support available\n");
	}

	printf("found %lu device(s)\n", devices.size());

	// only try to find another device if default one is not suitable
	if (!isDeviceSuitable(devices[defaultDeviceIdx])) {
		for (auto &device : devices) {
			if (isDeviceSuitable(device)) {
				physicalDevice = device;
				break;
			}
		}
	} else {
		physicalDevice = devices[defaultDeviceIdx];
	}
	queueFamily = findSuitableQueueFamily();

	vk::DeviceQueueCreateInfo queueCreateInfo = {};
	float                     queuePriority   = 1.0f;
	queueCreateInfo.setQueueFamilyIndex(queueFamily)
	    .setQueueCount(1)
	    .setPQueuePriorities(&queuePriority);

	vk::PhysicalDeviceFeatures deviceFeatures = {};
	deviceFeatures.multiDrawIndirect          = VK_TRUE;
	deviceFeatures.fragmentStoresAndAtomics   = VK_TRUE;
	deviceFeatures.fillModeNonSolid           = VK_TRUE;
	deviceFeatures.shaderFloat64              = VK_TRUE;

	findSupportedDeviceExtensions(deviceExtensions, physicalDevice);
	std::vector<const char *> enabledDeviceExtensions;
	enableExtension(enabledDeviceExtensions, "VK_KHR_swapchain");
	enableExtension(enabledDeviceExtensions, "VK_NV_ray_tracing");
	enableExtension(enabledDeviceExtensions, "VK_KHR_shader_draw_parameters");
	enableExtension(enabledDeviceExtensions, "VK_KHR_get_memory_requirements2");
	vk::DeviceCreateInfo createInfo = {};

	createInfo.setPQueueCreateInfos(&queueCreateInfo);
	createInfo.setQueueCreateInfoCount(1);

	createInfo.setPEnabledFeatures(&deviceFeatures);

	createInfo.enabledExtensionCount   = uint32_t(enabledDeviceExtensions.size());
	createInfo.ppEnabledExtensionNames = enabledDeviceExtensions.data();

	createInfo.enabledLayerCount   = static_cast<uint32_t>(layers.size());
	createInfo.ppEnabledLayerNames = layers.data();

	dev = physicalDevice.createDeviceUnique(createInfo);
	graphicsQueue = dev->getQueue(defaultDeviceIdx, 0);
	presentQueue  = graphicsQueue;
}

void Device::reset()
{
	dev->waitIdle();
	swapchain.reset();

	commandPool.reset();
	imageAvailableSemaphore.clear();
	renderFinishedSemaphore.clear();
	inFlightFences.clear();
}

void Device::resize()
{
	dev->waitIdle();
	swapchain.reset();

	swapchain.setup(*this);
}

void Device::setupDescriptorPool()
{
	std::vector<vk::DescriptorPoolSize> poolSize;
	if (uboDescriptorCnt > 0) {
		poolSize.emplace_back();
	    poolSize.back()
	        .setType(vk::DescriptorType::eUniformBuffer)
	        .setDescriptorCount(
	            uint32_t(uboDescriptorCnt * swapchain.images.size()));
    }

	if (storageBufferDescriptorCnt > 0) {
		poolSize.emplace_back();
		poolSize.back()
		    .setType(vk::DescriptorType::eStorageBuffer)
		    .setDescriptorCount(
		        uint32_t(storageBufferDescriptorCnt * swapchain.images.size()));
	}

	if (accelerationStructureDescriptorCnt > 0) {
		poolSize.emplace_back();
	    poolSize.back()
	        .setType(vk::DescriptorType::eAccelerationStructureNV)
	        .setDescriptorCount(
	            uint32_t(accelerationStructureDescriptorCnt * swapchain.images.size()));
    }

	if (combinedImageSamplerDescriptorCnt > 0) {
		poolSize.emplace_back();
		poolSize.back()
		    .setType(vk::DescriptorType::eCombinedImageSampler)
		    .setDescriptorCount(uint32_t(combinedImageSamplerDescriptorCnt *
		                                 swapchain.images.size()));
	}
	if (storageImageDescriptorCnt > 0) {
		poolSize.emplace_back();
		poolSize.back()
		    .setType(vk::DescriptorType::eStorageImage)
		    .setDescriptorCount(
		        uint32_t(storageImageDescriptorCnt * swapchain.images.size()));
	}

	vk::DescriptorPoolCreateInfo poolInfo;
	if (!poolSize.empty()) {
		poolInfo.setPoolSizeCount(poolSize.size()).setPPoolSizes(poolSize.data());
		poolInfo.setMaxSets(swapchain.images.size() * descriptorSetCnt);
		descriptorPool = dev->createDescriptorPoolUnique(poolInfo);
	}
}

void Device::setDepthImageLayoutTransition(vk::CommandBuffer cmd,
                                           vk::Image         image,
                                           vk::ImageLayout   oldLayout,
                                           vk::ImageLayout   newLayout)
{
	vk::ImageMemoryBarrier barrier;
	barrier.setOldLayout(oldLayout)
	    .setNewLayout(newLayout)
	    .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setImage(image)
	    .setSubresourceRange({vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1})
	    .setDstAccessMask(vk::AccessFlagBits::eDepthStencilAttachmentRead |
	                      vk::AccessFlagBits::eDepthStencilAttachmentWrite);
	cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
	                    vk::PipelineStageFlagBits::eEarlyFragmentTests,
	                    {},
	                    {},
	                    {},
	                    {barrier});
}

void Device::setColorImageLayoutTransition(vk::CommandBuffer cmd,
                                           vk::Image         image,
                                           uint32_t          levels,
                                           vk::ImageLayout   oldLayout,
                                           vk::ImageLayout   newLayout)
{
	vk::ImageMemoryBarrier barrier;
	barrier.setOldLayout(oldLayout)
	    .setNewLayout(newLayout)
	    .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setImage(image)
	    .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, levels, 0, 1})
	    .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
	                      vk::AccessFlagBits::eColorAttachmentWrite);
	cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
	                    vk::PipelineStageFlagBits::eColorAttachmentOutput,
	                    {},
	                    {},
	                    {},
	                    {barrier});
}

void Device::copyBuffer(vk::CommandBuffer cmd,
                        BufferRef         srcBuffer,
                        BufferRef         dstBuffer)
{
	vk::BufferCopy copyRegion;
	vk::DeviceSize size = std::min(srcBuffer.size, dstBuffer.size);
	copyRegion.setSize(size);
	assert(srcBuffer.vkbuffer);
	assert(dstBuffer.vkbuffer);
	cmd.copyBuffer(srcBuffer.vkbuffer, dstBuffer.vkbuffer, 1, &copyRegion);
}

void Device::copyBufferToImage(vk::CommandBuffer                cmd,
                               vk::Buffer                       buffer,
                               vk::Image                        image,
                               std::vector<vk::BufferImageCopy> copyRegions)
{
	cmd.copyBufferToImage(buffer,
	                      image,
	                      vk::ImageLayout::eTransferDstOptimal,
	                      copyRegions.size(),
	                      copyRegions.data());
}

void Device::setupCommandPool()
{
	vk::CommandPoolCreateInfo poolInfo;
	poolInfo.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
	.setQueueFamilyIndex(queueFamily);
	commandPool = dev->createCommandPoolUnique(poolInfo);
}

void Device::createSyncObjects()
{
	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		imageAvailableSemaphore.push_back(
		    dev->createSemaphoreUnique({}));
		renderFinishedSemaphore.push_back(
		    dev->createSemaphoreUnique({}));
		inFlightFences.push_back(dev->createFenceUnique(
		    {vk::FenceCreateFlagBits::eSignaled}));
	}
}

void Device::waitForLastFrame()
{
	dev->waitForFences({*inFlightFences[currentFrame]}, VK_TRUE, ~0ul);
	dev->resetFences({*inFlightFences[currentFrame]});
}

uint32_t Device::prepareDraw()
{
	auto imageIndex =
	    dev->acquireNextImageKHR(*swapchain.swapchain,
	                             ~0u,
	                             *imageAvailableSemaphore[currentFrame],
	                             nullptr);

	nextImage = imageIndex.value;

	return imageIndex.value;
}

void Device::submitDraw(vk::SubmitInfo submitInfo)
{
	graphicsQueue.submit({submitInfo}, *inFlightFences[currentFrame]);

}

void Device::present(uint32_t imageIndex)
{
	vk::PresentInfoKHR presentInfo;
	presentInfo.setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&(*renderFinishedSemaphore[currentFrame]))
	    .setSwapchainCount(1)
	    .setPSwapchains(&(*swapchain.swapchain))
	    .setPImageIndices(&imageIndex);

	try {
		presentQueue.presentKHR(presentInfo);
		vkQueueWaitIdle((VkQueue)presentQueue);
		// presentQueue.waitIdle();
	} catch (vk::OutOfDateKHRError &e) {
		resize();
		throw e;
	}

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

