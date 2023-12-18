#include "image.h"
#include "buffer.h"

template<>
void set_buffer_allocation_helper<VmaBufferAllocation&>::set(
    VmaBufferAllocation &allocator, Buffer &buffer)
{
	buffer.vma_allocation = std::forward<VmaBufferAllocation>(allocator);
}

template<>
void set_buffer_allocation_helper<VmaBufferAllocation>::set(
    VmaBufferAllocation allocator, Buffer &buffer)
{
	buffer.vma_allocation = std::forward<VmaBufferAllocation>(allocator);
}

template<>
void set_buffer_allocation_helper<CudaAccessibleBufferAllocation &>::set(
    CudaAccessibleBufferAllocation &allocator, Buffer &buffer)
{
	buffer.cuda_visible_allocation = std::forward<CudaAccessibleBufferAllocation>(allocator);
}

template<>
void set_buffer_allocation_helper<CudaAccessibleBufferAllocation>::set(
    CudaAccessibleBufferAllocation allocator, Buffer &buffer)
{
	buffer.cuda_visible_allocation = std::forward<CudaAccessibleBufferAllocation>(allocator);
}


void BufferRef::memoryBarrier(vk::CommandBuffer      cmd,
                           vk::PipelineStageFlags srcStages,
                           vk::PipelineStageFlags dstStages) const
{
	vk::BufferMemoryBarrier barrier;
	assert(vkbuffer);
	barrier.setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setBuffer(vkbuffer)
	    .setOffset(0)
	    .setSize(size)
	    .setSrcAccessMask(vk::AccessFlagBits::eMemoryWrite)
	    .setDstAccessMask(vk::AccessFlagBits::eMemoryRead |
	                      vk::AccessFlagBits::eMemoryWrite);
	cmd.pipelineBarrier(srcStages, dstStages, {}, {}, barrier, {});
}

Buffer::Buffer(Buffer &&other) :
	    info(other.info),
	    ref(other.ref),
	    cuda_visible_allocation(other.cuda_visible_allocation),
	    vma_allocation(other.vma_allocation)
{
	other.ref.vkbuffer = nullptr;
}

Buffer::~Buffer()
{
	destroy();
}

void Buffer::destroy()
{
	if (ref.vkbuffer)
		{
			if (cuda_visible_allocation.pAllocator)
			cuda_visible_allocation.destroy(ref.vkbuffer);
			else
				vma_allocation.destroy(ref.vkbuffer);
		}
	ref.vkbuffer = nullptr;
}

Buffer &Buffer::operator=(Buffer &&other)
{
	if (ref.vkbuffer) destroy();

	ref                    = other.ref;
	other.ref.vkbuffer     = nullptr;
	info                   = other.info;
	cuda_visible_allocation = other.cuda_visible_allocation;
	vma_allocation          = other.vma_allocation;


	return *this;
}

void* Buffer::map()
{
	void *mapped_data = nullptr;
	if (vma_allocation.allocator)
		vma_allocation.map(&mapped_data);
	else
		cuda_visible_allocation.map(&mapped_data);
	return mapped_data;
}

void Buffer::unmap()
{
	if (vma_allocation.allocator)
		vma_allocation.unmap();
	else
		cuda_visible_allocation.unmap();
}

void Buffer::memoryBarrier(vk::CommandBuffer      cmd,
                           vk::PipelineStageFlags srcStages,
                           vk::PipelineStageFlags dstStages) const
{
	ref.memoryBarrier(cmd, srcStages, dstStages);
}


void Buffer::copyToImage(vk::CommandBuffer cmd, const Image &image) const
{
	auto barrier      = Image::getMemoryBarrier(image.image, 1);
	barrier.oldLayout = vk::ImageLayout::eGeneral;
	barrier.newLayout = vk::ImageLayout::eTransferDstOptimal;
	Image::memoryBarrier(cmd, barrier);
	vk::BufferImageCopy region;
	region.setImageExtent({image.width, image.height, image.depth});
	region.imageSubresource.setAspectMask(vk::ImageAspectFlagBits::eColor)
	    .setLayerCount(1);
	cmd.copyBufferToImage(ref.vkbuffer,
	                      image.image,
	                      vk::ImageLayout::eTransferDstOptimal,
	                      {region});
	barrier.oldLayout = vk::ImageLayout::eTransferDstOptimal;
	barrier.newLayout = vk::ImageLayout::eGeneral;
	Image::memoryBarrier(cmd, barrier);
}

void Buffer::copyTo(vk::CommandBuffer cmd,
                    const BufferRef  &buff,
                    size_t            offset,
                    size_t            size) const
{
	size = std::min(ref.size, std::min(size, buff.size));
	memoryBarrier(cmd);
	cmd.copyBuffer(ref.vkbuffer, buff.vkbuffer, {{0, 0, size}});
	buff.memoryBarrier(cmd);
}

void Buffer::fill(vk::CommandBuffer cmd, uint32_t data)
{
	cmd.fillBuffer(ref.vkbuffer, 0, ref.size, data);
	memoryBarrier(cmd);
}

void Buffer::clear(vk::CommandBuffer cmd)
{
	fill(cmd, 0);
}

VkDeviceAddress Buffer::address(vk::Device dev) const
{
    vk::BufferDeviceAddressInfo info;
    info.buffer = ref.vkbuffer;
    return dev.getBufferAddress(&info);
}

BufferMapper::BufferMapper(Buffer &buffer) :
	    buffer(buffer)
{

	if (!buffer.ref.size)  {
		fprintf(stderr, "Error: Tried to map buffer that is empty\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	data = buffer.map();
}

BufferMapper::BufferMapper(BufferMapper &&other) :
	buffer(other.buffer),
	data(other.data)
{
	other.data = nullptr;
}

BufferMapper::~BufferMapper()
{
	if (!data) return;

	buffer.unmap();
}

BufferMapper& BufferMapper::operator=(BufferMapper &&other)
{
	buffer = std::move(other.buffer);
	data = other.data;
	other.data = nullptr;
	return *this;
}

CommandBuffer::CommandBuffer() {}

CommandBuffer::CommandBuffer(CommandBuffer &&other) :
    device(other.device),
    pool(other.pool),
    queue(other.queue),
    cmd(other.cmd),
    initialized(other.initialized)
{
	other.cmd = nullptr;
}

CommandBuffer::CommandBuffer(vk::Device      device,
                             vk::CommandPool pool,
                             vk::Queue       queue,
                             vk::CommandBufferLevel level) :
    device(device), pool(pool), queue(queue)
{
	vk::CommandBufferAllocateInfo allocInfo;
	allocInfo.setLevel(level)
	    .setCommandPool(pool)
	    .setCommandBufferCount(1);

	{
		std::vector<vk::CommandBuffer> commandBuffer =
		    device.allocateCommandBuffers(allocInfo).value;
		cmd = commandBuffer[0];
	}
}

CommandBuffer::~CommandBuffer() { destroy(); }

CommandBuffer& CommandBuffer::operator=(CommandBuffer &&other)
{
	device      = other.device;
	pool        = other.pool;
	queue       = other.queue;
	cmd         = other.cmd;
	initialized = other.initialized;
	other.cmd   = nullptr;
	return *this;
}

void CommandBuffer::destroy()
{
	if (!cmd) return;

	device.freeCommandBuffers(pool, 1, &cmd);
}

void CommandBuffer::begin(vk::CommandBufferBeginInfo beginInfo)
{
	CHECK_VK_ERROR(cmd.begin(beginInfo));
	initialized = true;
}

void CommandBuffer::end()
{
	CHECK_VK_ERROR(cmd.end());
}

void CommandBuffer::submit(vk::Fence fence)
{
	vk::SubmitInfo submitInfo;
	submitInfo.setCommandBufferCount(1).setPCommandBuffers(&cmd);
	CHECK_VK_ERROR(queue.submit(submitInfo, fence));
}

void CommandBuffer::reset() {
	cmd.reset(vk::CommandBufferResetFlagBits::eReleaseResources);
	initialized = false;
}

OneShotCommandBuffer::OneShotCommandBuffer(vk::Device      device,
                                           vk::CommandPool pool,
                                           vk::Queue       queue) :
    CommandBuffer(device, pool, queue)
{
	begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
}

OneShotCommandBuffer::~OneShotCommandBuffer()
{
	end();
	submit();
	CHECK_VK_ERROR(device.waitIdle());
}
