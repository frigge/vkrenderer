#pragma once
#include "vulkan_include.h"
#include "assimploader.h"
#include "buffer.h"
#include "hashset.h"
#include "swapchain.h"
#include "str.h"

struct Device;

struct Device
{
	static VKAPI_ATTR VkBool32 VKAPI_CALL
	                           debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
	                                         VkDebugUtilsMessageTypeFlagsEXT             messageType,
	                                         const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
	                                         void *                                      pUserData);
	Device(const char **extensions, const size_t extentionCount);
	~Device();

	void     checkAvailableExtensions();
	void     init();
	void     initAllocator();
	void     setupDebugCallback();
	bool     isDeviceSuitable(vk::PhysicalDevice            device,
	                          vk::PhysicalDeviceProperties *properies);

	uint32_t findSuitableQueueFamily();

	vk::PresentModeKHR   getPresentMode();

	void setupDevice();
	void reset();
	void resize();

	vk::BufferImageCopy copyImageRegion(vk::CommandBuffer cmd,
	                                    uint32_t          width,
	                                    uint32_t          height,
	                                    vk::DeviceSize    offset);

	void setupCommandPool();

	//private methods
	void setupDescriptorPool();

	void enableExtension(std::vector<const char *> &extensions,
	                     const char *               extname);

	//member data
	Array<const char *> layers;

	vk::Instance instance;

	vk::DispatchLoaderDynamic dldi;
	vk::DebugUtilsMessengerEXT debugMessenger;

	vk::SurfaceKHR surface;

	vk::Device         dev;
	vk::PhysicalDevice physicalDevice;

	uint32_t uboDescriptorCnt{0};
	uint32_t combinedImageSamplerDescriptorCnt{0};
	uint32_t storageBufferDescriptorCnt{0};
	uint32_t accelerationStructureDescriptorCnt{0};
	uint32_t storageImageDescriptorCnt{0};

	uint32_t descriptorSetCnt{0};

	vk::DescriptorPool descriptorPool;

	vk::CommandPool commandPool;

	Swapchain swapchain;

	vk::Queue graphicsQueue;
	vk::Queue presentQueue;

	SimpleVulkanAllocator  simple_allocator;
	VmaAllocator           vma_allocator;

	uint32_t queueFamily;
	uint32_t defaultDeviceIdx;

	hashset<String>  deviceExtensions;
	vk::ApplicationInfo appInfo;
};
