#include <vulkan/vulkan_core.h>
#include <algorithm>
#include <fstream>
#include <string>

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

void GPUQueue::submit(CommandBuffer &cmd) { cmd.submit(queue); }

void GPUQueue::submit(QueueSubmission &sub)
{
	vk::SubmitInfo         submitInfo;
	vk::PipelineStageFlags waitStages =
	    vk::PipelineStageFlagBits::eBottomOfPipe;

	submitInfo.setCommandBufferCount(1)
	    .setPCommandBuffers(&sub.cmd.cmd)
	    .setPWaitDstStageMask(&waitStages)
	    .setSignalSemaphoreCount(sub.signalSemaphores.size())
	    .setPSignalSemaphores(sub.signalSemaphores.begin());

	vkQueueSubmit(queue, 1, (VkSubmitInfo *)&submitInfo, sub.fence);
	sub.submitted = true;
}

void printQueueFamilyFlags(VkQueueFamilyProperties properties)
{
	if (properties.queueFlags & VK_QUEUE_GRAPHICS_BIT) { printf("Graphics, "); }
	if (properties.queueFlags & VK_QUEUE_COMPUTE_BIT) { printf("Compute, "); }
	if (properties.queueFlags & VK_QUEUE_TRANSFER_BIT) { printf("Transfer, "); }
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
	uint32_t                       queueFamilyCnt;
	vkGetPhysicalDeviceQueueFamilyProperties(
	    (VkPhysicalDevice)physicalDevice, &queueFamilyCnt, nullptr);
	queueFamilies.resize(queueFamilyCnt);
	vkGetPhysicalDeviceQueueFamilyProperties((VkPhysicalDevice)physicalDevice,
	                                         &queueFamilyCnt,
	                                         queueFamilies.begin());

	printf("found %lu QueueFamilies\n", queueFamilies.size());
	uint32_t bestFamily = ~0u;
	VkFlags  fittingFamily =
	    VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT;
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

vk::PhysicalDevice findPhysicalDevice(vk::Instance instance,
                                      uint32_t     preferredDeviceIdx)
{
	uint32_t physicalDeviceCount = 0;
	vkEnumeratePhysicalDevices(instance, &physicalDeviceCount, nullptr);
	Array<VkPhysicalDevice> devices;
	devices.resize(physicalDeviceCount);
	vkEnumeratePhysicalDevices(instance, &physicalDeviceCount, devices.begin());

	if (devices.empty()) {
		fprintf(stderr, "No GPU with Vulkan support available\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	printf("found %zu device(s)\n", devices.size());

	vk::PhysicalDevice physicalDevice = devices[preferredDeviceIdx];

	for (auto device :
	     devices) {  // Try to default to discrete GPU if possible.
		VkPhysicalDeviceProperties properties;
		vkGetPhysicalDeviceProperties(device, &properties);
		if (properties.deviceType ==
		    VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
			physicalDevice = device;
		}
	}

	if (!physicalDevice) {
		printf("ERROR: could not find a suitable physical device\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	printf("Found device: %s  (%p)\n",
	       &physicalDevice.getProperties().deviceName[0],
	       (void *)physicalDevice);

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
                             Array<const char *>  &extensions,
                             const char           *extname)
{
	String extnamestr(extname);
	if (supportedInstanceExtensions.contains(extnamestr)) {
		extensions.add(extname);
	}
}

vk::Instance create_instance(const Array<const char *> &layers,
                             const Array<const char *> &wanted_extensions)
{
	Array<const char *> extensions;
	hashset<String>     supportedInstanceExtensions;
	findSupportedInstanceExtensions(supportedInstanceExtensions);

#ifdef DEBUG
	enableInstanceExtension(
	    supportedInstanceExtensions, extensions, "VK_EXT_debug_utils");
#endif

	enableInstanceExtension(supportedInstanceExtensions,
	                        extensions,
	                        "VK_KHR_get_physical_device_properties2");

	for (const char *cur : wanted_extensions) {
		enableInstanceExtension(supportedInstanceExtensions, extensions, cur);
	}

	vk::ApplicationInfo appInfo;
	appInfo.setPApplicationName("mtstudio")
	    .setPEngineName("mtstudio")
	    .setApiVersion(VKAPIVERSION);
	VkInstanceCreateInfo instanceCreateInfo;
	instanceCreateInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	instanceCreateInfo.pNext = nullptr;
	instanceCreateInfo.flags = 0;
	instanceCreateInfo.pApplicationInfo        = (VkApplicationInfo *)&appInfo;
	instanceCreateInfo.enabledLayerCount       = layers.size();
	instanceCreateInfo.ppEnabledLayerNames     = layers.begin();
	instanceCreateInfo.enabledExtensionCount   = extensions.size();
	instanceCreateInfo.ppEnabledExtensionNames = extensions.begin();

	VkInstance instance;
	vkCreateInstance(&instanceCreateInfo, nullptr, &instance);
	return (vk::Instance)instance;
}
}  // namespace

void enableDeviceExtension(const hashset<String> supportedDeviceExtensions,
                           Array<const char *>  &extensions,
                           const char           *extname)
{
	String extnamestr(extname);
	if (supportedDeviceExtensions.contains(extnamestr)) {
		extensions.add(extname);
	} else {
		fprintf(stderr,
		        "WARNING: requested device extension not supported:\n\t%s\n",
		        extname);
	}
}

void findSupportedDeviceExtensions(hashset<String>   &extensions,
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

uint32_t findSuitableQueueFamily(vk::PhysicalDevice physicalDevice);

VulkanDevice::VulkanDevice(const Array<const char *> &instanceExtensions,
               uint32_t                   preferredDeviceIdx) :
    defaultDeviceIdx(preferredDeviceIdx)
{
	instance = create_instance(layers, instanceExtensions);

	physicalDevice = findPhysicalDevice(instance, defaultDeviceIdx);

	deviceProperties = physicalDevice.getProperties();
}

VulkanDevice::~VulkanDevice()
{
	vkDestroyCommandPool((VkDevice)dev, (VkCommandPool)commandPool, nullptr);
	for (auto &swapchain : swapchains) { swapchain.destroy(); }
	reset();

	vmaDestroyAllocator(vma_allocator);

	for (uint32_t i = surfaces.size() - 1; i >= 0; ++i) {
		vk::SurfaceKHR &surface = surfaces[i];
		vkDestroySurfaceKHR(
		    (VkInstance)instance, (VkSurfaceKHR)surface, nullptr);
		surfaces.remove(i);
	}
	vkDestroyDescriptorPool(
	    (VkDevice)dev, (VkDescriptorPool)descriptorPool, nullptr);

	vkDestroyDevice((VkDevice)dev, nullptr);
	vkDestroyInstance((VkInstance)instance, nullptr);
}

void VulkanDevice::finishLogicalCreation(const Array<const char *> &deviceExtensions)
{
	setupDevice(deviceExtensions);
	dldi.init(instance, dev);
	initAllocator();
	setupCommandPool();
}

void VulkanDevice::setupDevice(const Array<const char *> &wantedDeviceExtensions)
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

	queueCreateInfo.setQueueFamilyIndex(queueFamily)
	    .setQueueCount(1)
	    .setPQueuePriorities(&queuePriority);

	findSupportedDeviceExtensions(supportedDeviceExtensions, physicalDevice);
	Array<const char *> enabledDeviceExtensions;
	enableDeviceExtension(
	    supportedDeviceExtensions, enabledDeviceExtensions, "VK_KHR_swapchain");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_ray_tracing_pipeline");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_acceleration_structure");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_deferred_host_operations");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_shader_draw_parameters");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_get_memory_requirements2");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_EXT_mesh_shader");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_EXT_shader_atomic_float");
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_fragment_shading_rate");
#if defined(MT_WITH_CUDA) || defined(MT_WITH_ROCM)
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
#else
	enableDeviceExtension(supportedDeviceExtensions,
	                      enabledDeviceExtensions,
	                      "VK_KHR_external_memory_fd");
#endif
#endif

	for (const String &curExt : wantedDeviceExtensions) {
		enableDeviceExtension(
		    supportedDeviceExtensions, enabledDeviceExtensions, curExt.begin());
	}

	vk::DeviceCreateInfo createInfo = {};

	VkPhysicalDeviceFeatures2 features2 = {};
	features2.sType   = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
	VkBaseOutStructure *last = (VkBaseOutStructure *)&features2;

	VkPhysicalDeviceBufferDeviceAddressFeatures bufferaddr = {};
	bufferaddr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
	last->pNext      = (VkBaseOutStructure *)&bufferaddr;
	last             = last->pNext;

	VkPhysicalDeviceDescriptorIndexingFeatures descindexing = {};
	descindexing.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
	last->pNext        = (VkBaseOutStructure *)&descindexing;
	last               = last->pNext;

	VkPhysicalDevice8BitStorageFeatures bitstorage = {};
	bitstorage.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_8BIT_STORAGE_FEATURES;
	last->pNext      = (VkBaseOutStructure *)&bitstorage;
	last             = last->pNext;

	VkPhysicalDeviceAccelerationStructureFeaturesKHR accelStruct = {};
	accelStruct.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
	last->pNext       = (VkBaseOutStructure *)&accelStruct;
	last              = last->pNext;

	VkPhysicalDeviceMeshShaderFeaturesEXT meshShader = {};
	meshShader.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT;
	last->pNext      = (VkBaseOutStructure *)&meshShader;
	last             = last->pNext;

	VkPhysicalDeviceNestedCommandBufferFeaturesEXT nestedCommandBuffer = {};
	nestedCommandBuffer.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_NESTED_COMMAND_BUFFER_FEATURES_EXT;
	last->pNext               = (VkBaseOutStructure *)&nestedCommandBuffer;
	last                      = last->pNext;

	VkPhysicalDevice16BitStorageFeatures device16bitStorage = {};
	device16bitStorage.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES;
	last->pNext              = (VkBaseOutStructure *)&device16bitStorage;
	last                     = last->pNext;

	VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomicFloat = {};
	atomicFloat.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
	last->pNext       = (VkBaseOutStructure *)&atomicFloat;
	last              = last->pNext;

	VkPhysicalDeviceMultiviewFeaturesKHR multiView = {};
	multiView.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES_KHR;
	last->pNext     = (VkBaseOutStructure *)&multiView;
	last            = last->pNext;

	VkPhysicalDeviceFragmentShadingRateFeaturesKHR fragShadingRate = {};
	fragShadingRate.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR;
	last->pNext           = (VkBaseOutStructure *)&fragShadingRate;
	last                  = last->pNext;

	VkPhysicalDeviceRayTracingPipelineFeaturesKHR raytracingPipeline = {};
	raytracingPipeline.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
	last->pNext              = (VkBaseOutStructure *)&raytracingPipeline;
	last                     = last->pNext;

	// just enable everything
	vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);
	createInfo.setPNext(&features2);

	// auto features =
	//     physicalDevice
	//         .getFeatures2<vk::PhysicalDeviceFeatures2,
	//                       vk::PhysicalDeviceBufferDeviceAddressFeatures,
	//                       vk::PhysicalDeviceDescriptorIndexingFeatures,
	//                       vk::PhysicalDevice8BitStorageFeatures,
	//                       vk::PhysicalDeviceAccelerationStructureFeaturesKHR,
	//                       // vk::PhysicalDevice8BitStorageFeaturesKHR,
	//                       vk::PhysicalDeviceMeshShaderFeaturesKHR>();
	//
	// std::get<0>(features).features = physicalDevice.getFeatures();
	// createInfo.setPNext(&std::get<0>(features));

	createInfo.setPQueueCreateInfos(&queueCreateInfo);
	createInfo.setQueueCreateInfoCount(1);

	if (!enabledDeviceExtensions.empty()) {
		createInfo.enabledExtensionCount =
		    uint32_t(enabledDeviceExtensions.size());
		createInfo.ppEnabledExtensionNames = enabledDeviceExtensions.begin();
	}

	if (!layers.empty()) {
		createInfo.enabledLayerCount   = uint32_t(layers.size());
		createInfo.ppEnabledLayerNames = layers.begin();
	}

	auto res = vkCreateDevice((VkPhysicalDevice)physicalDevice,
	                          (VkDeviceCreateInfo *)&createInfo,
	                          nullptr,
	                          (VkDevice *)&dev);
	// dev = physicalDevice.createDevice(createInfo).value;

	queue.queue = dev.getQueue(0, queueFamily);
}

void VulkanDevice::initAllocator()
{
	VmaAllocatorCreateInfo allocatorInfo = {};
	allocatorInfo.physicalDevice         = physicalDevice;
	allocatorInfo.device                 = dev;
	allocatorInfo.vulkanApiVersion       = VKAPIVERSION;
	allocatorInfo.instance               = instance;
	// allocatorInfo.frameInUseCount        = 2;
	// allocatorInfo.min
	allocatorInfo.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
	vmaCreateAllocator(&allocatorInfo, &vma_allocator);

	simple_allocator.device         = dev;
	simple_allocator.physicalDevice = physicalDevice;
	simple_allocator.dldi           = dldi;

	cuda_accessible_allocator.device         = dev;
	cuda_accessible_allocator.physicalDevice = physicalDevice;
	cuda_accessible_allocator.dldi           = dldi;
}

vk::PhysicalDevice findPhysicalDevice(vk::Instance instance,
                                      uint32_t     preferredDeviceIdx);

void VulkanDevice::waitIdle() const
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
		assert(false);
		exit(EXIT_FAILURE);
	}
}

void VulkanDevice::reset()
{
	waitIdle();
	for (auto &swapchain : swapchains) { swapchain.reset(); }
}

void VulkanDevice::submit(QueueSubmission &element) { queue.submit(element); }

void VulkanDevice::setupDescriptorPool()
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
		        .setType(vk::DescriptorType::eAccelerationStructureKHR)
		        .setDescriptorCount(accelerationStructureDescriptorCnt));
	}

	if (!poolSize.empty()) {
		vk::DescriptorPoolCreateInfo poolInfo;
		poolInfo.setPoolSizeCount(poolSize.size())
		    .setPPoolSizes(poolSize.begin())
		    // .setMaxSets(std::min(swapchain.images.size(), size_t(2)) *
		    //             descriptorSetCnt)
		    .setMaxSets(descriptorSetCnt)
		    .setFlags(vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind);
		descriptorPool = dev.createDescriptorPool(poolInfo).value;
	}
}

void VulkanDevice::setupCommandPool()
{
	vk::CommandPoolCreateInfo poolInfo;
	poolInfo.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
	    .setQueueFamilyIndex(queueFamily);
	commandPool = dev.createCommandPool(poolInfo).value;
}

void submission_create(vk::Device       dev,
                       vk::CommandPool  pool,
                       QueueSubmission &sub,
                       uint32_t         semaphoreCount)
{
	VkSemaphoreCreateInfo createInfo = {};
	createInfo.sType                 = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
	for (uint32_t i = 0; i < semaphoreCount; ++i) {
		sub.signalSemaphores.add({});
		vkCreateSemaphore((VkDevice)dev,
		                  &createInfo,
		                  nullptr,
		                  (VkSemaphore *)&sub.signalSemaphores[i]);
	}
	VkFenceCreateInfo fenceCreateInfo = {};
	fenceCreateInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	// fenceCreateInfo.flags             = VK_FENCE_CREATE_SIGNALED_BIT;
	vkCreateFence(
	    (VkDevice)dev, &fenceCreateInfo, nullptr, (VkFence *)&sub.fence);

	sub.cmd = CommandBuffer(dev, pool);
	sub.dev = dev;
}

void submission_destroy(QueueSubmission &sub)
{
	CHECK_VK_ERROR(sub.dev.waitForFences({sub.fence}, VK_TRUE, 1e9));
	vkDestroyFence((VkDevice)sub.dev, (VkFence)sub.fence, nullptr);
	for (vk::Semaphore sem : sub.signalSemaphores) {
		vkDestroySemaphore((VkDevice)sub.dev, (VkSemaphore)sem, nullptr);
	}
}

void submission_wait(QueueSubmission &sub)
{
	if (!sub.submitted) return;

	VkResult res;
	while ((res = vkWaitForFences(
	            sub.dev, 1, (VkFence *)&sub.fence, VK_TRUE, 1e10)) !=
	       VK_SUCCESS) {
		if (res == VK_ERROR_DEVICE_LOST) {
			fprintf(stderr,
			        "ERROR: waitForFence returned VK_ERROR_DEVICE_LOST\n");
			assert(false);
			exit(EXIT_FAILURE);
		}
	}

	sub.submitted = false;
	vkResetFences(sub.dev, 1, (VkFence *)&sub.fence);
}

bool submission_finished(QueueSubmission &sub)
{
	submission_wait(sub);
	if (!sub.submitted) return true;
	if (vkGetFenceStatus(sub.dev, sub.fence) == VK_SUCCESS) {
		vkResetFences(sub.dev, 1, (VkFence *)&sub.fence);
		sub.submitted = false;
		return true;
	}
	return false;
}
