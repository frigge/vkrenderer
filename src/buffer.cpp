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

BufferMapper::BufferMapper(vk::Device device, Buffer &buffer) :
	    buffer(buffer),
	    device(device)
{
	if (buffer.vma_allocator.allocator)
		buffer.vma_allocator.map(&data);
	else
		buffer.cuda_visible_allocator.map(&data);
}

BufferMapper::~BufferMapper()
{
	if (buffer.vma_allocator.allocator)
		buffer.vma_allocator.unmap();
	else
		buffer.cuda_visible_allocator.unmap();
}

CommandBuffer::CommandBuffer() {}

CommandBuffer::CommandBuffer(vk::Device      device,
                             vk::CommandPool pool,
                             vk::Queue       queue) :
    device(device), pool(pool), queue(queue)
{
	vk::CommandBufferAllocateInfo allocInfo;
	allocInfo.setLevel(vk::CommandBufferLevel::ePrimary)
	    .setCommandPool(pool)
	    .setCommandBufferCount(1);

	{
		std::vector<vk::CommandBuffer> commandBuffer =
		    device.allocateCommandBuffers(allocInfo);
		cmd = commandBuffer[0];
	}
}

CommandBuffer::~CommandBuffer() { destroy(); }

void CommandBuffer::destroy()
{
	wait();
	device.freeCommandBuffers(pool, 1, &cmd);
	if (fence) device.destroyFence(fence);
}

void CommandBuffer::begin(vk::CommandBufferUsageFlags usageFlags)
{
	cmd.begin(vk::CommandBufferBeginInfo{usageFlags});
}

void CommandBuffer::end() { cmd.end(); }

void CommandBuffer::submit()
{
	vk::SubmitInfo submitInfo;
	submitInfo.setCommandBufferCount(1).setPCommandBuffers(&cmd);
	queue.submit(submitInfo, nullptr);
}

void CommandBuffer::wait()
{
	if (!fence)
		device.waitIdle();
	else
		device.waitForFences({fence}, VK_TRUE, 0);
}

OneShotCommandBuffer::OneShotCommandBuffer(vk::Device      device,
                                           vk::CommandPool pool,
                                           vk::Queue       queue) :
    CommandBuffer(device, pool, queue)
{
	vk::CommandBufferAllocateInfo allocInfo;
	allocInfo.setLevel(vk::CommandBufferLevel::ePrimary)
	    .setCommandPool(pool)
	    .setCommandBufferCount(1);

	{
		std::vector<vk::CommandBuffer> commandBuffer =
		    device.allocateCommandBuffers(allocInfo);
		cmd = commandBuffer[0];
	}

	cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
}

OneShotCommandBuffer::~OneShotCommandBuffer()
{
	end();
	submit();
}
