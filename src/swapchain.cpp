#include <algorithm>
#include "context.h"

#include "swapchain.h"

void Swapchain::destroy()
{
	CHECK_VK_ERROR(device.waitForFences({fence}, VK_TRUE, 1e9));
	vkDestroyFence((VkDevice)device, (VkFence)fence, nullptr);
}

void Swapchain::reset()
{
	swapchain.reset();
	images.clear();
	views.clear();
}



uint32_t Swapchain::nextImage()
{
	device.resetFences({fence});
	uint32_t idx = device
	                   .acquireNextImageKHR(
	                       *swapchain, ~0ull, VK_NULL_HANDLE, fence)
	                   .value;

	return idx;
}

void Swapchain::waitForImage()
{
	VkResult res;
	while ((res = vkWaitForFences(
	            device, 1, (VkFence *)&fence, VK_TRUE, 1e10)) != VK_SUCCESS) {
		if (res == VK_ERROR_DEVICE_LOST) {
			fprintf(stderr,
			        "ERROR: waitForFence returned VK_ERROR_DEVICE_LOST\n");
			assert(false);
			exit(EXIT_FAILURE);
		}
	}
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


void Swapchain::setup(VulkanDevice &ctx, uint32_t surface_idx, uint32_t width, uint32_t height)
{
	this->width = width;
	this->height = height;
	device = ctx.dev;
	if (!checkSupport(ctx.physicalDevice, ctx.surfaces[surface_idx])) {
		fprintf(stderr, "no swapchain support\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	auto extent = details.capabilities.currentExtent;
	extent.width = width;
	extent.height = height;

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
	createInfo.setSurface(ctx.surfaces[surface_idx])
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

	if (!ctx.physicalDevice.getSurfaceSupportKHR(ctx.queueFamily, ctx.surfaces[surface_idx]).value) {
		fprintf(stderr, "getSurfaceSupportKHR failed\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	swapchain = ctx.dev.createSwapchainKHRUnique(createInfo).value;
	vkGetSwapchainImagesKHR((VkDevice)ctx.dev,
	                        (VkSwapchainKHR)*swapchain,
	                        &imageCount,
	                        nullptr);
	images.resize(imageCount);
	vkGetSwapchainImagesKHR((VkDevice)ctx.dev,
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

		views.add(ctx.dev.createImageViewUnique(createInfo).value);
	}

	VkFenceCreateInfo fenceCreateInfo = {};
	fenceCreateInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	fenceCreateInfo.flags             = VK_FENCE_CREATE_SIGNALED_BIT;
	vkCreateFence((VkDevice)ctx.dev,
	              &fenceCreateInfo,
	              nullptr,
	              (VkFence *)&fence);
}
