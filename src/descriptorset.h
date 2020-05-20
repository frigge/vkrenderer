#pragma once

#include "context.h"

struct Descriptor
{
	vk::DescriptorType   type;
	vk::ShaderStageFlags shaderStages;

	uint32_t binding;
	uint32_t first;
	uint32_t count;
};

struct DescriptorSet
{
	DescriptorSet(Device &device);

	void addUniformBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers,
	                             vk::ShaderStageFlags          shaderStages);
	void addTextureBinding(Device &                   device,
	                       std::vector<vk::ImageView> images,
	                       vk::ShaderStageFlags       shaderStages);

	void addStorageBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers,
	                             vk::ShaderStageFlags          shaderStages);
	void addStorageImageBinding(Device &                   device,
	                            std::vector<vk::ImageView> images,
	                            vk::ShaderStageFlags       shaderStages);
	void addAccelerationStructureBinding(
	    Device &                                        device,
	    const std::vector<vk::AccelerationStructureNV> &accelStructs,
	    vk::ShaderStageFlags                            shaderStages);

	void setupDescriptorSetLayout(Device &device);
	void updateDescriptorSets(Device &device);
	void allocateDescriptorSets(Device &device);
	void init(Device &device);

	Array<vk::UniqueSampler>                samplers;
	Array<vk::ImageView>               inputImages;
	Array<BufferRef>                   bufferRefs;
	Array<vk::AccelerationStructureNV> accelerationStructures;

	vk::UniqueDescriptorSetLayout  descriptorSetLayout;
	std::vector<vk::DescriptorSet> descriptorSets;

	Array<Descriptor> descriptors;
};
