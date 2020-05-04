#include <string>
#include <fstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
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
		#if VK_HEADER_VERSION <= 135
		extensions.insert(prop.extensionName);
		#else
		extensions.insert(prop.extensionName.data());
		#endif
	}
}

void findSupportedInstanceExtensions(hashset<String> &extensions)
{
	auto properties = vk::enumerateInstanceExtensionProperties();
	for (auto &prop : properties) {
		#if VK_HEADER_VERSION <= 135
		extensions.insert(prop.extensionName);
		#else
		extensions.insert(prop.extensionName.data());
		#endif
	}
}

void enableExtension(const hashset<String> supportedInstanceExtensions,
                     Array<const char *> & extensions,
                     const char *          extname)
{
	String extnamestr(extname);
	if (supportedInstanceExtensions.contains(extnamestr)) { extensions.add(extname); }
}

vk::Instance create_instance(vk::ApplicationInfo & appInfo,
                             Array<const char *>   &layers,
                             const char **         defaultExtensions,
                             const size_t          extensionCount)
{
	Array<const char *> enabledInstanceExtensions;

	enabledInstanceExtensions.resize(extensionCount);
	for (uint32_t i = 0; i < extensionCount; ++i) {
		enabledInstanceExtensions[i] = defaultExtensions[i];
	}

	hashset<String>  supportedInstanceExtensions;
	findSupportedInstanceExtensions(supportedInstanceExtensions);

#ifdef DEBUG
	layers.add("VK_LAYER_KHRONOS_validation");

	enableExtension(supportedInstanceExtensions,
	                enabledInstanceExtensions,
	                "VK_EXT_debug_utils");
#endif

	//Example
	enableExtension(supportedInstanceExtensions,
	                enabledInstanceExtensions,
	                "VK_KHR_get_physical_device_properties2");

	vk::InstanceCreateInfo instanceCreateInfo = {
	    vk::InstanceCreateFlags(),
	    &appInfo,
	    uint32_t(layers.size()),  // uint32_t enabledLayerNameCount;
	    layers.begin(),           // const char* const* ppEnabledLayerNames;
	    uint32_t(enabledInstanceExtensions
	                 .size()),  // uint32_t enabledExtensionNameCount;
	    enabledInstanceExtensions
	        .begin(),  // const char* const* ppEnabledExtensionNames;
	};
	return vk::createInstance(instanceCreateInfo);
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

Device::Device(const char **extensions, const size_t extensionCount) :
    defaultDeviceIdx(0)
{
	appInfo.setPApplicationName("mtstudio")
	    .setPEngineName("mtstudio")
	    .setApiVersion(VK_API_VERSION_1_1);
	instance = create_instance(appInfo, layers, extensions, extensionCount);

	setupDevice();
	dldi.init(instance, dev);

#ifdef DEBUG
	setupDebugCallback();
#endif

	initAllocator();
	setupCommandPool();
}

Device::~Device()
{
	reset();

#ifdef DEBUG
	instance.destroyDebugUtilsMessengerEXT(debugMessenger, nullptr, dldi);
#endif

	vmaDestroyAllocator(vma_allocator);

	instance.destroySurfaceKHR(surface);
	dev.destroyDescriptorPool(descriptorPool);
	dev.destroy();
	instance.destroy();
}

void Device::init()
{
	swapchain.setup(*this);
}

void Device::initAllocator()
{
	VmaAllocatorCreateInfo allocatorInfo = {};
	allocatorInfo.physicalDevice         = physicalDevice;
	allocatorInfo.device                 = dev;
	vmaCreateAllocator(&allocatorInfo, &vma_allocator);

	simple_allocator.device         = dev;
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

	debugMessenger = instance.createDebugUtilsMessengerEXT(createInfo, nullptr, dldi);
}

bool Device::isDeviceSuitable(vk::PhysicalDevice device, vk::PhysicalDeviceProperties *properties)
{
	*properties = device.getProperties();
	vk::PhysicalDeviceFeatures   deviceFeatures = device.getFeatures();

	return deviceFeatures.geometryShader;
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

vk::PresentModeKHR Device::getPresentMode()
{
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eFifo;
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eMailbox;
	//not the best mode but works pretty much everywhere ...
	vk::PresentModeKHR bestMode = swapchain.details.presentModes[0];
	 for (const auto &mode : swapchain.details.presentModes) {
	 	if (mode == vk::PresentModeKHR::eMailbox) {
	 		bestMode = mode;
	 	}
	 }

	return bestMode;
}

void Device::enableExtension(std::vector<const char *> &extensions,
                             const char *               extname)
{
	String extnamestr(extname);
	if (deviceExtensions.contains(extnamestr)) {
		extensions.push_back(extname);
	}
}

void Device::setupDevice()
{
	std::vector<vk::PhysicalDevice> devices =
	    instance.enumeratePhysicalDevices();

	if (devices.empty()) {
		throw std::runtime_error("No GPU with Vulkan support available\n");
	}

	printf("found %lu device(s)\n", devices.size());

	physicalDevice = devices[defaultDeviceIdx];
	vk::PhysicalDeviceProperties deviceProperties;
	// only try to find another device if default one is not suitable
	if (!isDeviceSuitable(physicalDevice, &deviceProperties)) {
		physicalDevice = nullptr;
		for (auto &device : devices) {
			if (isDeviceSuitable(device, &deviceProperties)) {
				physicalDevice = device;
				break;
			}
		}
	}

	if (!physicalDevice) {
		printf("ERROR: could not find a suitable physical device\n");
		exit(EXIT_FAILURE);
	}

	printf("Found device: %s\n", deviceProperties.deviceName);

	queueFamily = findSuitableQueueFamily();

	vk::DeviceQueueCreateInfo queueCreateInfo = {};
	float                     queuePriority   = 1.0f;
	queueCreateInfo.setQueueFamilyIndex(queueFamily)
	    .setQueueCount(1)
	    .setPQueuePriorities(&queuePriority);

	vk::PhysicalDeviceFeatures deviceFeatures     = {};
	deviceFeatures.multiDrawIndirect                    = VK_TRUE;
	deviceFeatures.fragmentStoresAndAtomics             = VK_TRUE;
	deviceFeatures.fillModeNonSolid                     = VK_TRUE;
	deviceFeatures.shaderFloat64                        = VK_TRUE;
	deviceFeatures.vertexPipelineStoresAndAtomics       = VK_TRUE;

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
	createInfo.ppEnabledLayerNames = layers.begin();

	dev = physicalDevice.createDevice(createInfo);
	graphicsQueue = dev.getQueue(defaultDeviceIdx, 0);
	presentQueue  = graphicsQueue;
}

void Device::reset()
{
	dev.waitIdle();
	swapchain.reset();

	dev.destroyCommandPool(commandPool);
}

void Device::resize()
{
	dev.waitIdle();

	swapchain.reset();
	swapchain.setup(*this);
}

void Device::setupDescriptorPool()
{
	Array<vk::DescriptorPoolSize> poolSize;
	poolSize.reserve(5);

	uint32_t scImgCnt = swapchain.images.size();
	if (uboDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eUniformBuffer)
		                 .setDescriptorCount(uboDescriptorCnt * scImgCnt));
	}

	if (storageBufferDescriptorCnt > 0) {
		poolSize.add(
		    vk::DescriptorPoolSize()
		        .setType(vk::DescriptorType::eStorageBuffer)
		        .setDescriptorCount(storageBufferDescriptorCnt * scImgCnt));
	}

	if (accelerationStructureDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eAccelerationStructureNV)
		                 .setDescriptorCount(
		                     accelerationStructureDescriptorCnt * scImgCnt));
	}

	if (combinedImageSamplerDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eCombinedImageSampler)
		                 .setDescriptorCount(combinedImageSamplerDescriptorCnt *
		                                     scImgCnt));
	}
	if (storageImageDescriptorCnt > 0) {
		poolSize.add(
		    vk::DescriptorPoolSize()
		        .setType(vk::DescriptorType::eStorageImage)
		        .setDescriptorCount(storageImageDescriptorCnt * scImgCnt));
	}

	vk::DescriptorPoolCreateInfo poolInfo;
	if (!poolSize.empty()) {
		poolInfo.setPoolSizeCount(poolSize.size()).setPPoolSizes(poolSize.begin());
		poolInfo.setMaxSets(scImgCnt * descriptorSetCnt);
		descriptorPool = dev.createDescriptorPool(poolInfo);
	}
}

void Device::setupCommandPool()
{
	vk::CommandPoolCreateInfo poolInfo;
	poolInfo.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
	.setQueueFamilyIndex(queueFamily);
	commandPool = dev.createCommandPool(poolInfo);
}
