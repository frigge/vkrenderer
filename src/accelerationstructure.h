#pragma once
#include "vkallocator.h"

struct AccelerationStructureAllocator
{
	AccelerationStructureAllocator() = default;
	AccelerationStructureAllocator(SimpleVulkanAllocator *allocator) :
	    allocator(allocator)
	{
	}

	void allocate(vk::AccelerationStructureCreateInfoNV &info,
	              vk::AccelerationStructureNV *          accelerationStructure,
	              VkFlags                                memoryProperties);

	void destroy(vk::AccelerationStructureNV acc);

	SimpleVulkanAllocator *allocator{nullptr};
	VkAllocatorAllocation  allocation;
};

struct AccelerationStructure
{
	AccelerationStructure() {}
	AccelerationStructure(AccelerationStructureAllocator allocator) :
	    allocator(allocator)
	{
	}

	AccelerationStructure(const AccelerationStructure &other) = delete;
	AccelerationStructure(AccelerationStructure &&other) noexcept :
	    allocator(other.allocator),
	    structure(other.structure),
		info(other.info)
	{
		other.structure = nullptr;
	}

	~AccelerationStructure()
	{
		if (structure) allocator.destroy(structure);
	}

	void create()
	{
		vk::AccelerationStructureCreateInfoNV createInfo(0, info);
		VkFlags memoryProperties = GPUVisible::flags;
		allocator.allocate(createInfo, &structure, memoryProperties);
	}

	size_t getScratchMemorySize()
	{
		vk::AccelerationStructureMemoryRequirementsInfoNV accMemInfo;
		accMemInfo.setAccelerationStructure(structure);
		accMemInfo.setType(
		    vk::AccelerationStructureMemoryRequirementsTypeNV::eBuildScratch);

		size_t size =
		    allocator.allocator->device.getAccelerationStructureMemoryRequirementsNV(
		        accMemInfo, allocator.allocator->dldi).memoryRequirements.size;

		if (info.flags &
		    vk::BuildAccelerationStructureFlagBitsNV::eAllowUpdate) {
			accMemInfo.setType(
			    vk::AccelerationStructureMemoryRequirementsTypeNV::
			        eUpdateScratch);

			size = std::max(size,
			                allocator.allocator->device
			                    .getAccelerationStructureMemoryRequirementsNV(
			                        accMemInfo, allocator.allocator->dldi)
			                    .memoryRequirements.size);
		}

		return size;
	}

	AccelerationStructure &operator=(const AccelerationStructure &other) = delete;

	AccelerationStructure &operator=(AccelerationStructure &&other)
	{
		allocator       = other.allocator;
		structure       = other.structure;
		info            = other.info;
		other.structure = nullptr;
		return *this;
	}

	AccelerationStructureAllocator  allocator;
	vk::AccelerationStructureNV     structure;
	vk::AccelerationStructureInfoNV info;
};
