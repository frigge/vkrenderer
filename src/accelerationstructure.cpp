#include "context.h"
#include "accelerationstructure.h"
#include <vulkan/vulkan_core.h>

VkAccelerationStructureBuildGeometryInfoKHR
AccelerationStructure::getBuildInfo() const
{
	VkAccelerationStructureBuildGeometryInfoKHR buildInfo = {};
	buildInfo.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
	buildInfo.type                     = type;
	buildInfo.geometryCount            = geometry.size();
	buildInfo.pGeometries              = geometry.begin();
	buildInfo.dstAccelerationStructure = structure;
	return buildInfo;
}

VkDeviceAddress AccelerationStructure::getAddress() const
{
	VkAccelerationStructureDeviceAddressInfoKHR addrInfo = {};
	addrInfo.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
	addrInfo.accelerationStructure = structure;
	return ctx->dldi.vkGetAccelerationStructureDeviceAddressKHR(ctx->dev,
	                                                            &addrInfo);
}

AccelerationStructure::~AccelerationStructure()
{
	if (!structure) return;

	ctx->dldi.vkDestroyAccelerationStructureKHR(ctx->dev, structure, nullptr);
}

AccelerationStructure::AccelerationStructure(
    AccelerationStructure &&other) noexcept :
    structure(other.structure),
    info(other.info),
    geometry(other.geometry),
    geometryCount(other.geometryCount),
    ctx(other.ctx),
    type(other.type)
{
	other.structure = nullptr;
}

AccelerationStructure &AccelerationStructure ::operator=(
    AccelerationStructure &&other)
{
	structure     = other.structure;
	info          = other.info;
	geometry      = other.geometry;
	geometryCount = other.geometryCount;
	ctx           = other.ctx;
	type          = other.type;

	other.structure = nullptr;
	return *this;
}

void AccelerationStructure::initTopLevel(VulkanDevice         &ctx_,
                                         uint32_t        instanceCount,
                                         VkDeviceAddress instanceData)
{
	ctx = &ctx_;
	geometryCount = instanceCount;
	type          = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
	geometry.add({});
	auto &geo = geometry[0];
	geo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
	geo.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
	geo.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
	geo.geometry.instances.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
	geo.geometry.instances.arrayOfPointers    = VK_FALSE;
	geo.geometry.instances.data.deviceAddress = instanceData;
	info.size = getStructureSize();
}

void AccelerationStructure::initBottomLevel(VulkanDevice         &ctx_,
                                            uint32_t        triangleCount,
                                            VkDeviceAddress vertexData,
                                            VkDeviceAddress indexData,
                                            uint32_t        vertexCnt)
{
	ctx           = &ctx_;
	geometryCount = triangleCount;
	type          = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
	geometry.add({});
	auto &geo = geometry[0];
	geo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
	geo.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
	geo.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
	geo.geometry.triangles.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
	geo.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
	geo.geometry.triangles.indexType    = VK_INDEX_TYPE_UINT32;
	geo.geometry.triangles.vertexStride = sizeof(glm::vec3);
	geo.geometry.triangles.vertexData.deviceAddress = vertexData;
	geo.geometry.triangles.indexData.deviceAddress  = indexData;
	geo.geometry.triangles.maxVertex                = vertexCnt - 1;
}

void AccelerationStructure::create()
{
	info.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
	info.type = type;
	ctx->dldi.vkCreateAccelerationStructureKHR(
	    ctx->dev, &info, nullptr, &structure);
}

size_t AccelerationStructure::getScratchSize() const
{
	VkAccelerationStructureBuildSizesInfoKHR sizeInfo = {};
	sizeInfo.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;

	auto buildInfo = getBuildInfo();
	ctx->dldi.vkGetAccelerationStructureBuildSizesKHR(
	    ctx->dev,
	    VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
	    &buildInfo,
	    &geometryCount,
	    &sizeInfo);

	return sizeInfo.buildScratchSize;
}

size_t AccelerationStructure::getUpdateScratchSize() const
{
	VkAccelerationStructureBuildSizesInfoKHR sizeInfo = {};
	sizeInfo.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;

	auto buildInfo = getBuildInfo();

	ctx->dldi.vkGetAccelerationStructureBuildSizesKHR(
	    ctx->dev,
	    VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
	    &buildInfo,
	    &geometryCount,
	    &sizeInfo);

	return sizeInfo.updateScratchSize;
}

size_t AccelerationStructure::getStructureSize() const
{
	VkAccelerationStructureBuildSizesInfoKHR sizeInfo = {};
	sizeInfo.sType =
	    VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;

	auto buildInfo = getBuildInfo();

	ctx->dldi.vkGetAccelerationStructureBuildSizesKHR(
	    ctx->dev,
	    VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
	    &buildInfo,
	    &geometryCount,
	    &sizeInfo);

	assert(sizeInfo.accelerationStructureSize);
	return sizeInfo.accelerationStructureSize;
}

void AccelerationStructure::build(vk::CommandBuffer cmd,
                                  VkDeviceAddress   scratchData)
{
	vk::MemoryBarrier memoryBarrier;
	memoryBarrier.srcAccessMask =
	    vk::AccessFlagBits::eAccelerationStructureWriteKHR;
	memoryBarrier.dstAccessMask =
	    vk::AccessFlagBits::eAccelerationStructureWriteKHR;

	VkAccelerationStructureBuildRangeInfoKHR buildRange    = {};
	auto                                     buildRangePtr = &buildRange;

	buildRange.primitiveCount  = geometryCount;

	auto buildInfo = getBuildInfo();
	buildInfo.scratchData.deviceAddress = scratchData;

	ctx->dldi.vkCmdBuildAccelerationStructuresKHR(
	    cmd, 1, &buildInfo, &buildRangePtr);

	cmd.pipelineBarrier(
	    vk::PipelineStageFlagBits::eAccelerationStructureBuildKHR,
	    vk::PipelineStageFlagBits::eAccelerationStructureBuildKHR,
	    {},
	    {memoryBarrier},
	    {},
	    {});
}
