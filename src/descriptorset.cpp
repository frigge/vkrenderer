#include "renderer.h"
#include "descriptorset.h"

size_t totalDescriptorSetBindings(const DescriptorSet *set)
{
	return (set->views.size() + set->buffers.size() +
	        set->accelerationStructures.size()) /
		Renderer::MAX_FRAMES_IN_FLIGHT;
}

DescriptorSet::DescriptorSet(Device &device) :
	dev(device.dev)
{
	device.descriptorSetCnt++;
}

DescriptorSet::DescriptorSet(DescriptorSet &&other) :
	dev(std::move(other.dev)),
	samplers(std::move(other.samplers)),
	views(std::move(other.views)),
	buffers(std::move(other.buffers)),
	accelerationStructures(std::move(other.accelerationStructures)),
	layout(std::move(other.layout)),
	sets(std::move(other.sets)),
	descriptors(std::move(other.descriptors))
{
	other.views.clear();
}

DescriptorSet::~DescriptorSet()
{
	if (!views.empty()) views.clear();
}

DescriptorSet &DescriptorSet::operator=(DescriptorSet &&other)
{
	dev                    = std::move(other.dev);
	samplers               = std::move(other.samplers);
	views                  = std::move(other.views);
	buffers                = std::move(other.buffers);
	accelerationStructures = std::move(other.accelerationStructures);
	layout                 = std::move(other.layout);
	sets                   = std::move(other.sets);
	descriptors            = std::move(other.descriptors);
	other.views.clear();
	return *this;
}

void DescriptorSet::setupLayout(Device &device)
{
	if (totalDescriptorSetBindings(this) == 0)
		return;

	Array<vk::DescriptorSetLayoutBinding> bindings;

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
		    .setPBindings(bindings.begin());

		layout = device.dev.createDescriptorSetLayoutUnique(layoutInfo).value;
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
	bindingOffset = 0;
	views.clear();
	buffers.clear();
	samplers.clear();
	accelerationStructures.clear();
	descriptors.clear();
}

void DescriptorSet::update(Device &device)
{
	Array<vk::WriteDescriptorSet> descriptorWrites;
	descriptorWrites.reserve(totalDescriptorSetBindings(this) *
	                         Renderer::MAX_FRAMES_IN_FLIGHT);

	Array<vk::DescriptorImageInfo>  imageInfos;
	imageInfos.resize(views.size());
	Array<vk::DescriptorBufferInfo> bufferInfos;
	bufferInfos.resize(buffers.size());
	Array<vk::WriteDescriptorSetAccelerationStructureNV> accelInfos;
	accelInfos.resize(accelerationStructures.size());

	auto &defaultSampler = *samplers[0];
	auto &depthSampler   = *samplers[1];
	for (const auto &descriptor : descriptors) {
		for (uint32_t i = 0; i < sets.size(); ++i) {
			vk::WriteDescriptorSet desc;
			desc.setDstSet(sets[i])
			    .setDstBinding(descriptor.binding)
			    .setDescriptorType(descriptor.type)
			    .setDescriptorCount(descriptor.count);

			uint32_t offset = descriptor.first + (descriptor.count * i);
			for (uint32_t j = 0; j < descriptor.count; ++j) {
				switch (descriptor.type) {
				case vk::DescriptorType::eUniformBuffer:
				case vk::DescriptorType::eStorageBuffer: {
					bufferInfos[offset + j]
					    .setBuffer(buffers[offset + j].vkbuffer)
					    .setRange(buffers[offset + j].size)
					    .setOffset(0);
					break;
				}
				case vk::DescriptorType::eAccelerationStructureNV: {
					accelInfos[offset + j]
					    .setPAccelerationStructures(
					        &accelerationStructures[offset + j])
					    .setAccelerationStructureCount(1);
					if (j == 0)
						desc.setPNext(&accelInfos[offset]);
					else
						accelInfos[offset + j - 1].setPNext(
						    &accelInfos[offset + j]);
					break;
				}
				case vk::DescriptorType::eStorageImage: {
					imageInfos[offset + j]
					    .setImageView(views[offset + j])
					    .setImageLayout(vk::ImageLayout::eGeneral);
					break;
				}
				case vk::DescriptorType::eCombinedImageSampler: {
					imageInfos[offset + j]
					    .setSampler(descriptor.depth ? depthSampler
					                                 : defaultSampler)
					    .setImageView(views[offset + j])
					    .setImageLayout(
					        vk::ImageLayout::eGeneral);
					break;
				}
				default: break;
				}

				switch (descriptor.type) {
				case vk::DescriptorType::eUniformBuffer:
				case vk::DescriptorType::eStorageBuffer: {
					desc.setPBufferInfo(&bufferInfos[offset]);
					break;
				}
				case vk::DescriptorType::eStorageImage:
				case vk::DescriptorType::eCombinedImageSampler: {
					desc.setPImageInfo(&imageInfos[offset]);
					break;
				}
				default: break;
				}
				descriptorWrites.add(desc);
			}
		}
	}
	device.dev.updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.begin(), 0, nullptr);
}

// TODO: move check whether views are initialized up to the node
// interface and then return the index to the view in the views array
// here so that we can recreate it here.  Alternative: Create a
// ViewDesc struct and pass this here as a parameter instead of the
// vk::ImageView. Create the image views here and make the
// DescriptorSet own them.
// Mirror the above for the other binding types as well obviously.

bool DescriptorSet::addTextureBinding(Device &             device,
                                      Array<vk::ImageView> views_,
                                      vk::ShaderStageFlags shaderStages,
                                      bool                 depth)
{
	uint32_t maxSamplers = device.physicalDevice.getProperties()
		.limits.maxPerStageDescriptorSamplers;

	auto imageCnt = views_.size();
	auto cnt = std::min(uint32_t(imageCnt / Renderer::MAX_FRAMES_IN_FLIGHT),
	                    maxSamplers);

	uint32_t offset = bindingOffset++;
	if (!cnt) return false;
	
	imageCnt *= Renderer::MAX_FRAMES_IN_FLIGHT;

	device.combinedImageSamplerDescriptorCnt += imageCnt;
	descriptors.add({vk::DescriptorType::eCombinedImageSampler,
	                 shaderStages,
	                 offset,
	                 uint32_t(views.size()),
	                 uint32_t(cnt),
	                 depth});

	for (uint32_t i = 0; i < imageCnt; ++i) {
		const auto &img = views_[i];
		views.add(img);
	}

	return true;
}

bool DescriptorSet::addStorageImageBinding(Device &             device,
                                           Array<vk::ImageView> views_,
                                           vk::ShaderStageFlags shaderStages)
{
	auto cnt = views_.size() / Renderer::MAX_FRAMES_IN_FLIGHT;
	uint32_t offset = bindingOffset++;
	if (!cnt) return false;

	device.storageImageDescriptorCnt += views_.size();
	descriptors.add({vk::DescriptorType::eStorageImage,
	                 shaderStages,
	                 offset,
	                 uint32_t(views.size()),
	                 uint32_t(cnt)});

	for (const auto &img : views_) views.add(img);
	return true;
}

bool DescriptorSet::addUniformBufferBinding(Device &                device,
                                            const Array<BufferRef> &buffers_,
                                            vk::ShaderStageFlags shaderStages)
{
	auto cnt = buffers_.size() / Renderer::MAX_FRAMES_IN_FLIGHT;

	uint32_t offset = bindingOffset++;
	if (!cnt) return false;

	device.uboDescriptorCnt += buffers_.size();
	descriptors.add({vk::DescriptorType::eUniformBuffer,
	                       shaderStages,
						   offset,
	                       uint32_t(buffers.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers_) { buffers.add(b); }
	return true;
}

bool DescriptorSet::addStorageBufferBinding(Device &                device,
                                            const Array<BufferRef> &buffers_,
                                            vk::ShaderStageFlags shaderStages)
{
	auto cnt = buffers_.size() / Renderer::MAX_FRAMES_IN_FLIGHT;

	uint32_t offset = bindingOffset++;
	if (!cnt) return false;

	device.storageBufferDescriptorCnt += buffers_.size();
	descriptors.add({vk::DescriptorType::eStorageBuffer,
	                 shaderStages,
					 offset,
	                 uint32_t(buffers.size()),
	                 uint32_t(cnt)});
	for (const auto &b : buffers_) { buffers.add(b); }
	return true;
}

bool DescriptorSet::addAccelerationStructureBinding(
    Device &                                  device,
    const Array<vk::AccelerationStructureNV> &accelStructs,
    vk::ShaderStageFlags                      shaderStages)
{
	auto cnt = accelStructs.size() / Renderer::MAX_FRAMES_IN_FLIGHT;

	uint32_t offset = bindingOffset++;
	if (!cnt) return false;

	device.accelerationStructureDescriptorCnt += accelStructs.size();
	descriptors.add({vk::DescriptorType::eAccelerationStructureNV,
	                 shaderStages,
					 offset,
	                 uint32_t(accelerationStructures.size()),
	                 uint32_t(cnt)});
	for (const auto &accel : accelStructs) {
		accelerationStructures.add(accel);
	}
	return true;
}

void DescriptorSet::allocate(Device &device)
{
	Array<vk::DescriptorSetLayout> layouts;
	for (uint32_t i = 0; i < Renderer::MAX_FRAMES_IN_FLIGHT; ++i) {
		layouts.add(*layout);
	}

	vk::DescriptorSetAllocateInfo allocInfo;

	allocInfo.setDescriptorPool(device.descriptorPool)
	    .setDescriptorSetCount(Renderer::MAX_FRAMES_IN_FLIGHT)
	    .setPSetLayouts(layouts.begin());

	sets.resize(Renderer::MAX_FRAMES_IN_FLIGHT);
	vkAllocateDescriptorSets((VkDevice)device.dev,
	                         (VkDescriptorSetAllocateInfo *)&allocInfo,
	                         (VkDescriptorSet *)sets.begin());
}

void DescriptorSet::init(Device &device)
{
	if (!layout) {
		setupLayout(device);
		if (layout)
			allocate(device);
		else
			return;
	}

	samplers.add(device.dev.createSamplerUnique(defaultSampler(samplerFilter)).value);
	samplers.add(device.dev.createSamplerUnique(depthSampler()).value);

	if (totalDescriptorSetBindings(this) == 0)
		return;
	update(device);
}
