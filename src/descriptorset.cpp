#include "renderer.h"
#include "descriptorset.h"

DescriptorSet::DescriptorSet(VulkanDevice &device_) :
	device(&device_)
{
	device_.descriptorSetCnt++;
}

DescriptorSet::DescriptorSet(DescriptorSet &&other) :
	device(other.device),
	samplerFilter(other.samplerFilter),
	samplers(std::move(other.samplers)),
	layout(std::move(other.layout)),
	set(std::move(other.set)),
	descriptors(std::move(other.descriptors))
{
}

DescriptorSet::~DescriptorSet()
{
}

DescriptorSet &DescriptorSet::operator=(DescriptorSet &&other)
{
	device        = other.device;
	samplerFilter = std::move(other.samplerFilter);
	samplers      = std::move(other.samplers);
	layout        = std::move(other.layout);
	set           = std::move(other.set);
	descriptors   = std::move(other.descriptors);
	return *this;
}

void DescriptorSet::setupLayout()
{
	Array<vk::DescriptorSetLayoutBinding> bindings;
	bindings.reserve(descriptors.size());

	for (const auto &descriptor : descriptors) {
		bindings.add({});
		bindings.last()
		    .setBinding(descriptor.binding)
		    .setDescriptorType(descriptor.type)
		    .setDescriptorCount(descriptor.count)
		    .setStageFlags(descriptor.shaderStages);
	}

	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo layoutInfo;
		layoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.begin())
			.setFlags(vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool);

		vk::DescriptorSetLayoutBindingFlagsCreateInfo bindingFlags;
		Array<vk::DescriptorBindingFlags>             flags;
		flags.resize(bindings.size());
		for (uint32_t i = 0; i < bindings.size(); ++i) {
			flags[i] = vk::DescriptorBindingFlagBits::eUpdateAfterBind |
			           vk::DescriptorBindingFlagBits::eUpdateUnusedWhilePending;
		}
		bindingFlags.setBindingCount(flags.size())
		    .setPBindingFlags(flags.begin());

		layoutInfo.setPNext(&bindingFlags);

		layout = device->dev.createDescriptorSetLayoutUnique(layoutInfo).value;
	}
}

vk::SamplerCreateInfo defaultSampler(vk::Filter filter)
{
	vk::SamplerCreateInfo samplerInfo;
	samplerInfo.setCompareOp(vk::CompareOp::eAlways)
		.setMagFilter(filter)
		.setMinFilter(filter)
		.setMipmapMode(vk::SamplerMipmapMode::eLinear)
		.setAddressModeU(vk::SamplerAddressMode::eRepeat)
		.setAddressModeV(vk::SamplerAddressMode::eRepeat)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(12.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);

	return samplerInfo;
}

vk::SamplerCreateInfo depthSampler()
{
	vk::SamplerCreateInfo samplerInfo;
	samplerInfo.setCompareOp(vk::CompareOp::eLess)
		.setCompareEnable(true)
		.setMagFilter(vk::Filter::eLinear)
		.setMinFilter(vk::Filter::eLinear)
		.setMipmapMode(vk::SamplerMipmapMode::eNearest)
		.setAddressModeU(vk::SamplerAddressMode::eRepeat)
		.setAddressModeV(vk::SamplerAddressMode::eRepeat)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(12.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);

	return samplerInfo;
}

void DescriptorSet::reset()
{
	samplers.clear();
	descriptors.clear();
}

void DescriptorSet::addTextureBinding(vk::ShaderStageFlags shaderStages,
                                      uint32_t             count,
                                      bool                 depth)
{
	device->combinedImageSamplerDescriptorCnt += count;
	descriptors.add({vk::DescriptorType::eCombinedImageSampler,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
					 count,
	                 depth});
}

void DescriptorSet::addStorageImageBinding(vk::ShaderStageFlags shaderStages, uint32_t count)
{
	device->storageImageDescriptorCnt += count;
	descriptors.add({vk::DescriptorType::eStorageImage,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 count});
}

void DescriptorSet::addUniformBufferBinding(vk::ShaderStageFlags shaderStages, uint32_t count)
{
	device->uboDescriptorCnt += count;
	descriptors.add({vk::DescriptorType::eUniformBuffer,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 count});
}

void DescriptorSet::addStorageBufferBinding(vk::ShaderStageFlags shaderStages, uint32_t count)
{
	device->storageBufferDescriptorCnt += count;
	descriptors.add({vk::DescriptorType::eStorageBuffer,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 count});
}

void DescriptorSet::addAccelerationStructureBinding(
    vk::ShaderStageFlags shaderStages, uint32_t count)
{
	device->accelerationStructureDescriptorCnt += count;
	descriptors.add({vk::DescriptorType::eAccelerationStructureKHR,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 count});
}

void DescriptorSet::updateTextureBinding(uint32_t                 bindingIdx,
                                         ArrayView<vk::ImageView> views)
{
	if (views.empty()) return;

	Array<vk::DescriptorImageInfo>  imageInfos;
	imageInfos.resize(views.size());

	const auto &descriptor = descriptors[bindingIdx];

	assert(descriptor.type == vk::DescriptorType::eCombinedImageSampler);
	assert(descriptor.count == views.size());

	vk::WriteDescriptorSet desc;
	desc.setDstSet(set)
	    .setDstBinding(descriptor.binding)
	    .setDescriptorType(descriptor.type)
	    .setDescriptorCount(descriptor.count);

	auto &defaultSampler = *samplers[0];
	auto &depthSampler   = *samplers[1];

	for (uint32_t i = 0; i < views.size(); ++i)
		imageInfos[i]
			.setSampler(descriptor.depth ? depthSampler : defaultSampler)
			.setImageView(views[i])
			.setImageLayout(vk::ImageLayout::eGeneral);

	desc.setPImageInfo(imageInfos.begin());
	device->dev.updateDescriptorSets(1, &desc, 0, nullptr);
}

void DescriptorSet::updateStorageImageBinding(uint32_t bindingIdx,
                                              ArrayView<vk::ImageView> views)
{
	if (views.empty()) return;

	Array<vk::DescriptorImageInfo>  imageInfos;
	imageInfos.resize(views.size());

	const auto &descriptor = descriptors[bindingIdx];
	assert(descriptor.type == vk::DescriptorType::eStorageImage);
	assert(descriptor.count == views.size());

	vk::WriteDescriptorSet desc;
	desc.setDstSet(set)
	    .setDstBinding(descriptor.binding)
	    .setDescriptorType(descriptor.type)
	    .setDescriptorCount(descriptor.count);

	for (uint32_t i = 0; i < views.size(); ++i) {
		imageInfos[i]
			.setImageView(views[i])
			.setImageLayout(vk::ImageLayout::eGeneral);
	}

	desc.setPImageInfo(imageInfos.begin());
	device->dev.updateDescriptorSets(1, &desc, 0, nullptr);
}

void DescriptorSet::updateUniformBufferBinding(uint32_t             bindingIdx,
                                               ArrayView<BufferRef> buffers)
{
	if (buffers.empty()) return;

	const auto &descriptor = descriptors[bindingIdx];
	assert(descriptor.type == vk::DescriptorType::eUniformBuffer);
	assert(descriptor.count == buffers.size());

	vk::WriteDescriptorSet desc;
	desc.setDstSet(set)
	    .setDstBinding(descriptor.binding)
	    .setDescriptorType(descriptor.type)
	    .setDescriptorCount(descriptor.count);

	Array<vk::DescriptorBufferInfo> bufferInfos;
	bufferInfos.resize(buffers.size());

	for (uint32_t i = 0; i < buffers.size(); ++i) {
		bufferInfos[i]
			.setBuffer(buffers[i].vkbuffer)
			.setRange(buffers[i].size)
			.setOffset(0);
	}

	desc.setPBufferInfo(bufferInfos.begin());
	device->dev.updateDescriptorSets(1, &desc, 0, nullptr);
}

void DescriptorSet::updateStorageBufferBinding(uint32_t             bindingIdx,
                                               ArrayView<BufferRef> buffers)
{
	if (buffers.empty()) return;

	const auto &descriptor = descriptors[bindingIdx];
	assert(descriptor.type == vk::DescriptorType::eStorageBuffer);
	assert(descriptor.count == buffers.size());

	vk::WriteDescriptorSet desc;
	desc.setDstSet(set)
	    .setDstBinding(descriptor.binding)
	    .setDescriptorType(descriptor.type)
	    .setDescriptorCount(descriptor.count);

	Array<vk::DescriptorBufferInfo> bufferInfos;
	bufferInfos.resize(buffers.size());

	for (uint32_t i = 0; i < buffers.size(); ++i) {
		bufferInfos[i]
			.setBuffer(buffers[i].vkbuffer)
			.setRange(buffers[i].size)
			.setOffset(0);
	}

	desc.setPBufferInfo(bufferInfos.begin());
	device->dev.updateDescriptorSets(1, &desc, 0, nullptr);
}

void DescriptorSet::updateAccelerationStructureBinding(
    uint32_t                               bindingIdx,
    ArrayView<vk::AccelerationStructureKHR> accelerationStructures)
{
	const auto &descriptor = descriptors[bindingIdx];
	assert(descriptor.type == vk::DescriptorType::eAccelerationStructureKHR);

	vk::WriteDescriptorSet desc;
	desc.setDstSet(set)
	    .setDstBinding(descriptor.binding)
	    .setDescriptorType(descriptor.type)
	    .setDescriptorCount(descriptor.count);

	vk::WriteDescriptorSetAccelerationStructureKHR accelInfo;
	accelInfo.setPAccelerationStructures(accelerationStructures.begin())
	    .setAccelerationStructureCount(accelerationStructures.size());

	desc.setPNext(&accelInfo);
	device->dev.updateDescriptorSets(1, &desc, 0, nullptr);
}

void DescriptorSet::allocate()
{
	vk::DescriptorSetAllocateInfo allocInfo;

	vk::DescriptorSetLayout layouts[1] = {layout.get()};
	allocInfo.setDescriptorPool(device->descriptorPool)
	    .setDescriptorSetCount(1)
	    .setPSetLayouts(layouts);

	vkAllocateDescriptorSets((VkDevice)device->dev,
	                         (VkDescriptorSetAllocateInfo *)&allocInfo,
	                         (VkDescriptorSet *)&set);
}

void DescriptorSet::init()
{
	if (!layout) {
		setupLayout();
		if (layout) {
			allocate();
		} else {
			return;
		}
	}

	samplers.add(device->dev.createSamplerUnique(defaultSampler(samplerFilter)).value);
	samplers.add(device->dev.createSamplerUnique(depthSampler()).value);
}
