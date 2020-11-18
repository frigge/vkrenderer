#include "descriptorset.h"

//@EXERCISE_FN 07
size_t totalDescriptorSetBindings(const DescriptorSet *set,
                                  uint32_t             swapchainImageCnt)
{
	return (set->images.size() + set->buffers.size() +
	        set->accelerationStructures.size()) /
	       swapchainImageCnt;
}

//@EXERCISE_METHOD 07
DescriptorSet::DescriptorSet(Device &device) :
	dev(device.dev)
{
	//we need the the total amount of descriptorSets to create a
	//DescriptorPool.
	device.descriptorSetCnt++;
}

DescriptorSet::DescriptorSet(DescriptorSet &&other) :
	dev(std::move(other.dev)),
	samplers(std::move(other.samplers)),
	images(std::move(other.images)),
	buffers(std::move(other.buffers)),
	accelerationStructures(std::move(other.accelerationStructures)),
	layout(std::move(other.layout)),
	sets(std::move(other.sets)),
	descriptors(std::move(other.descriptors))
{
	other.images.clear();
}

DescriptorSet::~DescriptorSet()
{
	for (auto &view : images) {
		// vkDestroyImageView(dev, view, nullptr);
	}
	if (!images.empty())
		images.clear();
}

DescriptorSet &DescriptorSet::operator=(DescriptorSet &&other)
{
	dev                    = std::move(other.dev);
	samplers               = std::move(other.samplers);
	images                 = std::move(other.images);
	buffers                = std::move(other.buffers);
	accelerationStructures = std::move(other.accelerationStructures);
	layout                 = std::move(other.layout);
	sets                   = std::move(other.sets);
	descriptors            = std::move(other.descriptors);
	other.images.clear();
	return *this;
}

//@EXERCISE_METHOD 07
//Think of the DescriptorSetLayout as a struct definition. It just
//describes the layout of the DescriptorSet. So for each descriptor,
//the binding (used to access it in the shader), the type (texture,
//uniform buffer, etc.), the count (for arrays) and the shader stage
//in which you want to use it, are specified.
void DescriptorSet::setupDescriptorSetLayout(Device &device)
{
	//if there are no bindings, there is nothing to do
	if (totalDescriptorSetBindings(this, device.swapchain.images.size()) == 0)
		return;

	Array<vk::DescriptorSetLayoutBinding> bindings;

	for (const auto &descriptor : descriptors) {
		//TODO add a vk::DescriptorSetLayoutBinding to the bindings
		//Array and set the informtation mentioned above
		//@EXERCISE
		bindings.add({});
		bindings.last()
		    .setBinding(descriptor.binding)
		    .setDescriptorType(descriptor.type)
		    .setDescriptorCount(descriptor.count)
		    .setStageFlags(descriptor.shaderStages);
		//<==
	}

	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo layoutInfo;
		layoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.begin());

		layout = device.dev.createDescriptorSetLayoutUnique(layoutInfo);
	}
}

//@EXERCISE_FN 07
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
		.setMipmapMode(vk::SamplerMipmapMode::eNearest)
		.setAddressModeU(vk::SamplerAddressMode::eRepeat)
		.setAddressModeV(vk::SamplerAddressMode::eRepeat)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(12.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);
	// <==

	return samplerInfo;
}

//@EXERCISE_METHOD 07
//Here we connect the descriptors to the actual data
//they are referencing, e.g. which image is the texture in the shader
//referencing etc. In the add*Binding methods, we gathered all the
//necessary information. Now we apply this information to the
//DescriptorSet.
void DescriptorSet::updateDescriptorSets(Device &device)
{
	Array<vk::WriteDescriptorSet> descriptorWrites;
	descriptorWrites.reserve(totalDescriptorSetBindings(this, 1));

	Array<vk::DescriptorImageInfo>  imageInfos;
	imageInfos.resize(images.size());
	Array<vk::DescriptorBufferInfo> bufferInfos;
	bufferInfos.resize(buffers.size());
	Array<vk::WriteDescriptorSetAccelerationStructureNV> accelInfos;
	accelInfos.resize(accelerationStructures.size());

	//there is only one sampler
	auto &sampler = *samplers.last();
	for (const auto &descriptor : descriptors) {
		//there are usually two copies. As always, one for the frame
		//that is currently being rendered and one that is prepared
		//for rendering. The data we want to connect has just as many
		//copies for the very same reason
		for (uint32_t i = 0; i < sets.size(); ++i) {
			vk::WriteDescriptorSet desc;
			//TODO specify the set, binding, type and count of this descriptor
			//@EXERCISE
			desc.setDstSet(sets[i])
			    .setDstBinding(descriptor.binding)
			    .setDescriptorType(descriptor.type)
			    .setDescriptorCount(descriptor.count);
			//<==

			//offset into the stored list of buffers/images
			uint32_t offset = descriptor.first + (descriptor.count * i);
			for (uint32_t j = 0; j < descriptor.count; ++j) {
				switch (descriptor.type) {
				case vk::DescriptorType::eUniformBuffer:
				case vk::DescriptorType::eStorageBuffer: {
					//TODO set the (offset+j)th buffer stored in
					//"buffers" and the range for the (offset+j)th
					//bufferInfos element.
					//@EXERCISE
					bufferInfos[offset + j]
					    .setBuffer(buffers[offset + j].vkbuffer)
					    .setRange(buffers[offset + j].size)
					    .setOffset(0);
					//<==
					break;
				}
				case vk::DescriptorType::eAccelerationStructureNV: {
					//things work a little different for extensions
					//because VkWriteDescriptorSet has no
					//"pAccelerationStructureInfo" so we have to chain
					//the acceleration structures individually to the
					//"pNext" pointer of the
					//VkWriteDescriptorSet. This is a common pattern
					//for extensions in vulkan and the reason pretty
					//much every structure in vulkan has a next
					//pointer.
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
					//TODO set the (offset+j)th imageView as found in
					//"images" for the (offset+j)th imageInfos
					//element.  For imageInfos, you have to specify
					//the imageLayout as well. We always want to
					//access storageImages in the general layout.
					//@EXERCISE
					imageInfos[offset + j]
					    .setImageView(images[offset + j])
					    .setImageLayout(vk::ImageLayout::eGeneral);
					//<==
					break;
				}
				case vk::DescriptorType::eCombinedImageSampler: {
					//TODO set the (offset+j)th imageView as found in
					//"images" for the (offset+j)th imageInfos
					//element.  For imageInfos, you have to specify
					//the imageLayout as well. We always want to
					//access sampled images (textures) in the optimal
					//layout for readonly access from shaders.
					//@EXERCISE
					imageInfos[offset + j]
					    .setSampler(sampler)
					    .setImageView(images[offset + j])
					    .setImageLayout(
					        vk::ImageLayout::eShaderReadOnlyOptimal);
					//<==
					break;
				}
				default: break;
				}

				//here we add the respective bufferInfos and
				//imageInfos structures to the
				//vk::WriteDescriptorSet. Since it takes a pointer, we
				//had to store all the bufferInfos and imageInfos in a
				//big list, so that the memory doesn't vanish before
				//we had a chance to update the actual DescriptorSet.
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
	//TODO perform the actual update (device.dev.updateDescriptorSet)
	//passing in all the descriptorWrites.
	//@EXERCISE
	device.dev.updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.begin(), 0, nullptr);
	//<==
}

//@EXERCISE_METHOD 07
void DescriptorSet::addTextureBinding(Device &             device,
                                      Array<vk::ImageView> images_,
                                      vk::ShaderStageFlags shaderStages)
{
	auto cnt = images_.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += images_.size();
	descriptors.add({vk::DescriptorType::eCombinedImageSampler,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(images.size()),
	                 uint32_t(cnt)});

	for (const auto &img : images_) images.add(img);
}

//@EXERCISE_METHOD 07
void DescriptorSet::addStorageImageBinding(Device &             device,
                                           Array<vk::ImageView> images_,
                                           vk::ShaderStageFlags shaderStages)
{
	auto cnt = images_.size() / device.swapchain.images.size();
	device.storageImageDescriptorCnt += images_.size();
	descriptors.add({vk::DescriptorType::eStorageImage,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(images.size()),
	                 uint32_t(cnt)});

	for (const auto &img : images_) images.add(img);
}

//@EXERCISE_METHOD 07
void DescriptorSet::addUniformBufferBinding(Device &                device,
                                            const Array<BufferRef> &buffers_,
                                            vk::ShaderStageFlags shaderStages)
{
	auto cnt = buffers_.size() / device.swapchain.images.size();
	device.uboDescriptorCnt += buffers_.size();
	descriptors.add({vk::DescriptorType::eUniformBuffer,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(buffers.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers_) { buffers.add(b); }
}

//@EXERCISE_METHOD 07
void DescriptorSet::addStorageBufferBinding(Device &                device,
                                            const Array<BufferRef> &buffers_,
                                            vk::ShaderStageFlags shaderStages)
{
	auto cnt = buffers_.size() / device.swapchain.images.size();
	device.storageBufferDescriptorCnt += buffers_.size();
	descriptors.add({vk::DescriptorType::eStorageBuffer,
	                 shaderStages,
	                 uint32_t(descriptors.size()),
	                 uint32_t(buffers.size()),
	                 uint32_t(cnt)});
	for (const auto &b : buffers_) { buffers.add(b); }
}

//@EXERCISE_METHOD 07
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

//@EXERCISE_METHOD 07
void DescriptorSet::allocateDescriptorSets(Device &device)
{
	Array<vk::DescriptorSetLayout> layouts;
	//We want one descriptor set per swapchain image, since we may
	//want to render one or more frames at the same time. Since they
	//both have the same layout, we simply make copies of the same
	//one.
	for (uint32_t i = 0; i < device.swapchain.images.size(); ++i) {
		layouts.add(*layout);
	}

	vk::DescriptorSetAllocateInfo allocInfo;

	//As alyways, we have two of everything for working on one thing
	//while rendering the other thing.
	//TODO fill the allocInfo and allocate the DescriptorSets. Set
	//the pool, the amount of descriptorSets we want tow create and
	//the layouts. Store the resulting sets in "descriptorSets".
	//@EXERCISE
	allocInfo.setDescriptorPool(device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.begin());

	sets = device.dev.allocateDescriptorSets(allocInfo);
}

//@EXERCISE_METHOD 07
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
