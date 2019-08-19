#pragma once

#include <vulkan/vulkan.hpp>
#include <memory>

namespace Impl
{
struct Texture;
}

class Texture
{
public:
	Texture(int width, int height, VkFormat format);
	Texture(std::string filename);
	~Texture();

	uint32_t levels() const;
	uint32_t size(int level=-1) const;
	uint32_t width(int level=0) const;
	uint32_t height(int level=0) const;
	void *   data() const;
	int      format() const;

private:
	std::unique_ptr<Impl::Texture> m_pimpl;
};
