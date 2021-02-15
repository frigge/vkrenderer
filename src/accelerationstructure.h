#pragma once
#include "vkallocator.h"

struct AccelerationStructureAllocator
{
	AccelerationStructureAllocator() = default;
	AccelerationStructureAllocator(SimpleVulkanAllocator *allocator);

	void allocate(vk::AccelerationStructureCreateInfoNV &info,
	              vk::AccelerationStructureNV *          accelerationStructure,
	              VkFlags                                memoryProperties);

	void destroy(vk::AccelerationStructureNV acc);

	SimpleVulkanAllocator *allocator{nullptr};
	VkAllocatorAllocation  allocation;
};

struct AccelerationStructure
{
	AccelerationStructure();
	AccelerationStructure(AccelerationStructure &&other) noexcept;

	AccelerationStructure(const AccelerationStructure &other) = delete;
	AccelerationStructure(AccelerationStructureAllocator allocator);

	~AccelerationStructure();
	AccelerationStructure &operator=(const AccelerationStructure &other) = delete;

	AccelerationStructure &operator=(AccelerationStructure &&other);

	void   create();
	size_t getScratchMemorySize();

	AccelerationStructureAllocator  allocator;
	vk::AccelerationStructureNV     structure;
	vk::AccelerationStructureInfoNV info;
};
