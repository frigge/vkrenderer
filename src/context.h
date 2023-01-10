#pragma once
#include "assimploader.h"
#include "buffer.h"
#include "hashset.h"
#include "str.h"
#include "swapchain.h"
#include "vulkan_include.h"

typedef bool (*get_device_extensions_fn)(vk::PhysicalDevice physicalDevice,
                                         Array<String> &deviceExtensionsOut);

struct Device;

bool VKR_DLL_EXPORT
isDeviceSuitable(vk::PhysicalDevice               device,
                 const vk::PhysicalDeviceFeatures wantedDeviceFeatures,
                 vk::PhysicalDeviceProperties    *properties);

void findSupportedDeviceExtensions(hashset<String>   &extensions,
                                   vk::PhysicalDevice physicalDevice);

void enableDeviceExtension(const hashset<String> supportedDeviceExtensions,
                           Array<const char *>  &extensions,
                           const char           *extname);

struct VulkanFunctions
{
	PFN_vkCreateRayTracingPipelinesNV vkCreateRayTracingPipelinesNV;
};

struct SubmissionQueueElement
{
	CommandBuffer cmd;
	vk::Semaphore waitSemaphore;
	vk::Semaphore signalSemaphore;
	vk::Fence     fence;

	SubmissionQueueElement *prev{nullptr};
	SubmissionQueueElement *next{nullptr};
};

struct Device
{
	Device(Array<String>              &instanceExtensions,
	       vk::PhysicalDeviceFeatures &deviceFeatures);
	~Device();

	// needs to be called after desired physical device extensions have been
	// queried
	void finishLogicalCreation(
	    Array<String> const              &deviceExtensions,
	    vk::PhysicalDeviceFeatures const &deviceFeatures);

	void checkAvailableExtensions();
	void initAllocator();
	void setupDebugCallback();

	bool submit(const SubmissionQueueElement &element);

	vk::PresentModeKHR getPresentMode();

	void setupPhysicalDevice(vk::PhysicalDeviceFeatures &deviceFeatures);
	void setupDevice(Array<String> const              &deviceExtension,
	                 vk::PhysicalDeviceFeatures const &deviceFeatures);
	void reset();
	void resize();
	void waitIdle() const;

	vk::BufferImageCopy copyImageRegion(vk::CommandBuffer cmd,
	                                    uint32_t          width,
	                                    uint32_t          height,
	                                    vk::DeviceSize    offset);

	// private methods
	void setupCommandPool();
	void setupDescriptorPool();

	VulkanFunctions functions;

	Swapchain                               swapchain;
	hashmap<uint32_t, vk::FormatProperties> formatProperties;

	hashset<String> supportedDeviceExtensions;

	// member data
	Array<const char *> layers;

	vk::Instance instance;

	vk::DispatchLoaderDynamic  dldi;
	vk::DebugUtilsMessengerEXT debugMessenger;

	vk::SurfaceKHR surface;

	vk::Device         dev;
	vk::PhysicalDevice physicalDevice;

	vk::DescriptorPool descriptorPool;

	vk::CommandPool commandPool;

	vk::Queue graphicsQueue;
	vk::Queue computeQueue;
	vk::Queue presentQueue;

	vk::ApplicationInfo appInfo;

	SimpleVulkanAllocator   simple_allocator;
	CudaAccessibleAllocator cuda_accessible_allocator;
	VmaAllocator            vma_allocator;

	uint32_t uboDescriptorCnt{0};
	uint32_t combinedImageSamplerDescriptorCnt{0};
	uint32_t storageBufferDescriptorCnt{0};
	uint32_t accelerationStructureDescriptorCnt{0};
	uint32_t storageImageDescriptorCnt{0};
	uint32_t descriptorSetCnt{0};

	uint32_t queueFamily;
	uint32_t defaultDeviceIdx;
};
