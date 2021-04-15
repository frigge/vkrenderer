#include "buffer.h"

template<>
void set_buffer_allocator_helper<VmaVulkanAllocation&>::set(
    VmaVulkanAllocation &allocator, Buffer &buffer)
{
	buffer.vma_allocation = std::forward<VmaVulkanAllocation>(allocator);
}

template<>
void set_buffer_allocator_helper<VmaVulkanAllocation>::set(
    VmaVulkanAllocation allocator, Buffer &buffer)
{
	buffer.vma_allocation = std::forward<VmaVulkanAllocation>(allocator);
}

template<>
void set_buffer_allocator_helper<CudaAccessibleAllocation&>::set(
    CudaAccessibleAllocation &allocator, Buffer &buffer)
{
	buffer.cuda_visible_allocator = std::forward<CudaAccessibleAllocation>(allocator);
}

template<>
void set_buffer_allocator_helper<CudaAccessibleAllocation>::set(
    CudaAccessibleAllocation allocator, Buffer &buffer)
{
	buffer.cuda_visible_allocator = std::forward<CudaAccessibleAllocation>(allocator);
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
	    cuda_visible_allocator(other.cuda_visible_allocator),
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
			if (cuda_visible_allocator.allocator)
				cuda_visible_allocator.destroy(ref.vkbuffer);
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
	cuda_visible_allocator = other.cuda_visible_allocator;
	vma_allocation          = other.vma_allocation;

	return *this;
}

void* Buffer::map()
{
	void *data{nullptr};

	if (vma_allocation.allocator)
		vma_allocation.map(&data);
	else
		cuda_visible_allocator.map(&data);
	return data;
}

void Buffer::unmap()
{
	if (vma_allocation.allocator)
		vma_allocation.unmap();
	else
		cuda_visible_allocator.unmap();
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

//@EXERCISE_METHOD 04
BufferMapper::BufferMapper(Buffer &buffer) :
	    buffer(buffer)
{
	//This is, what C++ calls a "RAII" class. The constructor does
	//something and the destructor restores the previous state.
	//Commonly this is used for memory management (see std::unique_ptr
	//or std::vector for example), or mutex lock mechanisms.  Here we
	//will use it to map gpu memory to host memory, so that we can
	//copy data to the gpu.

	if (!buffer.ref.size)  {
		fprintf(stderr, "Error: Tried to map buffer that is empty\n");
		assert(false);
		exit(EXIT_FAILURE);
	}

	//TODO map gpu memory into the data pointer (defined in
	//lib/vkrenderer/buffer.h) using the vma_allocation (see
	//lib/vkrenderer/vkallocator.h)
	//@EXERCISE
	data = buffer.map();
	// <==
}

BufferMapper::BufferMapper(BufferMapper &&other) :
	buffer(other.buffer),
	data(other.data)
{
	other.data = nullptr;
}

//@EXERCISE_METHOD 04
BufferMapper::~BufferMapper()
{
	if (!data) return;

	//TODO unmap gpu memory similar to above
	//@EXERCISE
	buffer.unmap();
	// <==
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

//@EXERCISE_METHOD 06
CommandBuffer::CommandBuffer(vk::Device      device,
                             vk::CommandPool pool,
                             vk::Queue       queue,
							 vk::CommandBufferLevel level) :
    device(device), pool(pool), queue(queue)
{
	vk::CommandBufferAllocateInfo allocInfo;
	//TODO fill in the allocInfo for one primary command buffer and
	//allocate it and store it in 'cmd'.
	//@EXERCISE
	allocInfo.setLevel(level)
	    .setCommandPool(pool)
	    .setCommandBufferCount(1);

	{
		std::vector<vk::CommandBuffer> commandBuffer =
		    device.allocateCommandBuffers(allocInfo);
		cmd = commandBuffer[0];
	}
	//<==
}

//@EXERCISE_METHOD 06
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

//@EXERCISE_METHOD 06
void CommandBuffer::destroy()
{
	if (!cmd) return;

	wait();
	//TODO free the command buffer
	//@EXERCISE
	device.freeCommandBuffers(pool, 1, &cmd);
	//<==
}

//@EXERCISE_METHOD 06
void CommandBuffer::begin(vk::CommandBufferBeginInfo beginInfo)
{
	//TODO begin recording the command buffer
	//@EXERCISE
	cmd.begin(beginInfo);
	initialized = true;
	//<==
}

//@EXERCISE_METHOD 06
void CommandBuffer::end()
{
	//TODO end recording the command buffer
	//@EXERCISE
	cmd.end();
	//<==
}

//@EXERCISE_METHOD 06
void CommandBuffer::submit()
{
	vk::SubmitInfo submitInfo;
	//TODO submit cmd to the queue that was passed in the constructor
	//@EXERCISE
	submitInfo.setCommandBufferCount(1).setPCommandBuffers(&cmd);
	queue.submit(submitInfo, nullptr);
	//<==
}

//@EXERCISE_METHOD 06
void CommandBuffer::wait()
{
	device.waitIdle();
}

void CommandBuffer::reset() {
	cmd.reset();
	initialized = false;
}

//@EXERCISE_METHOD 06
OneShotCommandBuffer::OneShotCommandBuffer(vk::Device      device,
                                           vk::CommandPool pool,
                                           vk::Queue       queue) :
    CommandBuffer(device, pool, queue)
{
	begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
}

//@EXERCISE_METHOD 06
OneShotCommandBuffer::~OneShotCommandBuffer()
{
	end();
	submit();
}
