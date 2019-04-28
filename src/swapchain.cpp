#include "debug_helper.h"
#include "context.h"

void Swapchain::reset()
{
	swapchain.reset();
	images.clear();
	views.clear();
}

void Swapchain::setup(Device &device)
{
	if (!device.checkSwapchainSupport())
		throw std::runtime_error("no swapchain support\n");

	auto extent = details.capabilities.currentExtent;
	width       = extent.width;
	height      = extent.height;

	auto format      = device.getSwapchainFormat();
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
	    .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment)
	    .setImageSharingMode(vk::SharingMode::eExclusive)
	    .setPreTransform(details.capabilities.currentTransform)
	    .setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
	    .setPresentMode(presentMode)
	    .setClipped(VK_TRUE);

	if (!device.physicalDevice.getSurfaceSupportKHR(device.queueFamily, device.surface))
		throw std::runtime_error("getSurfaceSupportKHR failed");

	swapchain = device.dev->createSwapchainKHRUnique(createInfo);

	images = device.dev->getSwapchainImagesKHR(*swapchain);

	for (auto img : images) {
		vk::ImageViewCreateInfo createInfo;
		createInfo.setImage(img)
		    .setViewType(vk::ImageViewType::e2D)
		    .setFormat(format.format)
		    .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});

		views.push_back(device.dev->createImageViewUnique(createInfo));
	}
}
