#include "accelerationstructure.h"

void AccelerationStructureAllocator::allocate(
    vk::AccelerationStructureCreateInfoNV &info,
    vk::AccelerationStructureNV *          accelerationStructure,
    VkFlags                                memoryProperties)

{
	*accelerationStructure = allocator->device.createAccelerationStructureNV(
	    info, nullptr, allocator->dldi);
	vk::AccelerationStructureMemoryRequirementsInfoNV accMemInfo;
	accMemInfo.setAccelerationStructure(*accelerationStructure);

	vk::MemoryRequirements2 memoryRequirements2 =
	    allocator->device.getAccelerationStructureMemoryRequirementsNV(
	        accMemInfo, allocator->dldi);

	allocation = allocator->allocate(memoryRequirements2.memoryRequirements,
	                                 memoryProperties);
	vk::BindAccelerationStructureMemoryInfoNV memoryInfo(*accelerationStructure, allocation.memory);
	allocator->device.bindAccelerationStructureMemoryNV(
	    {memoryInfo}, allocator->dldi);
}

void AccelerationStructureAllocator::destroy(
    vk::AccelerationStructureNV acc)
{
	allocator->device.destroyAccelerationStructureNV(
	    acc, nullptr, allocator->dldi);
	allocator->free(allocation);
}
