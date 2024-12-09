#pragma once
#include "vkallocator.h"

struct Device;

struct AccelerationStructure
{
	AccelerationStructure() {};
	AccelerationStructure(AccelerationStructure &&other) noexcept;

	AccelerationStructure(const AccelerationStructure &other) = delete;

	~AccelerationStructure();
	AccelerationStructure &operator=(const AccelerationStructure &other) = delete;

	AccelerationStructure &operator=(AccelerationStructure &&other);

	void initTopLevel(Device         &ctx_,
	                  uint32_t        instanceCount,
	                  VkDeviceAddress instanceData);
	void initBottomLevel(Device         &ctx_,
	                     uint32_t        triangleCount,
	                     VkDeviceAddress vertexData,
	                     VkDeviceAddress indexData,
	                     uint32_t        vertexCnt);
	void create();

	VkDeviceAddress getAddress() const;

	size_t getScratchSize() const;
	size_t getUpdateScratchSize() const;
	size_t getStructureSize() const;

	VkAccelerationStructureBuildGeometryInfoKHR getBuildInfo() const;
	void build(vk::CommandBuffer cmd, VkDeviceAddress scratchData);

	// Bottomlevel has 1, top level has one per primitive
	Array<VkAccelerationStructureGeometryKHR> geometry;
	uint32_t                                  geometryCount = 0;
	Device                                   *ctx           = nullptr;
	VkAccelerationStructureKHR                structure     = nullptr;
	VkAccelerationStructureCreateInfoKHR      info          = {};
	VkAccelerationStructureTypeKHR            type;
};
