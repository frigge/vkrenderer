#include "buffer.h"

template<>
void set_buffer_allocation_helper<VmaVulkanAllocation&>::set(
    VmaVulkanAllocation &allocator, Buffer &buffer)
{
	buffer.vma_allocation = std::forward<VmaVulkanAllocation>(allocator);
}

template<>
void set_buffer_allocation_helper<VmaVulkanAllocation>::set(
    VmaVulkanAllocation allocator, Buffer &buffer)
{
	buffer.vma_allocation = std::forward<VmaVulkanAllocation>(allocator);
}

template<>
void set_buffer_allocation_helper<CudaAccessibleAllocation &>::set(
    CudaAccessibleAllocation &allocator, Buffer &buffer)
{
	buffer.cuda_visible_allocation = std::forward<CudaAccessibleAllocation>(allocator);
}

template<>
void set_buffer_allocation_helper<CudaAccessibleAllocation>::set(
    CudaAccessibleAllocation allocator, Buffer &buffer)
{
	buffer.cuda_visible_allocation = std::forward<CudaAccessibleAllocation>(allocator);
}

void copyBuffer(vk::CommandBuffer cmd, BufferRef srcBuffer, BufferRef dstBuffer)
{
	assert(srcBuffer.vkbuffer);
	assert(dstBuffer.vkbuffer);
	cmd.copyBuffer(srcBuffer.vkbuffer,
	               dstBuffer.vkbuffer,
	               {{0, 0, std::min(srcBuffer.size, dstBuffer.size)}});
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
	void *data{nullptr};

	if (vma_allocation.allocator)
		vma_allocation.map(&data);
	else
		cuda_visible_allocation.map(&data);
	return data;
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
                           vk::PipelineStageFlags dstStages)
{
	vk::BufferMemoryBarrier barrier;
	assert(ref.vkbuffer);
	barrier.setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setBuffer(ref.vkbuffer)
	    .setOffset(0)
	    .setSize(ref.size)
	    .setSrcAccessMask(vk::AccessFlagBits::eMemoryWrite)
	    .setSrcAccessMask(vk::AccessFlagBits::eMemoryRead |
	                      vk::AccessFlagBits::eMemoryWrite);
	cmd.pipelineBarrier(srcStages, dstStages, {}, {}, barrier, {});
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
    device(other.device), pool(other.pool), queue(other.queue), cmd(other.cmd)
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
		    device.allocateCommandBuffers(allocInfo);
		cmd = commandBuffer[0];
	}
}

CommandBuffer::~CommandBuffer() { destroy(); }

CommandBuffer& CommandBuffer::operator=(CommandBuffer &&other)
{
	device    = other.device;
	pool      = other.pool;
	queue     = other.queue;
	cmd       = other.cmd;
	other.cmd = nullptr;
	return *this;
}

void CommandBuffer::destroy()
{
	if (!cmd) return;

	wait();
	device.freeCommandBuffers(pool, 1, &cmd);
}

void CommandBuffer::begin(vk::CommandBufferBeginInfo beginInfo)
{
	cmd.begin(beginInfo);
	initialized = true;
}

void CommandBuffer::end()
{
	cmd.end();
}

void CommandBuffer::submit()
{
	vk::SubmitInfo submitInfo;
	submitInfo.setCommandBufferCount(1).setPCommandBuffers(&cmd);
	queue.submit(submitInfo, nullptr);
}

void CommandBuffer::wait()
{
	device.waitIdle();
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
}
