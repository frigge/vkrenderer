#include "vkallocator.h"

VkAllocatorAllocation SimpleVulkanAllocator::allocate(
    vk::MemoryRequirements memoryRequirements, VkFlags memoryProperties)
{
	auto memProperties = physicalDevice.getMemoryProperties();

	uint32_t memoryTypeIdx{~0u};
	for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
		if (memoryRequirements.memoryTypeBits & (1 << i) &&
		    (((VkFlags)memProperties.memoryTypes[i].propertyFlags) &
		     memoryProperties) == memoryProperties) {
			memoryTypeIdx = i;
			break;
		}
	}

	assert(memoryTypeIdx != ~0u);

	vk::MemoryAllocateInfo allocInfo;
	allocInfo.setAllocationSize(memoryRequirements.size)
	    .setMemoryTypeIndex(memoryTypeIdx);

	VkAllocatorAllocation allocation;
	allocation.memory = device.allocateMemory(allocInfo);
	allocation.size   = memoryRequirements.size;
	return allocation;
}

struct bla {};

void SimpleVulkanAllocator::createBuffer(vk::BufferCreateInfo &info,
                                         vk::Buffer *          buffer,
                                         size_t                size,
                                         VkFlags               memoryProperties)
{
	*buffer = device.createBuffer(info);
	vk::MemoryRequirements memoryRequirements =
	    device.getBufferMemoryRequirements(*buffer);
	VkAllocatorAllocation allocation =
	    allocate(memoryRequirements, memoryProperties);

	device.bindBufferMemory(*buffer, allocation.memory, 0);
}

void SimpleVulkanAllocator::free(VkAllocatorAllocation allocation)
{
	vkFreeMemory((VkDevice)device, (VkDeviceMemory)allocation.memory, nullptr);
	// device.freeMemory(allocation.memory);
}
