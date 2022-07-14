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

	void addUniformBufferBinding(Device &                device,
	                             const Array<BufferRef> &buffers_,
	                             vk::ShaderStageFlags    shaderStages);
	void addTextureBinding(Device &             device,
	                       Array<vk::ImageView> images,
	                       vk::ShaderStageFlags shaderStages,
	                       bool                 depth = false);

	void addStorageBufferBinding(Device &                device,
	                             const Array<BufferRef> &buffers,
	                             vk::ShaderStageFlags    shaderStages);
	void addStorageImageBinding(Device &             device,
	                            Array<vk::ImageView> images_,
	                            vk::ShaderStageFlags shaderStages);
	void addAccelerationStructureBinding(
	    Device &                                  device,
	    const Array<vk::AccelerationStructureNV> &accelStructs,
	    vk::ShaderStageFlags                      shaderStages);

	void setupDescriptorSetLayout(Device &device);
	void updateDescriptorSets(Device &device);
	void allocateDescriptorSets(Device &device);
	void init(Device &device);

	vk::Device                         dev;
	vk::Filter                         samplerFilter;
	Array<vk::UniqueSampler>           samplers;
	Array<vk::ImageView>               images;
	Array<BufferRef>                   buffers;
	Array<vk::AccelerationStructureNV> accelerationStructures;

	vk::UniqueDescriptorSetLayout layout;
	Array<vk::DescriptorSet>      sets;

	Array<Descriptor> descriptors;

	uint32_t bindingOffset{0};
};
