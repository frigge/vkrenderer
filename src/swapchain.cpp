#include "debug_helper.h"
#include "context.h"

//@EXERCISE_METHOD 04
void Swapchain::reset()
{
	// TODO reset the swapchain and clear the images and views
	swapchain.reset();
	images.clear();
	views.clear();
}

//@EXERCISE_METHOD 04
bool Swapchain::checkSupport(vk::PhysicalDevice physicalDevice,
                             vk::SurfaceKHR     surface)
{
	//TODO fill the SwapchainSupportDetails structure found in lib/vkrenderer/swapchain.h
	//with information queried from Vulkan
	//@EXERCISE 
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
	    physicalDevice,
	    surface,
	    (VkSurfaceCapabilitiesKHR *)&details.capabilities);

	details.formats = physicalDevice.getSurfaceFormatsKHR(surface);
	details.presentModes =
	    physicalDevice.getSurfacePresentModesKHR(surface);

	auto formatCnt = details.formats.size();
	auto presentCnt = details.presentModes.size();
	// <==

	printf("found %lu surface formats\n", formatCnt);
	printf("found %lu presentModes\n", presentCnt);
	//TODO return true if this device supports swapchains, so if there
	//are supported present modes and formats

	//@EXERCISE
	return presentCnt > 0 && formatCnt > 0;
	// <==
}

//@EXERCISE_METHOD 04
vk::SurfaceFormatKHR Swapchain::getFormat()
{
	//TODO we want to work in just regular nonlinear srgb and have
	//8bit bgra per pixel.  return the corresponding format if it is
	//available. Otherwise just return the first one
	//@EXERCISE
	for (auto format : details.formats) {
		if (format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear &&
		    format.format == vk::Format::eB8G8R8A8Unorm) {
			return format;
		}
	}

	return details.formats[0];
	// <==
}


//@EXERCISE_METHOD 04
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
	//TODO fill in the createInfo
	//@EXERCISE 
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
	// <==

	if (!device.physicalDevice.getSurfaceSupportKHR(device.queueFamily, device.surface))
		throw std::runtime_error("getSurfaceSupportKHR failed");

	swapchain = device.dev.createSwapchainKHRUnique(createInfo);
	images = device.dev.getSwapchainImagesKHR(*swapchain);

	//TODO create one imageview for each image in the swapchain and
	//store it in the "views" vector. Note that there are
	//"vk::UniqueImageView"s instrad if "vk::ImageView"s in the
	//vector.
	//@EXERCISE
	for (auto img : images) {
		vk::ImageViewCreateInfo createInfo;
		createInfo.setImage(img)
		    .setViewType(vk::ImageViewType::e2D)
		    .setFormat(format.format)
		    .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});

		views.push_back(device.dev.createImageViewUnique(createInfo));
	}
	// <==
}
