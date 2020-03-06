#pragma once
#include "vulkan_include.h"
#include "vkallocator.h"
#include "debug_helper.h"

struct BufferRef
{
	vk::Buffer vkbuffer;
	size_t     size;
};

struct Buffer
{
	Buffer() = default;

	static const VkFlags host_visible_flags =
	    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

	static const VkFlags gpu_only_flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

	template<typename Allocator>
	Buffer(Allocator          &&allocator,
	       size_t               size,
	       vk::BufferUsageFlags usage,
	       VkFlags              memoryProperties,
	       bool                 external = false)
	{
		ref.size = size;
		info.setSize(size).setUsage(usage).setSharingMode(
		    vk::SharingMode::eExclusive);

		assert(usage);
		allocator.allocate(info, &ref.vkbuffer, ref.size, memoryProperties);
		if constexpr (allocator.type == VulkanAllocationType::EXTERN_VISIBLE) {
			cuda_visible_allocator = std::forward<Allocator>(allocator);
		}
		else {
			vma_allocator = std::forward<Allocator>(allocator);
		}
	}

	Buffer(const Buffer &other) = delete;

	Buffer(Buffer &&other) :
	    info(other.info),
	    ref(other.ref),
	    cuda_visible_allocator(other.cuda_visible_allocator),
	    vma_allocator(other.vma_allocator)
	{
		other.ref.vkbuffer = nullptr;
	}

	~Buffer()
	{
		destroy();
	}

	void destroy()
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

	Buffer &operator=(const Buffer &other) = delete;
	Buffer &operator                       =(Buffer &&other)
	{
		if (ref.vkbuffer) destroy();

		ref                    = other.ref;
		other.ref.vkbuffer     = nullptr;
		info                   = other.info;
		cuda_visible_allocator = other.cuda_visible_allocator;
		vma_allocator          = other.vma_allocator;

		return *this;
	}

	vk::BufferCreateInfo info;
	BufferRef            ref;

	CudaAccessibleAllocation cuda_visible_allocator{nullptr};
	VmaVulkanAllocator       vma_allocator{nullptr};
};

struct StagingBuffer : Buffer
{
	template<typename Allocator>
	StagingBuffer(Allocator allocator,
	              size_t    size,
	              VkFlags   memoryProperties = HostVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferSrc,
	           memoryProperties)
	{
	}
};

struct BufferMapper
{
	Buffer &   buffer;
	vk::Device device;
	void *     data;

	BufferMapper(vk::Device device, Buffer &buffer) :
	    buffer(buffer),
	    device(device)
	{
		if (buffer.vma_allocator.allocator)
			buffer.vma_allocator.map(&data);
		else
			buffer.cuda_visible_allocator.map(&data);
	}

	~BufferMapper()
	{
		if (buffer.vma_allocator.allocator)
			buffer.vma_allocator.unmap();
		else
			buffer.cuda_visible_allocator.unmap();
    }
};

struct VertexBuffer : Buffer
{
	using Buffer::Buffer;

	template<typename Allocator>
	VertexBuffer(Allocator allocator,
	             uint32_t  size,
	             VkFlags   memoryProperties = GPUVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eVertexBuffer,
	           memoryProperties)
	{
	}
};

struct IndexBuffer : Buffer
{
	using Buffer::Buffer;

	template<typename Allocator>
	IndexBuffer(Allocator allocator,
	            size_t    size,
	            VkFlags   memoryProperties = GPUVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eIndexBuffer,
	           memoryProperties)
	{
	}
};

struct UniformBuffer : Buffer
{
	using Buffer::Buffer;

	template<typename Allocator>
	UniformBuffer(Allocator allocator,
	              size_t    size,
	              VkFlags   memoryProperties = HostVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eUniformBuffer,
	           memoryProperties)
	{
	}
};

struct ImageTransition
{
	vk::PipelineStageFlags oldStage;
	vk::PipelineStageFlags newStage;
	vk::AccessFlags        srcAccess;
	vk::AccessFlags        dstAccess;

	vk::ImageLayout oldLayout;
	vk::ImageLayout newLayout;
};

inline ImageTransition defaultTransition()
{
	return ImageTransition{vk::PipelineStageFlagBits::eTopOfPipe,
	                       vk::PipelineStageFlagBits::eColorAttachmentOutput,
	                       {},
	                       vk::AccessFlagBits::eColorAttachmentRead |
	                           vk::AccessFlagBits::eColorAttachmentWrite,
							   vk::ImageLayout::eUndefined,
							   vk::ImageLayout::eGeneral};
}

struct Image
{
	Image() = default;

	Image(VmaAllocator         allocator,
	      vk::Device           device,
	      uint32_t             width,
	      uint32_t             height,
	      uint32_t             depth,
	      uint32_t             levels,
	      vk::Format           format,
	      vk::ImageUsageFlags  usage,
	      vk::ImageAspectFlags aspect) :
	    device(device),
	    allocator(allocator),

	    width(width),
	    height(height),
		depth(depth),
	    levels(levels)
	{
		assert((VkFlags)format);

		auto imageType     = vk::ImageType::e2D;
		auto imageViewType = vk::ImageViewType::e2D;
		if (depth > 1) {
			imageType     = vk::ImageType::e3D;
			imageViewType = vk::ImageViewType::e3D;
		}
		info.setImageType(imageType)
		    .setMipLevels(levels)
		    .setArrayLayers(1)
		    .setFormat(format)
		    .setInitialLayout(layout)
		    .setUsage(usage)
		    .setSharingMode(vk::SharingMode::eExclusive)
		    .extent.setWidth(width)
		    .setHeight(height)
		    .setDepth(depth);

		VmaAllocationCreateInfo createInfo = {};
		createInfo.requiredFlags           = GPUVisible::flags;

		VmaAllocationInfo allocInfo = {};

		auto res = vmaCreateImage(allocator,
		                          reinterpret_cast<VkImageCreateInfo *>(&info),
		                          &createInfo,
		                          reinterpret_cast<VkImage *>(&image),
		                          &allocation,
		                          &allocInfo);

		if (res != VK_SUCCESS) dbout(vk::to_string(vk::Result(res)));

		vk::ImageViewCreateInfo viewInfo;
		viewInfo.setImage(image)
		    .setViewType(imageViewType)
		    .setFormat(format)
		    .setSubresourceRange({aspect, 0, 1, 0, 1});

		view = device.createImageView(viewInfo);
	}

	~Image()
	{
		if (image) destroy();
	}

	Image(const Image &other) = delete;
	Image(Image &&other) :
	    info{other.info},
	    image{other.image},
	    view{std::move(other.view)},
	    device{other.device},
	    allocator{other.allocator},
	    allocation{other.allocation},

		layout{other.layout},
	    width{other.width},
	    height{other.height},
	    depth{other.depth},
	    levels{other.levels}
	{
		other.image = nullptr;
	}

	Image &operator=(const Image &other) = delete;
	Image &operator                      =(Image &&other)
	{
		info        = other.info;
		image       = other.image;
		other.image = nullptr;
		view        = other.view;
		device      = other.device;
		allocator   = other.allocator;
		allocation  = other.allocation;

		layout      = other.layout;
		width       = other.width;
		height      = other.height;
		depth       = other.depth;
		levels      = other.levels;
		return *this;
	}

	vk::ImageMemoryBarrier getMemoryBarrier()
	{
		vk::ImageMemoryBarrier barrier;
		barrier.setOldLayout(layout)
			.setNewLayout(layout)
			.setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
			.setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
			.setImage(image)
			.setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, levels, 0, 1});

		return barrier;
	}

	void memoryBarrier(vk::CommandBuffer      cmd,
	                   vk::ImageMemoryBarrier barrier,
	                   vk::PipelineStageFlags srcStages,
	                   vk::PipelineStageFlags dstStages)
	{
		cmd.pipelineBarrier(srcStages, dstStages, {}, {}, {}, {barrier});
	}

	void setLayout(vk::CommandBuffer cmd, ImageTransition transition)
	{
		auto barrier = getMemoryBarrier();
		barrier.setOldLayout(transition.oldLayout)
		    .setNewLayout(transition.newLayout)
		    .setDstAccessMask(transition.dstAccess);
		// .setSrcAccessMask(transition.srcAccess);

		using StageFlags = vk::PipelineStageFlagBits;
		memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);

		layout = transition.newLayout;
	}

	void setLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout)
	{
		auto transition = defaultTransition();
		transition.newLayout = newLayout;
		setLayout(cmd, transition);
	}

	void setDepthLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout)
	{
		auto barrier = getMemoryBarrier();
		ImageTransition transition{
		    vk::PipelineStageFlagBits::eTopOfPipe,
		    vk::PipelineStageFlagBits::eEarlyFragmentTests,
		    {},
		    vk::AccessFlagBits::eDepthStencilAttachmentRead |
		        vk::AccessFlagBits::eDepthStencilAttachmentWrite};

		barrier.setNewLayout(newLayout)
		    .setDstAccessMask(transition.dstAccess)
		    .setSrcAccessMask(transition.srcAccess);

		barrier.setSubresourceRange(
		    {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});

		using StageFlags = vk::PipelineStageFlagBits;
		memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);

		layout = transition.newLayout;
	}

	void destroy()
	{
		device.destroyImageView(view);
		vmaDestroyImage(allocator, image, allocation);
		image = nullptr;
	}


	vk::ImageCreateInfo info;

	vk::Image           image;
	vk::ImageView       view;
	vk::Device          device;
	VmaAllocator        allocator;
	VmaAllocation       allocation;

	vk::ImageLayout     layout{vk::ImageLayout::eUndefined};
	uint32_t            width;
	uint32_t            height;
	uint32_t            depth;
	uint32_t            levels;
};

struct CommandBuffer
{
	vk::Device        device;
	vk::CommandPool   pool;
	vk::CommandBuffer cmd;
	vk::Queue         queue;
	vk::Fence         fence;

	CommandBuffer() {}

	CommandBuffer(vk::Device device, vk::CommandPool pool, vk::Queue queue) :
		device(device),
		pool(pool),
		queue(queue)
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

	~CommandBuffer()
	{
		destroy();
	}

	void destroy()
	{
		wait();
		device.freeCommandBuffers(pool, 1, &cmd);
		if (fence)
			device.destroyFence(fence);
	}

	void begin(vk::CommandBufferUsageFlags usageFlags =
	               vk::CommandBufferUsageFlagBits::eOneTimeSubmit)
	{
		cmd.begin(vk::CommandBufferBeginInfo{usageFlags});
	}

	void end()
	{
		cmd.end();
	}

	void submit()
	{
		vk::SubmitInfo submitInfo;
		submitInfo.setCommandBufferCount(1)
			.setPCommandBuffers(&cmd);
		queue.submit(submitInfo, nullptr);
	}

	void wait()
	{
		if (!fence)
			device.waitIdle();
		else
			device.waitForFences({fence}, VK_TRUE, 0);
	}
};

struct OneShotCommandBuffer : CommandBuffer
{
	OneShotCommandBuffer(vk::Device      device,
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

	~OneShotCommandBuffer()
	{
		end();
		submit();
	}
};
