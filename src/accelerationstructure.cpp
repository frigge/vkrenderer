#include "accelerationstructure.h"

AccelerationStructureAllocator::AccelerationStructureAllocator(
    SimpleVulkanAllocator *allocator) :
    allocator(allocator)
{
}

void AccelerationStructureAllocator::allocate(
    vk::AccelerationStructureCreateInfoNV &info,
    vk::AccelerationStructureNV *          accelerationStructure,
    VkFlags                                memoryProperties)

{
	*accelerationStructure = allocator->device.createAccelerationStructureNV(
	    info, nullptr, allocator->dldi).value;
	vk::AccelerationStructureMemoryRequirementsInfoNV accMemInfo;
	accMemInfo.setAccelerationStructure(*accelerationStructure);

	vk::MemoryRequirements2 memoryRequirements2 =
	    allocator->device.getAccelerationStructureMemoryRequirementsNV(
	        accMemInfo, allocator->dldi);

	allocation = allocator->allocate(memoryRequirements2.memoryRequirements,
	                                 memoryProperties);
	vk::BindAccelerationStructureMemoryInfoNV memoryInfo(*accelerationStructure, allocation.memory);
	CHECK_VK_ERROR(allocator->device.bindAccelerationStructureMemoryNV(
					   {memoryInfo}, allocator->dldi));
}

void AccelerationStructureAllocator::destroy(vk::AccelerationStructureNV acc)
{
	allocator->device.destroyAccelerationStructureNV(
	    acc, nullptr, allocator->dldi);
	allocator->free(allocation);
}

size_t AccelerationStructure::getScratchMemorySize()
{
	vk::AccelerationStructureMemoryRequirementsInfoNV accMemInfo;
	accMemInfo.setAccelerationStructure(structure);
	accMemInfo.setType(
	    vk::AccelerationStructureMemoryRequirementsTypeNV::eBuildScratch);

	size_t size = allocator.allocator->device
	                  .getAccelerationStructureMemoryRequirementsNV(
	                      accMemInfo, allocator.allocator->dldi)
	                  .memoryRequirements.size;

	if (info.flags & vk::BuildAccelerationStructureFlagBitsNV::eAllowUpdate) {
		accMemInfo.setType(
		    vk::AccelerationStructureMemoryRequirementsTypeNV::eUpdateScratch);

		size = std::max((size_t)size,
		                (size_t)allocator.allocator->device
		                    .getAccelerationStructureMemoryRequirementsNV(
		                        accMemInfo, allocator.allocator->dldi)
		                    .memoryRequirements.size);
	}

	return size;
}

AccelerationStructure::AccelerationStructure() {}

AccelerationStructure::AccelerationStructure(
    AccelerationStructureAllocator allocator) :
    allocator(allocator)
{
}

AccelerationStructure::~AccelerationStructure()
{
	if (structure) allocator.destroy(structure);
}

AccelerationStructure::AccelerationStructure(
    AccelerationStructure &&other) noexcept :
    allocator(other.allocator), structure(other.structure), info(other.info)
{
	other.structure = nullptr;
}

AccelerationStructure &AccelerationStructure ::operator=(
    AccelerationStructure &&other)
{
	allocator       = other.allocator;
	structure       = other.structure;
	info            = other.info;
	other.structure = nullptr;
	return *this;
}

void AccelerationStructure::create()
{
	vk::AccelerationStructureCreateInfoNV createInfo(0, info);
	VkFlags                               memoryProperties = GPUVisible::flags;
	allocator.allocate(createInfo, &structure, memoryProperties);
}
