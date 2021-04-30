#include "debug_helper.h"
#include "context.h"

void Swapchain::reset()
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

	details.formats = physicalDevice.getSurfaceFormatsKHR(surface);
	details.presentModes =
	    physicalDevice.getSurfacePresentModesKHR(surface);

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


void Swapchain::setup(Device &device)
{
	if (!checkSupport(device.physicalDevice, device.surface))
		throw std::runtime_error("no swapchain support\n");

	auto extent = details.capabilities.currentExtent;
	width       = extent.width;
	height      = extent.height;

	auto format      = getFormat();
	auto presentMode = device.getPresentMode();

	uint32_t imageCount = details.capabilities.minImageCount;
	if (details.capabilities.maxImageCount > 0 &&
	    imageCount > details.capabilities.maxImageCount) {
		imageCount = details.capabilities.maxImageCount;
	}

	vk::SwapchainCreateInfoKHR createInfo;
	createInfo.setSurface(device.surface)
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

	printf("creating swapchain with %u images\n", imageCount);
	if (!device.physicalDevice.getSurfaceSupportKHR(device.queueFamily, device.surface))
		throw std::runtime_error("getSurfaceSupportKHR failed");

	swapchain = device.dev.createSwapchainKHRUnique(createInfo);
	images = device.dev.getSwapchainImagesKHR(*swapchain);

	for (auto img : images) {
		vk::ImageViewCreateInfo createInfo;
		createInfo.setImage(img)
		    .setViewType(vk::ImageViewType::e2D)
		    .setFormat(format.format)
		    .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});

		views.push_back(device.dev.createImageViewUnique(createInfo));
	}
}
