#pragma once
#include <vulkan/vulkan.hpp>
#include "assimploader.h"
#include "buffer.h"
#include "pipeline.h"

struct Device;

struct Swapchain
{
	void reset();
	void setup(Device &device);
	
	struct SwapchainSupportDetails
	{
		vk::SurfaceCapabilitiesKHR        capabilities;
		std::vector<vk::PresentModeKHR>   presentModes;
		std::vector<vk::SurfaceFormatKHR> formats;
	} details;

	std::vector<vk::Image>           images;
	std::vector<vk::UniqueImageView> views;
	vk::UniqueSwapchainKHR           swapchain;

	uint32_t width;
	uint32_t height;
};

struct Device
{
	static VKAPI_ATTR VkBool32 VKAPI_CALL
	                           debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
	                                         VkDebugUtilsMessageTypeFlagsEXT             messageType,
	                                         const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
	                                         void *                                      pUserData);

	vk::UniqueInstance instance;

	vk::DispatchLoaderDynamic dldi;
	vk::UniqueHandle<vk::DebugUtilsMessengerEXT, vk::DispatchLoaderDynamic>
	    debugMessenger;
	/* vk::UniqueDebugUtilsMessengerEXT debugMessenger; */

	vk::SurfaceKHR surface;

	const int                MAX_FRAMES_IN_FLIGHT{2};
	vk::UniqueDevice         dev;
	vk::PhysicalDevice       physicalDevice;

	vk::UniqueDescriptorPool             descriptorPool;
	std::vector<vk::DescriptorSet>       descriptorSets;
	vk::UniqueDescriptorSetLayout        descriptorSetLayout;

	vk::UniqueCommandPool            commandPool;
	std::vector<vk::UniqueSemaphore> imageAvailableSemaphore;
	std::vector<vk::UniqueSemaphore> renderFinishedSemaphore;
	std::vector<vk::UniqueFence>     inFlightFences;

	Swapchain swapchain;

	vk::Queue                            graphicsQueue;
	vk::Queue                            presentQueue;

	VmaAllocator allocator;

	uint32_t queueFamily;
	uint32_t defaultDeviceIdx;
	uint32_t currentFrame{0};

	std::vector<const char *> layers;

	vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
	vk::DescriptorSetLayoutBinding    uboLayoutBinding;

	Device(uint32_t idx = 0);
	~Device();

	void     checkAvailableExtensions();
	void     init();
	void     initAllocator();
	void     setupDebugCallback();
	bool     isDeviceSuitable(vk::PhysicalDevice device);
	uint32_t findSuitableQueueFamily();

	vk::SurfaceFormatKHR getSwapchainFormat();
	vk::PresentModeKHR   getPresentMode();

	bool checkSwapchainSupport();
	void setupDevice();
	void reset();
	void resize();
	void initUniformBuffers();
	void setupDescriptorPool();
	void setupDescriptorSets(std::vector<UniformBuffer> &uniformBuffers);
	void copyBuffer(vk::Buffer     srcBuffer,
	                vk::Buffer     dstBuffer,
	                vk::DeviceSize size);
	void setupDescriptorSetLayout();
	void setupCommandPool();
	void createSyncObjects();

	uint32_t prepareDraw();
	void     submitDraw(vk::SubmitInfo submitInfo, uint32_t imageIndex);
};
