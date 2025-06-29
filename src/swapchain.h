#pragma once

struct VulkanDevice;
struct Swapchain
{
	void reset();
	void destroy();

	void setup(VulkanDevice &ctx, uint32_t surface_idx, uint32_t width, uint32_t height);
	bool checkSupport(vk::PhysicalDevice physicalDevice,
	                  vk::SurfaceKHR     surface);

	struct SwapchainSupportDetails
	{
		vk::SurfaceCapabilitiesKHR  capabilities;
		Array<vk::PresentModeKHR>   presentModes;
		Array<vk::SurfaceFormatKHR> formats;
	} details;

	vk::SurfaceFormatKHR getFormat();
	vk::PresentModeKHR getPresentMode();

	uint32_t nextImage();
	void     waitForImage();

	vk::Device                 device;
	vk::Fence                  fence;
	Array<vk::Image>           images;
	Array<vk::UniqueImageView> views;
	vk::UniqueSwapchainKHR     swapchain;
	vk::ImageUsageFlags        usage{vk::ImageUsageFlagBits::eColorAttachment |
                              vk::ImageUsageFlagBits::eTransferDst |
                              vk::ImageUsageFlagBits::eStorage};

	uint32_t width;
	uint32_t height;
};

