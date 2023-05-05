#pragma once

#include "context.h"

struct Descriptor
{
	vk::DescriptorType   type;
	vk::ShaderStageFlags shaderStages;

	uint32_t binding;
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

	void updateTextureBinding(uint32_t                    bindingIdx,
	                          const Array<vk::ImageView> &views);

	void updateStorageImageBinding(uint32_t                    bindingIdx,
	                               const Array<vk::ImageView> &views);

	void updateUniformBufferBinding(uint32_t                bindingIdx,
	                                const Array<BufferRef> &buffers);

	void updateStorageBufferBinding(uint32_t                bindingIdx,
	                                const Array<BufferRef> &buffers);

	void updateAccelerationStructureBinding(
	    uint32_t                                  bindingIndex,
	    const Array<vk::AccelerationStructureNV> &accelerationStructures);

	void addTextureBinding(vk::ShaderStageFlags shaderStages,
	                       uint32_t             count,
	                       bool                 depth = false);
	void addUniformBufferBinding(vk::ShaderStageFlags shaderStages,
	                             uint32_t             count);
	void addStorageBufferBinding(vk::ShaderStageFlags shaderStages,
	                             uint32_t             count);
	void addStorageImageBinding(vk::ShaderStageFlags shaderStages,
	                            uint32_t             count);
	void addAccelerationStructureBinding(vk::ShaderStageFlags shaderStages,
	                                     uint32_t             count);

	void setupLayout();
	void allocate();
	void init();

	void reset();

	Device *device;

	vk::Filter               samplerFilter;
	Array<vk::UniqueSampler> samplers;

	//TODO: move this to either Pipeline or Device
	//because the descriptorset itself doen't need it.
	vk::UniqueDescriptorSetLayout layout;
	vk::DescriptorSet set;

	Array<Descriptor> descriptors;
};
