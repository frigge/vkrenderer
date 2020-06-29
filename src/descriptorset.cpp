#include "descriptorset.h"

size_t totalDescriptorSetBindings(const DescriptorSet *set,
                                  uint32_t             swapchainImageCnt)
{
	return (set->inputImages.size() + set->bufferRefs.size() +
	        set->accelerationStructures.size()) /
	       swapchainImageCnt;
}

//@EXCERCISE_METHOD 07
DescriptorSet::DescriptorSet(Device &device)
{
	device.descriptorSetCnt++;
}

//@EXCERCISE_METHOD 05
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

//@EXCERCISE_FN 07
vk::SamplerCreateInfo defaultSampler()
{
	vk::SamplerCreateInfo samplerInfo;
	//The sampler is what enables us to query values from a
	//texture. For now we will just use one sampler for everythin.
	//TODO configure the sampler to use bilinear sampling, to repeat
	//in u and v direction and clamp in w direction.
	//@EXERCISE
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
	// <==

	return samplerInfo;
}

//@EXCERCISE_METHOD 07
void DescriptorSet::updateDescriptorSets(Device &device)
{
	Array<vk::WriteDescriptorSet> descriptorWrites;
	descriptorWrites.reserve(totalDescriptorSetBindings(this, 1));

	Array<vk::DescriptorImageInfo>  imageInfos;
	imageInfos.resize(inputImages.size());
	Array<vk::DescriptorBufferInfo> bufferInfos;
	bufferInfos.resize(bufferRefs.size());
	Array<vk::WriteDescriptorSetAccelerationStructureNV> accelInfos;
	accelInfos.resize(accelerationStructures.size());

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
				descriptorWrites.add(desc);
			}
		}
	}
	device.dev.updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.begin(), 0, nullptr);
}

//@EXCERCISE_METHOD 07
void DescriptorSet::addTextureBinding(Device &                   device,
                                      std::vector<vk::ImageView> images,
                                      vk::ShaderStageFlags       shaderStages)
{
	auto cnt = images.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += images.size();
	descriptors.add({vk::DescriptorType::eCombinedImageSampler,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(inputImages.size()),
	                 uint32_t(cnt)});

	for (const auto &img : images) inputImages.add(img);
}

//@EXCERCISE_METHOD 07
void DescriptorSet::addStorageImageBinding(Device &                   device,
                                           std::vector<vk::ImageView> images,
                                           vk::ShaderStageFlags shaderStages)
{
	auto cnt = images.size() / device.swapchain.images.size();
	device.storageImageDescriptorCnt += images.size();
	descriptors.add({vk::DescriptorType::eStorageImage,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(inputImages.size()),
	                 uint32_t(cnt)});

	for (const auto &img : images) inputImages.add(img);
}

//@EXCERCISE_METHOD 07
void DescriptorSet::addUniformBufferBinding(
    Device &                      device,
    const std::vector<BufferRef> &buffers,
    vk::ShaderStageFlags          shaderStages)
{
	auto cnt = buffers.size() / device.swapchain.images.size();
	device.uboDescriptorCnt += buffers.size();
	descriptors.add({vk::DescriptorType::eUniformBuffer,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(bufferRefs.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers) { bufferRefs.add(b); }
}

//@EXCERCISE_METHOD 07
void DescriptorSet::addStorageBufferBinding(
    Device &                      device,
    const std::vector<BufferRef> &buffers,
    vk::ShaderStageFlags          shaderStages)
{
	auto cnt = buffers.size() / device.swapchain.images.size();
	device.storageBufferDescriptorCnt += buffers.size();
	descriptors.add({vk::DescriptorType::eStorageBuffer,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(bufferRefs.size()),
	                 uint32_t(cnt)});
	for (const auto &b : buffers) { bufferRefs.add(b); }
}

void DescriptorSet::addAccelerationStructureBinding(
    Device &                                        device,
    const std::vector<vk::AccelerationStructureNV> &accelStructs,
    vk::ShaderStageFlags                            shaderStages)
{
	auto cnt = accelStructs.size() / device.swapchain.images.size();
	device.accelerationStructureDescriptorCnt += accelStructs.size();
	descriptors.add({vk::DescriptorType::eAccelerationStructureNV,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(accelerationStructures.size()),
	                 uint32_t(cnt)});
	for (const auto &accel : accelStructs) {
		accelerationStructures.add(accel);
	}
}

//@EXCERCISE_METHOD 05
void DescriptorSet::allocateDescriptorSets(Device &device)
{
	Array<vk::DescriptorSetLayout> layouts;
	//TODO copy the descriptorSetLayout for each swapchain image. We
	//want one descriptor set per swapchain image, since we may want
	//to render one or more frames while at the same time update data
	//on one or more descriptor sets at the same time.
	//@EXERCISE
	for (uint32_t i = 0; i < device.swapchain.images.size(); ++i) {
		layouts.add(*descriptorSetLayout);
	}
	// <==

	vk::DescriptorSetAllocateInfo allocInfo;

	//TODO fill the allocInfo structure and allocate the descriptor sets.
	//@EXERCISE
	allocInfo.setDescriptorPool(device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.begin());
	// <==

	descriptorSets = device.dev.allocateDescriptorSets(allocInfo);
}

//@EXCERCISE_METHOD 07
void DescriptorSet::init(Device &device)
{
	setupDescriptorSetLayout(device);

	//we use just one bilinear sampler for everything
	samplers.add(device.dev.createSamplerUnique(defaultSampler()));

	if (totalDescriptorSetBindings(this, device.swapchain.images.size()) == 0)
		return;
	allocateDescriptorSets(device);
	updateDescriptorSets(device);
}
