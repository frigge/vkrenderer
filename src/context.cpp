#include <vulkan/vulkan_core.h>
#include <string>
#include <fstream>

#include "glm_include.h"

#define DEFINE_DBNL
#include "debug_helper.h"

#define DEBUG_LEVEL VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT

#ifdef __APPLE__
#define VKAPIVERSION VK_API_VERSION_1_0
#else
#define VKAPIVERSION VK_API_VERSION_1_2
#endif

#include "context.h"

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

void printQueueFamilyFlags(VkQueueFamilyProperties properties)
{
	if (properties.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
		printf("Graphics, ");
	}
	if (properties.queueFlags & VK_QUEUE_COMPUTE_BIT) {
		printf("Compute, ");
	}
	if (properties.queueFlags & VK_QUEUE_TRANSFER_BIT) {
		printf("Transfer, ");
	}
	if (properties.queueFlags & VK_QUEUE_PROTECTED_BIT) {
		printf("Protected, ");
	}
	if (properties.queueFlags & VK_QUEUE_SPARSE_BINDING_BIT) {
		printf("SparseBinding\n");
	}
}

uint32_t findSuitableQueueFamily(vk::PhysicalDevice physicalDevice)
{
	Array<VkQueueFamilyProperties> queueFamilies;
	uint32_t queueFamilyCnt;
	vkGetPhysicalDeviceQueueFamilyProperties(
	    (VkPhysicalDevice)physicalDevice, &queueFamilyCnt, nullptr);
	queueFamilies.resize(queueFamilyCnt);
	vkGetPhysicalDeviceQueueFamilyProperties((VkPhysicalDevice)physicalDevice,
	                                         &queueFamilyCnt,
	                                         queueFamilies.begin());

	printf("found %lu QueueFamilies\n", queueFamilies.size());
	uint32_t bestFamily = ~0u;
	VkFlags fittingFamily = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT |
							 VK_QUEUE_TRANSFER_BIT;
	for (uint32_t i = 0; i < queueFamilies.size(); ++i) {
		auto fam = queueFamilies[i];
		printf("Queue Family %i: ", i);
		printQueueFamilyFlags(fam);
		if ((fam.queueFlags & fittingFamily) == fittingFamily) {
			printf("it fits\n");
			bestFamily = i;
		}
	}
	if (bestFamily == ~0u) {
		fprintf(stderr, "could not find suitable queue family\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	printf("found fitting queue family %i\n", bestFamily);
	
	return bestFamily;
}

vk::PhysicalDevice findPhysicalDevice(
    vk::Instance instance, vk::PhysicalDeviceFeatures wantedDeviceFeatures)
{
	std::vector<vk::PhysicalDevice> devices =
	    instance.enumeratePhysicalDevices();

	if (devices.empty()) {
		fprintf(stderr, "No GPU with Vulkan support available\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	printf("found %zu device(s)\n", devices.size());

	vk::PhysicalDevice physicalDevice = devices[0];

    for(auto device : devices) { // Try to default to discrete GPU if possible.
        if(device.getProperties().deviceType == vk::PhysicalDeviceType::eDiscreteGpu) {
            physicalDevice = device;
        }
    }

	vk::PhysicalDeviceProperties deviceProperties;
	if (!isDeviceSuitable(
	        physicalDevice, wantedDeviceFeatures, &deviceProperties)) {
		physicalDevice = nullptr;
		for (auto &device : devices) {
			if (isDeviceSuitable(
			        device, wantedDeviceFeatures, &deviceProperties)) {
				physicalDevice = device;
				break;
			}
		}
	}

	if (!physicalDevice) {
		printf("ERROR: could not find a suitable physical device\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	printf("Found device: %s\n", &deviceProperties.deviceName[0]);

	return physicalDevice;
}

namespace
{
void findSupportedInstanceExtensions(hashset<String> &extensions)
{
	auto properties = vk::enumerateInstanceExtensionProperties();
	for (auto &prop : properties.value) {
		#if VK_HEADER_VERSION <= 135
		extensions.insert(prop.extensionName);
		#else
		extensions.insert(prop.extensionName.data());
		#endif
	}
}

void enableInstanceExtension(const hashset<String> supportedInstanceExtensions,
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

	enableInstanceExtension(supportedInstanceExtensions,
	                        enabledInstanceExtensions,
	                        "VK_EXT_debug_utils");
#endif

	//Example
	enableInstanceExtension(supportedInstanceExtensions,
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
	// return vk::createInstance(instanceCreateInfo);
	VkInstance instance;
	vkCreateInstance((VkInstanceCreateInfo*)&instanceCreateInfo, nullptr, &instance);
	return (vk::Instance)instance;
}
}  // namespace

void enableDeviceExtension(const hashset<String> supportedDeviceExtensions,
                           Array<const char *> & extensions,
                           const char *          extname)
{
	String extnamestr(extname);
	if (supportedDeviceExtensions.contains(extnamestr)) {
		extensions.add(extname);
	}
}

void findSupportedDeviceExtensions(hashset<String> &   extensions,
                                   vk::PhysicalDevice physicalDevice)
{
	auto properties = physicalDevice.enumerateDeviceExtensionProperties();
	for (auto &prop : properties.value) {
		#if VK_HEADER_VERSION <= 135
		extensions.insert(prop.extensionName);
		#else
		extensions.insert(prop.extensionName.data());
		#endif
	}
}

bool isDeviceSuitable(
    vk::PhysicalDevice               device,
    const vk::PhysicalDeviceFeatures wantedDeviceFeatures,
    vk::PhysicalDeviceProperties *   properties)
{
	*properties = device.getProperties();
	vk::PhysicalDeviceFeatures   deviceFeatures = device.getFeatures();

	if (wantedDeviceFeatures.robustBufferAccess &&
	    !deviceFeatures.robustBufferAccess)
		return false;
	if (wantedDeviceFeatures.fullDrawIndexUint32 &&
	    !deviceFeatures.fullDrawIndexUint32)
		return false;
	if (wantedDeviceFeatures.imageCubeArray && !deviceFeatures.imageCubeArray)
		return false;
	if (wantedDeviceFeatures.independentBlend &&
	    !deviceFeatures.independentBlend)
		return false;
	if (wantedDeviceFeatures.geometryShader && !deviceFeatures.geometryShader)
		return false;
	if (wantedDeviceFeatures.tessellationShader &&
	    !deviceFeatures.tessellationShader)
		return false;
	if (wantedDeviceFeatures.sampleRateShading &&
	    !deviceFeatures.sampleRateShading)
		return false;
	if (wantedDeviceFeatures.dualSrcBlend && !deviceFeatures.dualSrcBlend)
		return false;
	if (wantedDeviceFeatures.logicOp && !deviceFeatures.logicOp) return false;
	if (wantedDeviceFeatures.multiDrawIndirect &&
	    !deviceFeatures.multiDrawIndirect)
		return false;
	if (wantedDeviceFeatures.drawIndirectFirstInstance &&
	    !deviceFeatures.drawIndirectFirstInstance)
		return false;
	if (wantedDeviceFeatures.depthClamp && !deviceFeatures.depthClamp)
		return false;
	if (wantedDeviceFeatures.depthBiasClamp && !deviceFeatures.depthBiasClamp)
		return false;
	if (wantedDeviceFeatures.fillModeNonSolid &&
	    !deviceFeatures.fillModeNonSolid)
		return false;
	if (wantedDeviceFeatures.depthBounds && !deviceFeatures.depthBounds)
		return false;
	if (wantedDeviceFeatures.wideLines && !deviceFeatures.wideLines)
		return false;
	if (wantedDeviceFeatures.largePoints && !deviceFeatures.largePoints)
		return false;
	if (wantedDeviceFeatures.alphaToOne && !deviceFeatures.alphaToOne)
		return false;
	if (wantedDeviceFeatures.multiViewport && !deviceFeatures.multiViewport)
		return false;
	if (wantedDeviceFeatures.samplerAnisotropy &&
	    !deviceFeatures.samplerAnisotropy)
		return false;
	if (wantedDeviceFeatures.textureCompressionETC2 &&
	    !deviceFeatures.textureCompressionETC2)
		return false;
	if (wantedDeviceFeatures.textureCompressionASTC_LDR &&
	    !deviceFeatures.textureCompressionASTC_LDR)
		return false;
	if (wantedDeviceFeatures.textureCompressionBC &&
	    !deviceFeatures.textureCompressionBC)
		return false;
	if (wantedDeviceFeatures.occlusionQueryPrecise &&
	    !deviceFeatures.occlusionQueryPrecise)
		return false;
	if (wantedDeviceFeatures.pipelineStatisticsQuery &&
	    !deviceFeatures.pipelineStatisticsQuery)
		return false;
	if (wantedDeviceFeatures.vertexPipelineStoresAndAtomics &&
	    !deviceFeatures.vertexPipelineStoresAndAtomics)
		return false;
	if (wantedDeviceFeatures.fragmentStoresAndAtomics &&
	    !deviceFeatures.fragmentStoresAndAtomics)
		return false;
	if (wantedDeviceFeatures.shaderTessellationAndGeometryPointSize &&
	    !deviceFeatures.shaderTessellationAndGeometryPointSize)
		return false;
	if (wantedDeviceFeatures.shaderImageGatherExtended &&
	    !deviceFeatures.shaderImageGatherExtended)
		return false;
	if (wantedDeviceFeatures.shaderStorageImageExtendedFormats &&
	    !deviceFeatures.shaderStorageImageExtendedFormats)
		return false;
	if (wantedDeviceFeatures.shaderStorageImageMultisample &&
	    !deviceFeatures.shaderStorageImageMultisample)
		return false;
	if (wantedDeviceFeatures.shaderStorageImageReadWithoutFormat &&
	    !deviceFeatures.shaderStorageImageReadWithoutFormat)
		return false;
	if (wantedDeviceFeatures.shaderStorageImageWriteWithoutFormat &&
	    !deviceFeatures.shaderStorageImageWriteWithoutFormat)
		return false;
	if (wantedDeviceFeatures.shaderUniformBufferArrayDynamicIndexing &&
	    !deviceFeatures.shaderUniformBufferArrayDynamicIndexing)
		return false;
	if (wantedDeviceFeatures.shaderSampledImageArrayDynamicIndexing &&
	    !deviceFeatures.shaderSampledImageArrayDynamicIndexing)
		return false;
	if (wantedDeviceFeatures.shaderStorageBufferArrayDynamicIndexing &&
	    !deviceFeatures.shaderStorageBufferArrayDynamicIndexing)
		return false;
	if (wantedDeviceFeatures.shaderStorageImageArrayDynamicIndexing &&
	    !deviceFeatures.shaderStorageImageArrayDynamicIndexing)
		return false;
	if (wantedDeviceFeatures.shaderClipDistance &&
	    !deviceFeatures.shaderClipDistance)
		return false;
	if (wantedDeviceFeatures.shaderCullDistance &&
	    !deviceFeatures.shaderCullDistance)
		return false;
	if (wantedDeviceFeatures.shaderFloat64 && !deviceFeatures.shaderFloat64)
		return false;
	if (wantedDeviceFeatures.shaderInt64 && !deviceFeatures.shaderInt64)
		return false;
	if (wantedDeviceFeatures.shaderInt16 && !deviceFeatures.shaderInt16)
		return false;
	if (wantedDeviceFeatures.shaderResourceResidency &&
	    !deviceFeatures.shaderResourceResidency)
		return false;
	if (wantedDeviceFeatures.shaderResourceMinLod &&
	    !deviceFeatures.shaderResourceMinLod)
		return false;
	if (wantedDeviceFeatures.sparseBinding && !deviceFeatures.sparseBinding)
		return false;
	if (wantedDeviceFeatures.sparseResidencyBuffer &&
	    !deviceFeatures.sparseResidencyBuffer)
		return false;
	if (wantedDeviceFeatures.sparseResidencyImage2D &&
	    !deviceFeatures.sparseResidencyImage2D)
		return false;
	if (wantedDeviceFeatures.sparseResidencyImage3D &&
	    !deviceFeatures.sparseResidencyImage3D)
		return false;
	if (wantedDeviceFeatures.sparseResidency2Samples &&
	    !deviceFeatures.sparseResidency2Samples)
		return false;
	if (wantedDeviceFeatures.sparseResidency4Samples &&
	    !deviceFeatures.sparseResidency4Samples)
		return false;
	if (wantedDeviceFeatures.sparseResidency8Samples &&
	    !deviceFeatures.sparseResidency8Samples)
		return false;
	if (wantedDeviceFeatures.sparseResidency16Samples &&
	    !deviceFeatures.sparseResidency16Samples)
		return false;
	if (wantedDeviceFeatures.sparseResidencyAliased &&
	    !deviceFeatures.sparseResidencyAliased)
		return false;
	if (wantedDeviceFeatures.variableMultisampleRate &&
	    !deviceFeatures.variableMultisampleRate)
		return false;
	if (wantedDeviceFeatures.inheritedQueries &&
	    !deviceFeatures.inheritedQueries)
		return false;

	return true;
}

uint32_t findSuitableQueueFamily(vk::PhysicalDevice physicalDevice);

VKAPI_ATTR VkBool32 VKAPI_CALL Device::debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT             messageType,
    const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
    void *                                      pUserData)
{
#ifdef DEBUG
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

	for (int i = 0; i < pCallbackData->objectCount; ++i) {
		auto *device = (Device*)pUserData;
		const char *objName = pCallbackData->pObjects[i].pObjectName;
		if (!objName) continue;
		if (!device->validation_errors.contains(objName)) {
			device->validation_errors.insert(objName, {});
		}
		device->validation_errors[objName].insert(pCallbackData->pMessage);
	}

	if (messageSeverity >= DEBUG_LEVEL) {
			String message;
			message.resize(1024);
			message.format("[%s (%s)]: %s\n",
				   typeString,
				   pCallbackData->pMessageIdName,
				   pCallbackData->pMessage);
			printf("%s\n", message.begin());
		    std::ofstream log("log", std::ios::out | std::ios::app);
			log.write(message.begin(), message.size());
	}
#endif
	return VK_FALSE;
}

Device::Device(const char **extensions, const size_t extensionCount) :
    defaultDeviceIdx(0)
{
	appInfo.setPApplicationName("mtstudio")
	    .setPEngineName("mtstudio")
	    .setApiVersion(VKAPIVERSION);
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
	vkDestroyCommandPool((VkDevice)dev, (VkCommandPool)commandPool, nullptr);
	reset();

#ifdef DEBUG
	instance.destroyDebugUtilsMessengerEXT(debugMessenger, nullptr, dldi);
#endif

	vmaDestroyAllocator(vma_allocator);

	vkDestroySurfaceKHR((VkInstance)instance, (VkSurfaceKHR)surface, nullptr);
	vkDestroyDescriptorPool((VkDevice)dev, (VkDescriptorPool)descriptorPool, nullptr);

	vkDestroyDevice((VkDevice)dev, nullptr);
	vkDestroyInstance((VkInstance)instance, nullptr);
}

void Device::setupDevice()
{
	vk::PhysicalDeviceFeatures wantedDeviceFeatures = {};

	wantedDeviceFeatures.multiDrawIndirect              = VK_TRUE;
	wantedDeviceFeatures.vertexPipelineStoresAndAtomics = VK_TRUE;
	wantedDeviceFeatures.fragmentStoresAndAtomics       = VK_TRUE;
	wantedDeviceFeatures.fillModeNonSolid               = VK_TRUE;
	wantedDeviceFeatures.independentBlend               = VK_TRUE;
	wantedDeviceFeatures.multiViewport                  = VK_TRUE;

	//MoltonVK neither supports double nor geometry shaders
	#ifndef __APPLE__
	wantedDeviceFeatures.shaderFloat64                  = VK_TRUE;
	wantedDeviceFeatures.geometryShader                 = VK_TRUE;
	#endif

	physicalDevice = findPhysicalDevice(instance, wantedDeviceFeatures);
	queueFamily    = findSuitableQueueFamily(physicalDevice);

	formatProperties.insert(
	    VK_FORMAT_R8G8B8A8_UNORM,
	    physicalDevice.getFormatProperties(vk::Format::eR8G8B8A8Unorm));
	formatProperties.insert(
	    VK_FORMAT_R16G16B16A16_UNORM,
	    physicalDevice.getFormatProperties(vk::Format::eR16G16B16A16Unorm));
	formatProperties.insert(
	    VK_FORMAT_R16_UNORM,
	    physicalDevice.getFormatProperties(vk::Format::eR16Unorm));
	formatProperties.insert(
	    VK_FORMAT_R8_UNORM,
	    physicalDevice.getFormatProperties(vk::Format::eR8Unorm));
	formatProperties.insert(
	    VK_FORMAT_R8G8B8A8_UNORM,
	    physicalDevice.getFormatProperties(vk::Format::eR8G8B8A8Unorm));
	formatProperties.insert(
	    VK_FORMAT_R16_UINT,
	    physicalDevice.getFormatProperties(vk::Format::eR16Uint));
	formatProperties.insert(
	    VK_FORMAT_R16_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eR16Sfloat));
	formatProperties.insert(
	    VK_FORMAT_R16G16B16A16_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eR16G16B16A16Sfloat));
	formatProperties.insert(
	    VK_FORMAT_R32_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eR32Sfloat));
	formatProperties.insert(
	    VK_FORMAT_D32_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eD32Sfloat));
	formatProperties.insert(
	    VK_FORMAT_R32G32_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eR32G32Sfloat));
	formatProperties.insert(
	    VK_FORMAT_R32G32B32_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eR32G32B32Sfloat));
	formatProperties.insert(
	    VK_FORMAT_R32G32B32A32_SFLOAT,
	    physicalDevice.getFormatProperties(vk::Format::eR32G32B32A32Sfloat));

	vk::DeviceQueueCreateInfo queueCreateInfo = {};
	float                     queuePriority   = 1.0f;

	queueCreateInfo.setQueueFamilyIndex(queueFamily)
	    .setQueueCount(1)
	    .setPQueuePriorities(&queuePriority);

	findSupportedDeviceExtensions(supportedDeviceExtensions, physicalDevice);
	Array<const char *> enabledDeviceExtensions;
	enableDeviceExtension(supportedDeviceExtensions, enabledDeviceExtensions, "VK_KHR_swapchain");
	enableDeviceExtension(supportedDeviceExtensions, enabledDeviceExtensions, "VK_NV_ray_tracing");
	enableDeviceExtension(supportedDeviceExtensions, enabledDeviceExtensions, "VK_KHR_shader_draw_parameters");
	enableDeviceExtension(supportedDeviceExtensions, enabledDeviceExtensions, "VK_KHR_get_memory_requirements2");
	enableDeviceExtension(supportedDeviceExtensions, enabledDeviceExtensions, "VK_NV_mesh_shader");

	vk::DeviceCreateInfo createInfo = {};
	// TODO find a cleaner way to enable feature extensions, possibly expand isDeviceSuitable() ?
	auto features =
	    physicalDevice
	        .getFeatures2<vk::PhysicalDeviceFeatures2,
	                      vk::PhysicalDeviceBufferDeviceAddressFeatures,
	                      vk::PhysicalDeviceDescriptorIndexingFeatures,
	                      vk::PhysicalDevice8BitStorageFeatures,
	                      // vk::PhysicalDevice8BitStorageFeaturesKHR,
	                      vk::PhysicalDeviceMeshShaderFeaturesNV>();

	// auto diFeatures = features.get<vk::PhysicalDeviceDescriptorIndexingFeatures>();
	// diFeatures.runtimeDescriptorArray = VK_TRUE;

	// auto daFeatures = features.get<vk::PhysicalDeviceBufferDeviceAddressFeatures>();
	// daFeatures.bufferDeviceAddress = VK_TRUE;
	// daFeatures.setPNext(&diFeatures);

	std::get<0>(features).features = wantedDeviceFeatures;
	createInfo.setPNext(&std::get<0>(features));

	createInfo.setPQueueCreateInfos(&queueCreateInfo);
	createInfo.setQueueCreateInfoCount(1);

	// createInfo.setPEnabledFeatures(&wantedDeviceFeatures);

	createInfo.enabledExtensionCount   = uint32_t(enabledDeviceExtensions.size());
	createInfo.ppEnabledExtensionNames = enabledDeviceExtensions.begin();

	createInfo.enabledLayerCount   = static_cast<uint32_t>(layers.size());
	createInfo.ppEnabledLayerNames = layers.begin();

	dev = physicalDevice.createDevice(createInfo).value;

	graphicsQueue = dev.getQueue(defaultDeviceIdx, queueFamily);
	presentQueue  = graphicsQueue;
}

void Device::initAllocator()
{
	VmaAllocatorCreateInfo allocatorInfo = {};
	allocatorInfo.physicalDevice         = physicalDevice;
	allocatorInfo.device                 = dev;
	allocatorInfo.vulkanApiVersion       = VKAPIVERSION;
	allocatorInfo.instance               = instance;
	allocatorInfo.frameInUseCount        = 2;
	allocatorInfo.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
	vmaCreateAllocator(&allocatorInfo, &vma_allocator);

	simple_allocator.device         = dev;
	simple_allocator.physicalDevice = physicalDevice;
	simple_allocator.dldi           = dldi;

	cuda_accessible_allocator.device         = dev;
	cuda_accessible_allocator.physicalDevice = physicalDevice;
	cuda_accessible_allocator.dldi           = dldi;
}

void Device::setupDebugCallback()
{
	printf("validation layers enabled, setting up debug callback\n");
	vk::DebugUtilsMessengerCreateInfoEXT createInfo;
	createInfo
	    .setMessageSeverity(vk::DebugUtilsMessageSeverityFlagBitsEXT::eVerbose |
	                        vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo |
	                        vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
	                        vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
	    .setMessageType(vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
	                    vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
	                    vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance)
	    .setPfnUserCallback(debugCallback)
		.setPUserData(this);

	debugMessenger = instance.createDebugUtilsMessengerEXT(createInfo, nullptr, dldi).value;
}

vk::PresentModeKHR Device::getPresentMode()
{
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eFifo;
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eMailbox;
	//not the best mode but works pretty much everywhere ...
	vk::PresentModeKHR bestMode = swapchain.details.presentModes[0];
	 for (const auto &mode : swapchain.details.presentModes) {
	 	if (mode == vk::PresentModeKHR::eImmediate) {
	 		bestMode = mode;
	 	}
	 }

	return bestMode;
}

vk::PhysicalDevice findPhysicalDevice(
    vk::Instance instance, vk::PhysicalDeviceFeatures wantedDeviceFeatures);



void Device::waitIdle()
{
	const char *err = nullptr;
	switch (vkDeviceWaitIdle((VkDevice)dev)) {
	case VK_ERROR_OUT_OF_HOST_MEMORY:
		err = "VK_ERROR_OUT_OF_HOST_MEMORY";
		break;
	case VK_ERROR_OUT_OF_DEVICE_MEMORY:
		err = "VK_ERROR_OUT_OF_DEVICE_MEMORY";
		break;
	case VK_ERROR_DEVICE_LOST: err = "VK_ERROR_DEVICE_LOST"; break;
	default: break;
	}

	if (err) {
		fprintf(stderr, "ERROR: %s\n", err);
		exit(EXIT_FAILURE);
	}
}

void Device::reset()
{
	waitIdle();
	swapchain.reset(*this);
}

void Device::resize()
{
	reset();
	swapchain.setup(*this);
}

bool Device::submit(const SubmissionQueueElement &element)
{
	vk::SubmitInfo         submitInfo;
	vk::PipelineStageFlags waitStages =
		vk::PipelineStageFlagBits::eBottomOfPipe;

	submitInfo.setCommandBufferCount(1)
	    .setPCommandBuffers(&element.cmd.cmd)
	    .setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&element.waitSemaphore)
	    .setPWaitDstStageMask(&waitStages)
	    .setSignalSemaphoreCount(1)
	    .setPSignalSemaphores(&element.signalSemaphore);

	return vkQueueSubmit(
	           graphicsQueue, 1, (VkSubmitInfo *)&submitInfo, element.fence) ==
	       VK_SUCCESS;
}

void Device::setupDescriptorPool()
{
	Array<vk::DescriptorPoolSize> poolSize;

	if (uboDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eUniformBuffer)
		                 .setDescriptorCount(uboDescriptorCnt));
	}

	if (storageBufferDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eStorageBuffer)
		                 .setDescriptorCount(storageBufferDescriptorCnt));
	}

	if (combinedImageSamplerDescriptorCnt > 0) {
		poolSize.add(
		    vk::DescriptorPoolSize()
		        .setType(vk::DescriptorType::eCombinedImageSampler)
		        .setDescriptorCount(combinedImageSamplerDescriptorCnt));
	}
	if (storageImageDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eStorageImage)
		                 .setDescriptorCount(storageImageDescriptorCnt));
	}

	if (accelerationStructureDescriptorCnt > 0) {
		poolSize.add(
		    vk::DescriptorPoolSize()
		        .setType(vk::DescriptorType::eAccelerationStructureNV)
		        .setDescriptorCount(accelerationStructureDescriptorCnt));
	}


	if (!poolSize.empty()) {
		vk::DescriptorPoolCreateInfo poolInfo;
		poolInfo.setPoolSizeCount(poolSize.size())
		    .setPPoolSizes(poolSize.begin());
		poolInfo.setMaxSets(swapchain.images.size() * descriptorSetCnt);
		descriptorPool = dev.createDescriptorPool(poolInfo).value;
	}
}

void Device::setupCommandPool()
{
	vk::CommandPoolCreateInfo poolInfo;
	poolInfo.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
	.setQueueFamilyIndex(queueFamily);
	commandPool = dev.createCommandPool(poolInfo).value;
}
