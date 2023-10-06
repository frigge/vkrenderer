#include <algorithm>
#include "context.h"

#include "swapchain.h"

void Swapchain::reset(Device &device)
{
	swapchain.reset();
	images.clear();
	views.clear();
}

bool Swapchain::checkSupport(vk::PhysicalDevice physicalDevice,
                             vk::SurfaceKHR     surface)
{
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
	    physicalDevice,
	    surface,
	    (VkSurfaceCapabilitiesKHR *)&details.capabilities);

	uint32_t cnt;
	vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &cnt, nullptr);
	details.formats.resize(cnt);
	vkGetPhysicalDeviceSurfaceFormatsKHR(
	    (VkPhysicalDevice)physicalDevice,
	    (VkSurfaceKHR)surface,
	    &cnt,
	    (VkSurfaceFormatKHR *)details.formats.begin());

	vkGetPhysicalDeviceSurfacePresentModesKHR(
	    (VkPhysicalDevice)physicalDevice, (VkSurfaceKHR)surface, &cnt, nullptr);
	details.presentModes.resize(cnt);
	vkGetPhysicalDeviceSurfacePresentModesKHR(
	    (VkPhysicalDevice)physicalDevice,
	    (VkSurfaceKHR)surface,
	    &cnt,
	    (VkPresentModeKHR *)details.presentModes.begin());

	auto formatCnt = details.formats.size();
	auto presentCnt = details.presentModes.size();

	printf("found %lu surface formats\n", formatCnt);
	printf("found %lu presentModes\n", presentCnt);

	return presentCnt > 0 && formatCnt > 0;
}

vk::SurfaceFormatKHR Swapchain::getFormat()
{
	for (auto format : details.formats) {
		if (format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear &&
		    format.format == vk::Format::eB8G8R8A8Unorm) {
			return format;
		}
	}

	return details.formats[0];
}

vk::PresentModeKHR Swapchain::getPresentMode()
{
	vk::PresentModeKHR bestMode = vk::PresentModeKHR::eFifo;
	// vk::PresentModeKHR bestMode = vk::PresentModeKHR::eMailbox;
	// not the best mode but works pretty much everywhere ...
	for (const auto &mode : details.presentModes) {
		if (mode == vk::PresentModeKHR::eMailbox) { bestMode = mode; }
	}

	return bestMode;
}


void Swapchain::setup(Device &device, uint32_t surface_idx)
{
	if (!checkSupport(device.physicalDevice, device.surfaces[surface_idx])) {
		fprintf(stderr, "no swapchain support\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	auto extent = details.capabilities.currentExtent;
	width       = extent.width;
	height      = extent.height;

	auto format      = getFormat();
	auto presentMode = getPresentMode();

	//try to get 2 images, but if we can't, get the minimum
	uint32_t imageCount = 2;

	printf("Min Swapchain image count limits : [%i ... %i]\n",
	       details.capabilities.minImageCount,
	       details.capabilities.maxImageCount);

	if (details.capabilities.minImageCount > imageCount) {
		imageCount = details.capabilities.minImageCount;
	}

	vk::SwapchainCreateInfoKHR createInfo;
	createInfo.setSurface(device.surfaces[surface_idx])
	    .setMinImageCount(imageCount)
	    .setImageFormat(format.format)
	    .setImageColorSpace(format.colorSpace)
	    .setImageExtent(extent)
	    .setImageArrayLayers(1)
	    .setImageUsage(usage)
	    .setImageSharingMode(vk::SharingMode::eExclusive)
	    .setPreTransform(details.capabilities.currentTransform)
	    .setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
	    .setPresentMode(presentMode)
	    .setClipped(VK_TRUE);

	if (!device.physicalDevice.getSurfaceSupportKHR(device.queueFamily, device.surfaces[surface_idx]).value) {
		fprintf(stderr, "getSurfaceSupportKHR failed\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	swapchain = device.dev.createSwapchainKHRUnique(createInfo).value;
	vkGetSwapchainImagesKHR((VkDevice)device.dev,
	                        (VkSwapchainKHR)*swapchain,
	                        &imageCount,
	                        nullptr);
	images.resize(imageCount);
	vkGetSwapchainImagesKHR((VkDevice)device.dev,
	                        (VkSwapchainKHR)*swapchain,
	                        &imageCount,
	                        (VkImage *)images.begin());

	printf("created swapchain with %u images: %p\n", imageCount, (void*)&swapchain);

	for (uint32_t i = 0; i < imageCount; ++i) {
		vk::ImageViewCreateInfo createInfo;
		auto &img = images[i];
		createInfo.setImage(img)
		    .setViewType(vk::ImageViewType::e2D)
		    .setFormat(format.format)
		    .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});

		views.add(device.dev.createImageViewUnique(createInfo).value);
	}
}
