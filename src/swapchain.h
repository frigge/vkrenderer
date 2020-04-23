#pragma once

struct Device;
struct Swapchain
{
	void reset();
	void setup(Device &device);
	bool checkSupport(vk::PhysicalDevice physicalDevice,
	                  vk::SurfaceKHR     surface);

	struct SwapchainSupportDetails
	{
		vk::SurfaceCapabilitiesKHR        capabilities;
		std::vector<vk::PresentModeKHR>   presentModes;
		std::vector<vk::SurfaceFormatKHR> formats;
	} details;

	vk::SurfaceFormatKHR getFormat();

	std::vector<vk::Image>           images;
	std::vector<vk::UniqueImageView> views;
	vk::UniqueSwapchainKHR           swapchain;
	vk::ImageUsageFlags usage{vk::ImageUsageFlagBits::eColorAttachment |
	                          vk::ImageUsageFlagBits::eTransferDst |
	                          vk::ImageUsageFlagBits::eStorage};

	uint32_t width;
	uint32_t height;
};

