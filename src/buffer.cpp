#include "buffer.h"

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
	    vma_allocator(other.vma_allocator)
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
				vma_allocator.destroy(ref.vkbuffer);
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
	vma_allocator          = other.vma_allocator;

	return *this;
}

//@EXERCISE_METHOD 04
BufferMapper::BufferMapper(vk::Device device, Buffer &buffer) :
	    buffer(buffer),
	    device(device)
{
	//This is, what C++ calls a "RAII" class. The constructor does
	//something and the destructor restores the previous state.
	//Commonly this is used for memory management (see std::unique_ptr
	//or std::vector for example), or mutex lock mechanisms.  Here we
	//will use it to map gpu memory to host memory, so that we can
	//copy data to the gpu.

	//TODO map gpu memory into the data pointer (defined in
	//lib/vkrenderer/buffer.h) using the vma_allocator (see
	//lib/vkrenderer/vkallocator.h)
	//@EXERCISE
	if (buffer.vma_allocator.allocator)
		buffer.vma_allocator.map(&data);
	else
		buffer.cuda_visible_allocator.map(&data);
	// <==
}

//@EXERCISE_METHOD 04
BufferMapper::~BufferMapper()
{
	//TODO unmap gpu memory similar to above
	//@EXERCISE
	if (buffer.vma_allocator.allocator)
		buffer.vma_allocator.unmap();
	else
		buffer.cuda_visible_allocator.unmap();
	// <==
}

CommandBuffer::CommandBuffer() {}

//@EXERCISE_METHOD 06
CommandBuffer::CommandBuffer(vk::Device      device,
                             vk::CommandPool pool,
                             vk::Queue       queue) :
    device(device), pool(pool), queue(queue)
{
	vk::CommandBufferAllocateInfo allocInfo;
	//TODO fill in the allocInfo for one primary command buffer and
	//allocate it and store it in 'cmd'.
	//@EXERCISE
	allocInfo.setLevel(vk::CommandBufferLevel::ePrimary)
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

//@EXERCISE_METHOD 06
void CommandBuffer::destroy()
{
	wait();
	//TODO free the command buffer
	//@EXERCISE
	device.freeCommandBuffers(pool, 1, &cmd);
	//<==
	if (fence) device.destroyFence(fence);
}

//@EXERCISE_METHOD 06
void CommandBuffer::begin(vk::CommandBufferUsageFlags usageFlags)
{
	//TODO begin recording the command buffer
	//@EXERCISE
	cmd.begin(vk::CommandBufferBeginInfo{usageFlags});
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
	if (!fence)
		device.waitIdle();
	else
		device.waitForFences({fence}, VK_TRUE, 0);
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
