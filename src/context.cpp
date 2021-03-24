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

//@EXERCISE_FN 03
uint32_t findSuitableQueueFamily(vk::PhysicalDevice physicalDevice)
{
	//TODO get all QueueFamilyProperties from the physicalDevice and
	//find a suitable queueFamily for all our purposes (graphics,
	//compute and transfer) and return the index of the first fitting
	//one.

	//@EXERCISE delete this ==>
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
	// until here <==
	throw std::runtime_error("could not find suitable queue family");
}

//@EXERCISE_FN 03
vk::PhysicalDevice findPhysicalDevice(
    vk::Instance instance, vk::PhysicalDeviceFeatures wantedDeviceFeatures)
{
	// TODO get a list of all physical devices from the instance and
	// return one that supports all wanted features. Feel free to
	// consider any other requirements you might come up with.

	//@EXERCISE delete this ==>
	std::vector<vk::PhysicalDevice> devices =
	    instance.enumeratePhysicalDevices();

	if (devices.empty()) {
		throw std::runtime_error("No GPU with Vulkan support available\n");
	}

	printf("found %lu device(s)\n", devices.size());

	vk::PhysicalDevice physicalDevice = devices[0];
	vk::PhysicalDeviceProperties deviceProperties;
	// only try to find another device if default one is not suitable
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
	// until here <==

	return physicalDevice;
}

namespace
{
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

void enableInstanceExtension(const hashset<String> supportedInstanceExtensions,
                             Array<const char *> & extensions,
                             const char *          extname)
{
	String extnamestr(extname);
	if (supportedInstanceExtensions.contains(extnamestr)) { extensions.add(extname); }
}

vk::Instance create_instance(vk::ApplicationInfo &appInfo,
                             Array<const char *> &layers,
                             Array<String> const &instanceExtensions)
{
	Array<const char *> enabledInstanceExtensions;

	hashset<String> supportedInstanceExtensions;
	findSupportedInstanceExtensions(supportedInstanceExtensions);

	for (uint32_t i = 0; i < instanceExtensions.size(); ++i) {
		enableInstanceExtension(supportedInstanceExtensions,
		                        enabledInstanceExtensions,
		                        instanceExtensions[i].begin());
	}

#ifdef DEBUG
	layers.add("VK_LAYER_KHRONOS_validation");

	enableInstanceExtension(supportedInstanceExtensions,
	                        enabledInstanceExtensions,
	                        "VK_EXT_debug_utils");
#endif

	// Example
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
	for (auto &prop : properties) {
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

Device::Device(Array<String> const &       instanceExtensions,
               vk::PhysicalDeviceFeatures &deviceFeatures) :
    defaultDeviceIdx(0)
{
	appInfo.setPApplicationName("mtstudio")
	    .setPEngineName("mtstudio")
	    .setApiVersion(VKAPIVERSION);
	instance = create_instance(appInfo, layers, instanceExtensions);

	setupPhysicalDevice(deviceFeatures);
}

Device::~Device()
{
	vkDestroyCommandPool((VkDevice)dev, (VkCommandPool)commandPool, nullptr);
	// dev.destroyCommandPool(commandPool);
	reset();

#ifdef DEBUG
	instance.destroyDebugUtilsMessengerEXT(debugMessenger, nullptr, dldi);
#endif

	vmaDestroyAllocator(vma_allocator);

	vkDestroySurfaceKHR((VkInstance)instance, (VkSurfaceKHR)surface, nullptr);
	// instance.destroySurfaceKHR(surface);
	vkDestroyDescriptorPool((VkDevice)dev, (VkDescriptorPool)descriptorPool, nullptr);
	// dev.destroyDescriptorPool(descriptorPool);

	vkDestroyDevice((VkDevice)dev, nullptr);
	// dev.destroy();
	vkDestroyInstance((VkInstance)instance, nullptr);
	// instance.destroy();
}

void Device::finishLogicalCreation(Array<String> const& deviceExtensions, vk::PhysicalDeviceFeatures const& deviceFeatures) {
	setupDevice(deviceExtensions, deviceFeatures);
	dldi.init(instance, dev);

#ifdef DEBUG
	setupDebugCallback();
#endif

	initAllocator();
	setupCommandPool();
}

void Device::setupPhysicalDevice(
    vk::PhysicalDeviceFeatures &wantedDeviceFeatures)
{
	// TODO enable the multiDrawIndirect (remember
	// vkCmdDrawIndexedIndirect? doesn't work if the feature is not
	// enabled). The validation layers (DEBUG mode !!) might tell you
	// about other features you need to enable here as well.

	//@EXERCISE
	// delete this ==>
	wantedDeviceFeatures.multiDrawIndirect              = VK_TRUE;
	wantedDeviceFeatures.vertexPipelineStoresAndAtomics = VK_TRUE;
	//wantedDeviceFeatures.shaderFloat64                  = VK_TRUE;
	wantedDeviceFeatures.fragmentStoresAndAtomics       = VK_TRUE;
	wantedDeviceFeatures.fillModeNonSolid               = VK_TRUE;
	wantedDeviceFeatures.independentBlend               = VK_TRUE;
	wantedDeviceFeatures.multiViewport                  = VK_TRUE;
	#ifndef __APPLE__
	wantedDeviceFeatures.geometryShader                 = VK_TRUE;
	#endif
	// until here <==

	physicalDevice = findPhysicalDevice(instance, wantedDeviceFeatures);
}

//@EXERCISE_METHOD 03
void Device::setupDevice(Array<String> const &wantedDeviceExtensions,
                         vk::PhysicalDeviceFeatures const &wantedDeviceFeatures)
{
	queueFamily = findSuitableQueueFamily(physicalDevice);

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

	// TODO fill the queueCreateInfo with our found queueFamily
	//@EXERCISE delete this ==>
	queueCreateInfo.setQueueFamilyIndex(queueFamily)
	    .setQueueCount(1)
	    .setPQueuePriorities(&queuePriority);
	// until here <==

	findSupportedDeviceExtensions(supportedDeviceExtensions, physicalDevice);
	Array<const char *> enabledDeviceExtensions;
	// TODO enable the device extension for swapchains (look at the api
	// specification to find the correct name) using the familiar
	// enableExtension function
	//@EXERCISE delete this ==>
	enableDeviceExtension(
	    supportedDeviceExtensions, enabledDeviceExtensions, "VK_KHR_swapchain");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_NV_ray_tracing");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_shader_draw_parameters");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_get_memory_requirements2");

#if defined(MT_WITH_CUDA)
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_get_physical_device_properties2");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_external_memory_capabilities");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_external_memory");
#if defined(_WIN32)
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_external_memory_win32");
#endif
#endif

	for (auto curExt : wantedDeviceExtensions) {
		enableDeviceExtension(
		    supportedDeviceExtensions, enabledDeviceExtensions, curExt.begin());
	}
	// until here <==

	vk::DeviceCreateInfo createInfo = {};
	// TODO find a cleaner way to enable feature extensions, possibly expand
	// isDeviceSuitable() ?
	auto features =
	    physicalDevice
	        .getFeatures2<vk::PhysicalDeviceFeatures2,
	                      vk::PhysicalDeviceBufferDeviceAddressFeatures,
	                      vk::PhysicalDeviceDescriptorIndexingFeatures>();

	auto diFeatures =
	    features.get<vk::PhysicalDeviceDescriptorIndexingFeatures>();
	diFeatures.runtimeDescriptorArray = VK_TRUE;

	auto daFeatures =
	    features.get<vk::PhysicalDeviceBufferDeviceAddressFeatures>();
	daFeatures.bufferDeviceAddress = VK_TRUE;
	daFeatures.setPNext(&diFeatures);

	createInfo.setPNext(&daFeatures);

	// TODO fill the createInfo struct with all necessary information
	//@EXERCISE delete this ==>
	createInfo.setPQueueCreateInfos(&queueCreateInfo);
	createInfo.setQueueCreateInfoCount(1);

	createInfo.setPEnabledFeatures(&wantedDeviceFeatures);

	createInfo.enabledExtensionCount = uint32_t(enabledDeviceExtensions.size());
	createInfo.ppEnabledExtensionNames = enabledDeviceExtensions.begin();

	createInfo.enabledLayerCount   = static_cast<uint32_t>(layers.size());
	createInfo.ppEnabledLayerNames = layers.begin();
	// until here <==

	dev = physicalDevice.createDevice(createInfo);

	// we will use one queue for everything
	graphicsQueue = dev.getQueue(defaultDeviceIdx, 0);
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

	debugMessenger = instance.createDebugUtilsMessengerEXT(createInfo, nullptr, dldi);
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

void Device::reset()
{
	dev.waitIdle();
	swapchain.reset();
}

void Device::resize()
{
	reset();
	swapchain.reset();
	swapchain.setup(*this);
}

//@EXERCISE_METHOD 06
void Device::submit(const SubmissionQueueElement &element)
{
	vk::SubmitInfo         submitInfo;
	vk::PipelineStageFlags waitStages =
		vk::PipelineStageFlagBits::eBottomOfPipe;

	//TODO fill in the submitInfo and submit it to the graphicsQueue
	//@EXERCISE
	submitInfo.setCommandBufferCount(1)
	    .setPCommandBuffers(&element.cmd.cmd)
	    .setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&element.waitSemaphore)
	    .setPWaitDstStageMask(&waitStages)
	    .setSignalSemaphoreCount(1)
	    .setPSignalSemaphores(&element.signalSemaphore);

	graphicsQueue.submit({submitInfo}, element.fence);
	// <==
}

//@EXERCISE_METHOD 07
//here we setup the VkdescriptorPool. The descriptorSets are allocated
//from this pool, thus we need to make sure that the pool is large
//enough to hold all descriptors since we use just one DescriptorPool
//for all our DescriptorSets. We do this by incrementing a global
//counter for each descriptor type ("uboDescriptorCnt",
//"storageBufferDescriptorCnt", ...) each time a descriptor is added
//to any DescriptorSet.
void Device::setupDescriptorPool()
{
	//One DescriptorPoolSize per descriptor type
	Array<vk::DescriptorPoolSize> poolSize;

	//TODO if there is at least one uniform buffer descriptor, add the
	//corresponding DescriptorPoolSize to the list of poolSize. 
	//@EXERCISE
	if (uboDescriptorCnt > 0) {
		poolSize.add(vk::DescriptorPoolSize()
		                 .setType(vk::DescriptorType::eUniformBuffer)
		                 .setDescriptorCount(uboDescriptorCnt));
	}
	// <==

	//TODO repeat this for the other descriptor types that we are using
	//@EXERCISE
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
	// <==

	//example
	if (accelerationStructureDescriptorCnt > 0) {
		poolSize.add(
		    vk::DescriptorPoolSize()
		        .setType(vk::DescriptorType::eAccelerationStructureNV)
		        .setDescriptorCount(accelerationStructureDescriptorCnt));
	}


	//TODO create a DescriptorPool and store the result in the
	//descriptorPool member (lib/vkrenderer/context.h). We actually
	//need twice as many sets
	//@EXERCISE
	if (!poolSize.empty()) {
		vk::DescriptorPoolCreateInfo poolInfo;
		poolInfo.setPoolSizeCount(poolSize.size())
		    .setPPoolSizes(poolSize.begin());
		poolInfo.setMaxSets(swapchain.images.size() * descriptorSetCnt);
		descriptorPool = dev.createDescriptorPool(poolInfo);
	}
	// <==
}

//@EXERCISE_METHOD 06
void Device::setupCommandPool()
{
	//TODO create the command Pool, make sure that command buffers can
	//be reset and the correct queueFamily is set.
	//@EXERCISE
	vk::CommandPoolCreateInfo poolInfo;
	poolInfo.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
	.setQueueFamilyIndex(queueFamily);
	commandPool = dev.createCommandPool(poolInfo);
	//<==
}
