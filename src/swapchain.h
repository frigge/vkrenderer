#pragma once

struct Device;
struct Swapchain
{
	void reset(Device &device);
	void setup(Device &device, uint32_t surface_idx);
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

	Array<vk::Image>           images;
	Array<vk::UniqueImageView> views;
	vk::UniqueSwapchainKHR     swapchain;
	vk::ImageUsageFlags        usage{vk::ImageUsageFlagBits::eColorAttachment |
                              vk::ImageUsageFlagBits::eTransferDst |
                              vk::ImageUsageFlagBits::eStorage};

	uint32_t width;
	uint32_t height;
};

