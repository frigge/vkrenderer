#pragma once

#include "vulkan_include.h"
#include <memory>

#include "str.h"
#include "list.h"

namespace Impl
{
struct Texture;
}

class Texture
{
public:
	Texture();

	Texture(uint32_t width, uint32_t height, VkFormat format);
	Texture(uint32_t width, uint32_t height, uint32_t levels, VkFormat format);
	Texture(Texture &&other);

	Texture(const String &filename);
	~Texture();

	Texture & operator=(Texture &&other);

	void load(const String &filename, int channels=0);

	uint32_t levels() const;
	uint32_t channels() const;
	uint32_t setChannels(int channels) const;

	size_t   size(int level = -1) const;
	uint32_t width(int level = 0) const;
	uint32_t height(int level = 0) const;
	void *   data() const;
	int      format() const;
	bool     isValid() const;

private:
	std::unique_ptr<Impl::Texture> m_pimpl;
};
