#pragma once

#include "context.h"

struct Descriptor
{
	vk::DescriptorType   type;
	vk::ShaderStageFlags shaderStages;

	uint32_t binding;
	uint32_t first;
	uint32_t count;
	bool     depth{false};
};

struct DescriptorSet
{
	DescriptorSet(Device &device);
	DescriptorSet(const DescriptorSet &other) = delete;
	DescriptorSet(DescriptorSet &&other);

	~DescriptorSet();

	DescriptorSet &operator=(const DescriptorSet &other) = delete;
	DescriptorSet &operator=(DescriptorSet &&other);

	bool addUniformBufferBinding(Device &                device,
	                             const Array<BufferRef> &buffers_,
	                             vk::ShaderStageFlags    shaderStages);
	bool addTextureBinding(Device &             device,
	                       Array<vk::ImageView> images,
	                       vk::ShaderStageFlags shaderStages,
	                       bool                 depth = false);

	bool addStorageBufferBinding(Device &                device,
	                             const Array<BufferRef> &buffers,
	                             vk::ShaderStageFlags    shaderStages);
	bool addStorageImageBinding(Device &             device,
	                            Array<vk::ImageView> images_,
	                            vk::ShaderStageFlags shaderStages);
	bool addAccelerationStructureBinding(
	    Device &                                  device,
	    const Array<vk::AccelerationStructureNV> &accelStructs,
	    vk::ShaderStageFlags                      shaderStages);

	void setupDescriptorSetLayout(Device &device);
	void updateDescriptorSets(Device &device);
	void allocateDescriptorSets(Device &device);
	void init(Device &device);
	void reset();

	vk::Device                         dev;
	vk::Filter                         samplerFilter;
	Array<vk::UniqueSampler>           samplers;
	Array<vk::ImageView>               views;
	Array<BufferRef>                   buffers;
	Array<vk::AccelerationStructureNV> accelerationStructures;

	vk::UniqueDescriptorSetLayout layout;
	Array<vk::DescriptorSet>      sets;

	Array<Descriptor> descriptors;

	uint32_t bindingOffset{0};
};
