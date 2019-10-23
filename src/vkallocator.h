#pragma once

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>
#include <list.h>

struct VkAllocatorAllocation
{
	vk::DeviceMemory memory;
	size_t           size;
};

struct VkAllocator
{
	VkAllocatorAllocation allocate(vk::MemoryRequirements memoryRequirements,
	                               VkFlags                memoryProperties)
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
		allocation.size = memoryRequirements.size;
		return allocation;
	}

	void createBuffer(vk::BufferCreateInfo &info,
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

	void free(VkAllocatorAllocation allocation)
	{
		device.freeMemory(allocation.memory);
	}

	vk::Device                device;
	vk::PhysicalDevice        physicalDevice;
	vk::DispatchLoaderDynamic dldi;
};

struct AccelerationStructureAllocatorHelper
{
	void allocate(vk::AccelerationStructureCreateInfoNV &info,
	              vk::AccelerationStructureNV *          accelerationStructure,
	              VkFlags                                memoryProperties)

	{
		*accelerationStructure =
		    allocator->device.createAccelerationStructureNV(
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
		    {{*accelerationStructure, allocation.memory}},
		    allocator->dldi);
	}

	void destroy(vk::AccelerationStructureNV acc)
	{
		allocator->device.destroyAccelerationStructureNV(
		    acc, nullptr, allocator->dldi);
		allocator->free(allocation);
	}

	VkAllocator *         allocator;
	VkAllocatorAllocation allocation;
};

struct CudaAccessibleMemoryAllocatorHelper
{
	void allocate(vk::BufferCreateInfo &info,
	              vk::Buffer *          buffer,
	              size_t                size,
	              VkFlags               memoryProperties)
	{
		allocator->createBuffer(info, buffer, size, memoryProperties);
	}

	void destroy(vk::Buffer buffer)
	{
		allocator->device.destroyBuffer(buffer);
		allocator->free(allocation);
	}

	void map(void *data)
	{
		allocator->device.mapMemory(allocation.memory, 0, allocation.size);
	}

	void unmap() { allocator->device.unmapMemory(allocation.memory); }

	VkAllocator *         allocator;
	VkAllocatorAllocation allocation;
};

struct VmaAllocatorHelper
{
	void allocate(vk::BufferCreateInfo &info,
	              vk::Buffer *          buffer,
	              size_t                size,
	              VkFlags               memoryProperties)
	{
		VmaAllocationCreateInfo allocCreateInfo = {};
		allocCreateInfo.requiredFlags           = memoryProperties;
		VmaAllocationInfo allocInfo             = {};
		vmaCreateBuffer(allocator,
		                reinterpret_cast<VkBufferCreateInfo *>(&info),
		                &allocCreateInfo,
		                reinterpret_cast<VkBuffer *>(buffer),
		                &allocation,
		                &allocInfo);
	}

	void destroy(vk::Buffer buffer)
	{
		vmaDestroyBuffer(allocator, buffer, allocation);
	}

	void map(void **data) { vmaMapMemory(allocator, allocation, data); }

	void unmap() { vmaUnmapMemory(allocator, allocation); }

	VmaAllocator  allocator{nullptr};
	VmaAllocation allocation{nullptr};
};
