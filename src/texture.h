#pragma once

#include "vulkan_include.h"
#include <memory>

#include "str.h"
#include "list.h"

namespace Impl
{
struct Texture;
}

class VKR_DLL_EXPORT Texture
{
public:
	Texture();

	Texture(uint32_t width, uint32_t height, VkFormat format);
	Texture(Texture &&other);

	Texture(String filename);
	~Texture();

	Texture & operator=(Texture &&other);

	uint32_t levels() const;
	uint32_t size(int level=-1) const;
	uint32_t width(int level=0) const;
	uint32_t height(int level=0) const;
	void *   data() const;
	int      format() const;

private:
	std::unique_ptr<Impl::Texture> m_pimpl;
};
