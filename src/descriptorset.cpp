#include "descriptorset.h"

size_t totalDescriptorSetBindings(const DescriptorSet *set,
                                  uint32_t             swapchainImageCnt)
{
	return (set->inputImages.size() + set->bufferRefs.size() +
	        set->accelerationStructures.size()) /
	       swapchainImageCnt;
}

DescriptorSet::DescriptorSet(Device &device)
{
	device.descriptorSetCnt++;
}

void DescriptorSet::setupDescriptorSetLayout(Device &device)
{
	if (totalDescriptorSetBindings(this, device.swapchain.images.size()) == 0)
		return;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;

	for (const auto &descriptor : descriptors) {
		bindings.emplace_back();
		bindings.back()
		    .setBinding(descriptor.binding)
		    .setDescriptorType(descriptor.type)
		    .setDescriptorCount(descriptor.count)
		    .setStageFlags(descriptor.shaderStages);
	}

	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
		descriptorSetLayoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.data());

		descriptorSetLayout = device.dev.createDescriptorSetLayoutUnique(
		    descriptorSetLayoutInfo);
	}
}

vk::SamplerCreateInfo defaultSampler()
{
	vk::SamplerCreateInfo samplerInfo;
	samplerInfo.setCompareOp(vk::CompareOp::eAlways)
		.setMagFilter(vk::Filter::eLinear)
		.setMinFilter(vk::Filter::eLinear)
		.setMipmapMode(vk::SamplerMipmapMode::eLinear)
		.setAddressModeU(vk::SamplerAddressMode::eRepeat)
		.setAddressModeV(vk::SamplerAddressMode::eRepeat)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(12.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);

	return samplerInfo;
}

void DescriptorSet::setupDescriptorWrites(
	Device &device,
    std::vector<vk::WriteDescriptorSet> &  descriptorWrites,
    std::vector<vk::DescriptorBufferInfo> &bufferInfos,
    std::vector<vk::DescriptorImageInfo> & imageInfos,
    std::vector<vk::WriteDescriptorSetAccelerationStructureNV> &accelInfos)
{
	auto &sampler = *samplers.last();
	for (const auto &descriptor : descriptors) {
		for (uint32_t i = 0; i < descriptorSets.size(); ++i) {
			vk::WriteDescriptorSet desc;
			desc.setDstSet(descriptorSets[i])
			    .setDstBinding(descriptor.binding)
			    .setDescriptorType(descriptor.type)
			    .setDescriptorCount(descriptor.count);

			uint32_t offset = descriptor.first + (descriptor.count * i);
			for (uint32_t j = 0; j < descriptor.count; ++j) {
				switch (descriptor.type) {
				case vk::DescriptorType::eUniformBuffer:
				case vk::DescriptorType::eStorageBuffer: {
					bufferInfos[offset + j]
					    .setBuffer(bufferRefs[offset + j].vkbuffer)
					    .setRange(bufferRefs[offset + j].size)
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
					    .setSampler(sampler)
					    .setImageView(inputImages[offset + j])
					    .setImageLayout(vk::ImageLayout::eGeneral);
					break;
				}
				case vk::DescriptorType::eCombinedImageSampler: {
					imageInfos[offset + j]
					    .setSampler(sampler)
					    .setImageView(inputImages[offset + j])
					    .setImageLayout(
					        vk::ImageLayout::eShaderReadOnlyOptimal);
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
				descriptorWrites.push_back(desc);
			}
		}
	}
}

void DescriptorSet::setupDescriptorSets(Device &device)
{
	std::vector<vk::WriteDescriptorSet> descriptorWrites;
	descriptorWrites.reserve(totalDescriptorSetBindings(this, 1));

	std::vector<vk::DescriptorImageInfo>  imageInfos(inputImages.size());
	std::vector<vk::DescriptorBufferInfo> bufferInfos(bufferRefs.size());
	std::vector<vk::WriteDescriptorSetAccelerationStructureNV> accelInfos(
	    accelerationStructures.size());

	setupDescriptorWrites(
	    device, descriptorWrites, bufferInfos, imageInfos, accelInfos);

	device.dev.updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.data(), 0, nullptr);
}

void DescriptorSet::addTextureBinding(Device &                   device,
                                      std::vector<vk::ImageView> images,
                                      vk::ShaderStageFlags       shaderStages)
{
	auto cnt = images.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += cnt;

	descriptors.push_back({vk::DescriptorType::eCombinedImageSampler,
						   shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(inputImages.size()),
	                       uint32_t(cnt)});

	for (const auto &img : images) inputImages.push_back(img);
}

void DescriptorSet::addStorageImageBinding(Device &                   device,
                                           std::vector<vk::ImageView> images,
                                           vk::ShaderStageFlags shaderStages)
{
	auto cnt = images.size() / device.swapchain.images.size();
	device.storageImageDescriptorCnt += cnt;

	descriptors.push_back({vk::DescriptorType::eStorageImage,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(inputImages.size()),
	                       uint32_t(cnt)});

	for (const auto &img : images) inputImages.push_back(img);
}

void DescriptorSet::addUniformBufferBinding(
    Device &                      device,
    const std::vector<BufferRef> &buffers,
    vk::ShaderStageFlags          shaderStages)
{
	size_t cnt = buffers.size() / device.swapchain.images.size();
	device.uboDescriptorCnt += cnt;
	descriptors.push_back({vk::DescriptorType::eUniformBuffer,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(bufferRefs.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers) { bufferRefs.push_back(b); }
}

void DescriptorSet::addStorageBufferBinding(
    Device &                      device,
    const std::vector<BufferRef> &buffers,
    vk::ShaderStageFlags          shaderStages)
{
	size_t cnt = buffers.size() / device.swapchain.images.size();
	device.storageBufferDescriptorCnt += cnt;
	descriptors.push_back({vk::DescriptorType::eStorageBuffer,
						   shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(bufferRefs.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers) { bufferRefs.push_back(b); }
}

void DescriptorSet::addAccelerationStructureBinding(
    Device &                                        device,
    const std::vector<vk::AccelerationStructureNV> &accelStructs,
    vk::ShaderStageFlags                            shaderStages)
{
	size_t cnt = accelStructs.size() / device.swapchain.images.size();
	device.accelerationStructureDescriptorCnt += cnt;

	descriptors.push_back({vk::DescriptorType::eAccelerationStructureNV,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(accelerationStructures.size()),
	                       uint32_t(cnt)});
	for (const auto &accel : accelStructs) {
		accelerationStructures.push_back(accel);
	}
}

void DescriptorSet::allocateDescriptorSets(Device &device)
{
	Array<vk::DescriptorSetLayout> layouts;
	for (uint32_t i = 0; i < device.swapchain.images.size(); ++i) {
		layouts.add(*descriptorSetLayout);
	}

	vk::DescriptorSetAllocateInfo allocInfo;
	allocInfo.setDescriptorPool(device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.begin());

	descriptorSets = device.dev.allocateDescriptorSets(allocInfo);
}

void DescriptorSet::init(Device &device)
{
	setupDescriptorSetLayout(device);
	samplers.add(device.dev.createSamplerUnique(defaultSampler()));

	if (totalDescriptorSetBindings(this, device.swapchain.images.size()) == 0)
		return;
	allocateDescriptorSets(device);
	setupDescriptorSets(device);
}
