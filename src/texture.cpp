#include "texture.h"
#include "img_io.h"
#include "gli/gli.hpp"

namespace Impl
{
struct Texture
{
	Texture() { }
	virtual ~Texture() {}
	virtual uint32_t size(int level) const = 0;
	virtual uint32_t width(int level) const = 0;
	virtual uint32_t height(int level) const = 0;

	int      format;
	uint32_t levels;
	void *   data;
};

struct TextureCompressed : public Texture
{
	gli::texture2d tx;

	TextureCompressed(std::string filename) :
		tx(gli::load(filename))
	{
		format = tx.format();

		levels =  tx.levels();
		data = tx.data();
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
		// return std::max(tx[level].extent().x,
		//            gli::block_extent((gli::format)format).x);
	}

	uint32_t height(int level) const override
	{
		return tx[level].extent().y;
		// return std::max(tx[level].extent().y,
		//            gli::block_extent((gli::format)format).y);
	}
};

struct TextureUncompressed : public Texture
{
	std::vector<uint8_t> data;

	TextureUncompressed(std::string filename) {}

	uint32_t size(int level) const override
	{
		return 0;
	}

	uint32_t width(int level) const override
	{
		return 0;
	}

	uint32_t height(int level) const override
	{
		return 0;
	}
};

}  // namespace Impl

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
	return m_pimpl->data;
}
