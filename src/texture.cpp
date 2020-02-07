#include "texture.h"
#include "img_io.h"
#include "gli/gli.hpp"
#include "vulkan_include.h"

namespace Impl
{
struct Texture
{
	Texture() { }
	virtual ~Texture() {}
	virtual uint32_t size(int level) const   = 0;
	virtual uint32_t width(int level) const  = 0;
	virtual uint32_t height(int level) const = 0;
	virtual void *   data()                  = 0;

	int      format;
	uint32_t levels;
};

struct TextureCompressed : public Texture
{
	gli::texture2d tx;

	TextureCompressed(std::string filename) :
		tx(gli::load(filename))
	{
		format = tx.format();

		levels =  tx.levels();
	};

	uint32_t size(int level) const override
	{
		if (level == -1)
			return tx.size();
		else
			return tx[level].size();
	}

	uint32_t width(int level) const override
	{
		return tx[level].extent().x;
	}

	uint32_t height(int level) const override
	{
		return tx[level].extent().y;
	}

	void *data() override { return tx.data(); }
};

struct TextureUncompressed : public Texture
{
	std::vector<uint8_t>  tx;
	std::vector<uint32_t> mipmapSizes;
	std::vector<uint32_t> mipmapWidth;
	std::vector<uint32_t> mipmapHeight;

	TextureUncompressed(std::string filename) {}
	TextureUncompressed(uint32_t width, uint32_t height, VkFormat f)
	{
		format = f;
		size_t s{width * height};
		switch (f) {
		case VK_FORMAT_R8G8B8A8_SNORM:
			s *= sizeof(char) * 4;
			break;
		case VK_FORMAT_R8G8B8A8_UNORM:
			s *= sizeof(char) * 4;
			break;
		case VK_FORMAT_R32G32B32A32_SFLOAT:
			s *= sizeof(float) * 4;
			break;
		case VK_FORMAT_R32_SFLOAT:
			s *= sizeof(float) * 1;
			break;
		default:
			throw std::runtime_error("texture format not supported");
		}
		mipmapSizes.emplace_back(s);
		mipmapWidth.emplace_back(width);
		mipmapHeight.emplace_back(height);
		tx.resize(s);
		levels = 1;
	}

	uint32_t size(int level) const override
	{
		if (level == -1)
			return tx.size();
		return mipmapSizes[level];
	}

	uint32_t width(int level) const override
	{
		return mipmapWidth[level];
	}

	uint32_t height(int level) const override
	{
		return mipmapHeight[level];
	}

	void *data() override { return tx.data(); }
};

}  // namespace Impl

Texture::Texture(int width, int height, VkFormat format) :
	m_pimpl{std::make_unique<Impl::TextureUncompressed>(width, height, format)}
{
}

Texture::Texture(std::string filename)
{
	if (filename.find(".dds") != std::string::npos) {
		m_pimpl = std::make_unique<Impl::TextureCompressed>(filename);
	} else {
		m_pimpl = std::make_unique<Impl::TextureUncompressed>(filename);
	}
}

Texture::~Texture() = default;

uint32_t Texture::width(int level) const
{
	return m_pimpl->width(level);
}

uint32_t Texture::height(int level) const
{
	return m_pimpl->height(level);
}

//-1 is total size
uint32_t Texture::size(int level) const
{
	return m_pimpl->size(level);
}

uint32_t Texture::levels() const
{
	return m_pimpl->levels;
}

int Texture::format() const
{
	return m_pimpl->format;
}

void* Texture::data() const
{
	return m_pimpl->data();
}
