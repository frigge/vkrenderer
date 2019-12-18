#pragma once
#include <vulkan/vulkan.hpp>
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
	Device(uint32_t idx = 0);
	~Device();

	void     checkAvailableExtensions();
	void     init();
	void     initAllocator();
	void     setupDebugCallback();
	bool     isDeviceSuitable(vk::PhysicalDevice device);
	uint32_t findSuitableQueueFamily();

	vk::PresentModeKHR   getPresentMode();

	void setupDevice();
	void reset();
	void resize();
	void copyBuffer(vk::CommandBuffer cmd,
	                BufferRef         srcBuffer,
	                BufferRef         dstBuffer);

	void copyBufferToImage(vk::CommandBuffer                cmd,
	                       vk::Buffer                       buffer,
	                       vk::Image                        image,
	                       std::vector<vk::BufferImageCopy> copyRegions);

	vk::BufferImageCopy copyImageRegion(vk::CommandBuffer cmd,
	                                    uint32_t          width,
	                                    uint32_t          height,
	                                    vk::DeviceSize    offset);

	void setupCommandPool();

	void setDepthImageLayoutTransition(
	    vk::CommandBuffer cmd,
	    vk::Image         image,
	    vk::ImageLayout   oldLayout = vk::ImageLayout::eUndefined,
	    vk::ImageLayout   newLayout =
	        vk::ImageLayout::eDepthStencilAttachmentOptimal);

	void setColorImageLayoutTransition(
	    vk::CommandBuffer cmd,
	    vk::Image         image,
	    uint32_t          levels    = 1,
	    vk::ImageLayout   oldLayout = vk::ImageLayout::eUndefined,
	    vk::ImageLayout   newLayout = vk::ImageLayout::eGeneral);

	//private methods
	void setupDescriptorPool();

	void enableExtension(std::vector<const char *> &extensions,
	                     const char *               extname);

	//member data

	vk::UniqueInstance instance;

	vk::DispatchLoaderDynamic dldi;
	vk::DebugUtilsMessengerEXT debugMessenger;

	vk::SurfaceKHR surface;

	vk::UniqueDevice         dev;
	vk::PhysicalDevice       physicalDevice;

	uint32_t uboDescriptorCnt{0};
	uint32_t combinedImageSamplerDescriptorCnt{0};
	uint32_t storageBufferDescriptorCnt{0};
	uint32_t accelerationStructureDescriptorCnt{0};
	uint32_t storageImageDescriptorCnt{0};

	uint32_t descriptorSetCnt{0};

	vk::UniqueDescriptorPool descriptorPool;

	vk::UniqueCommandPool commandPool;

	Swapchain swapchain;

	vk::Queue graphicsQueue;
	vk::Queue presentQueue;

	SimpleVulkanAllocator  simple_allocator;
	VmaAllocator           vma_allocator;

	uint32_t queueFamily;
	uint32_t defaultDeviceIdx;

	std::vector<const char *> layers;
	hashset<String>  deviceExtensions;
	hashset<String>  instanceExtensions;
	vk::ApplicationInfo appInfo;
};
