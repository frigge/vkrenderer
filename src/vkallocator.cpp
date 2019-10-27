#include "vkallocator.h"

VkAllocatorAllocation VkAllocator::allocate(
    vk::MemoryRequirements memoryRequirements, VkFlags memoryProperties)
{
	auto memProperties = physicalDevice.getMemoryProperties();

	uint32_t memoryTypeIdx{0};
	for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
		if (memoryRequirements.memoryTypeBits & (1 << i) &&
		    (((VkFlags)memProperties.memoryTypes[i].propertyFlags) &
		     memoryProperties) == memoryProperties) {
			memoryTypeIdx = i;
			break;
		}
	}

	vk::MemoryAllocateInfo allocInfo;
	allocInfo.setAllocationSize(memoryRequirements.size)
	    .setMemoryTypeIndex(memoryTypeIdx);

	VkAllocatorAllocation allocation;
	allocation.memory = device.allocateMemory(allocInfo);
	allocation.size   = memoryRequirements.size;
	return allocation;
}

void VkAllocator::createBuffer(vk::BufferCreateInfo &info,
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

void VkAllocator::free(VkAllocatorAllocation allocation)
{
	device.freeMemory(allocation.memory);
}

void AccelerationStructureAllocatorHelper::allocate(
    vk::AccelerationStructureCreateInfoNV &info,
    vk::AccelerationStructureNV *          accelerationStructure,
    VkFlags                                memoryProperties)

{
	auto *createAccelerationStructure = PFN_vkCreateAccelerationStructureNV(
	    allocator->device.getProcAddr("vkCreateAccelerationStructureNV"));
	*accelerationStructure = allocator->device.createAccelerationStructureNV(
	    info, nullptr, allocator->dldi);
	vk::AccelerationStructureMemoryRequirementsInfoNV accMemInfo;
	accMemInfo.setAccelerationStructure(*accelerationStructure);

	vk::MemoryRequirements2 memoryRequirements2 =
	    allocator->device.getAccelerationStructureMemoryRequirementsNV(
	        accMemInfo, allocator->dldi);

	allocation = allocator->allocate(memoryRequirements2.memoryRequirements,
	                                 memoryProperties);
	vk::BindAccelerationStructureMemoryInfoNV bindInfo;
	allocator->device.bindAccelerationStructureMemoryNV(
	    {{*accelerationStructure, allocation.memory}}, allocator->dldi);
}

void AccelerationStructureAllocatorHelper::destroy(
    vk::AccelerationStructureNV acc)
{
	allocator->device.destroyAccelerationStructureNV(
	    acc, nullptr, allocator->dldi);
	allocator->free(allocation);
}
