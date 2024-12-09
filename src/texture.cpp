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
	virtual size_t   size(int level) const   = 0;
	virtual uint32_t width(int level) const  = 0;
	virtual uint32_t height(int level) const = 0;
	virtual void    *data()                  = 0;
	virtual bool     isValid() const         = 0;

	int      format{0};
	uint32_t levels{1};
};

struct TextureCompressed : public Texture
{
	gli::texture2d tx;

	TextureCompressed(const String &filename)
	{
		tx = gli::texture2d(gli::load(filename.begin()));
		format   = tx.format();
		levels   =  tx.levels();
	}

	size_t size(int level) const override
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
	bool  isValid() const override { return width(0) >= 4 && height(0) >= 4; }
};

struct TextureUncompressed : public Texture
{
	Array<uint8_t>  tx;
	Array<uint32_t> mipmapSizes;
	Array<uint32_t> mipmapWidth;
	Array<uint32_t> mipmapHeight;

	TextureUncompressed(const String &filename, int channels)
	{
		int w = 0;
		int h = 0;
		int c = channels;

		uint8_t *data;
		size_t size = 0;
		auto type = loadImage(filename.begin(), &w, &h, &c, channels, (void **)&data);
		if (!channels) channels = c;
		if (type == ImageType::FLOAT) {
			size = w * h * channels * sizeof(float);
			switch (channels) {
			case 1: {
				format = VK_FORMAT_R32_SFLOAT;
				break;
			}
			case 2: {
				format = VK_FORMAT_R32G32_SFLOAT;
				break;
			}
			case 3: {
				format = VK_FORMAT_R32G32B32_SFLOAT;
				break;
			}
			case 4: {
				format = VK_FORMAT_R32G32B32A32_SFLOAT;
				break;
			}
			default: {
				fprintf(stderr,
				        "ERROR: other numbers of channels are not yet "
				        "supported for float images(%i)\n",
				        channels);
				assert(false);
				exit(EXIT_FAILURE);
			}
			}
		} else if (type == ImageType::SHORT) {
            size = w * h * channels * 2;
            switch (channels) {
            case 3: {
                format = VK_FORMAT_R16G16B16_UNORM;
                break;
            }
            case 4: {
                format = VK_FORMAT_R16G16B16A16_UNORM;
                break;
            }
            default: {
                fprintf(stderr,
                        "ERROR: other numbers of channels are not yet "
                        "supported for 16bit images(%i)\n",
                        channels);
                assert(false);
                exit(EXIT_FAILURE);
            }
            }
		} else if (type == ImageType::BYTE) {
			size = w * h * channels;
			switch (channels) {
			case 3: {
				format = VK_FORMAT_R8G8B8_UNORM;
				break;
			}
			case 4: {
				format = VK_FORMAT_R8G8B8A8_UNORM;
				break;
			}
			default: {
				fprintf(stderr,
				        "ERROR: other numbers of channels are not yet "
				        "supported for byte images(%i)\n",
				        channels);
				assert(false);
				exit(EXIT_FAILURE);
			}
			}
		}
        auto* tmp = (uint8_t*) frg::aligned_alloc(8, size);
		memcpy(tmp, data, size);
		tx.take(tmp, size);
        free(data);
		mipmapSizes.add(size);
		mipmapWidth.add(w);
		mipmapHeight.add(h);
		levels = 1;
	}

	TextureUncompressed(uint32_t width, uint32_t height, VkFormat f)
//	    todo replace with this?
//	    : TextureUncompressed(width, height, 1, f)
	{
		format = f;
		size_t s{width * height};
		switch (f) {
		case VK_FORMAT_R8G8B8A8_SNORM:
			s *= sizeof(char) * 4;
			break;
		case VK_FORMAT_R8G8B8_UNORM:
			s *= sizeof(char) * 3;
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
		case VK_FORMAT_R32G32_SFLOAT:
			s *= sizeof(float) * 2;
			break;
		case VK_FORMAT_R8_UNORM:
			// s *= 1; 
			break;
		default:
			fprintf(stderr, "texture format not supported\n");
			assert(false);
			exit(EXIT_FAILURE);
		}
		mipmapSizes.add(s);
		mipmapWidth.add(width);
		mipmapHeight.add(height);
		tx.resize(s);
		levels = 1;
	}

	TextureUncompressed(uint32_t width, uint32_t height, uint32_t levels, VkFormat f)
	{
		format = f;
		this->levels = levels;

		size_t total_size = 0;
		size_t channel_size;
		switch (f) {
		case VK_FORMAT_R8G8B8A8_SNORM:
			channel_size = sizeof(char) * 4;
			break;
		case VK_FORMAT_R8G8B8A8_UNORM:
			channel_size = sizeof(char) * 4;
			break;
		case VK_FORMAT_R32G32B32A32_SFLOAT:
			channel_size = sizeof(float) * 4;
			break;
		case VK_FORMAT_R32_SFLOAT:
			channel_size = sizeof(float) * 1;
			break;
		case VK_FORMAT_R32G32_SFLOAT:
			channel_size = sizeof(float) * 2;
			break;
		case VK_FORMAT_R8_UNORM:
			channel_size = 1;
			break;
		default:
			fprintf(stderr, "texture format not supported\n");
			assert(false);
			exit(EXIT_FAILURE);
		}
		
		uint32_t level_width = width, level_height = height;
		for (uint32_t l = 0; l < levels; ++l) {
			uint32_t level_size = channel_size * level_width * level_height;
			total_size += level_size;
			
			mipmapSizes.add(level_size);
			mipmapWidth.add(level_width);
			mipmapHeight.add(level_height);
			
			level_width = level_width >> 1;
			level_height = level_height >> 1;
		}

		tx.resize(total_size);
	}

	size_t size(int level) const override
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

	bool isValid() const override { return !tx.empty(); }

	void *data() override { return tx.begin(); }
};

}  // namespace Impl

Texture::Texture() = default;
Texture::Texture(uint32_t width, uint32_t height, VkFormat format) :
    m_pimpl{std::make_unique<Impl::TextureUncompressed>(width, height, format)}
{
}

Texture::Texture(uint32_t width, uint32_t height, uint32_t levels, VkFormat format) :
    m_pimpl{std::make_unique<Impl::TextureUncompressed>(width, height, levels, format)}
{
}

Texture::Texture(const String &filename)
{
}

Texture::Texture(Texture &&other) : m_pimpl(std::move(other.m_pimpl)) {};

Texture::~Texture() = default;

Texture &Texture::operator=(Texture &&other)
{
	m_pimpl = std::move(other.m_pimpl);
	return *this;
}

void Texture::load(const String &filename, int channels)
{
	if (filename.contains(".dds")) {
		m_pimpl = std::make_unique<Impl::TextureCompressed>(filename);
	} else {
		m_pimpl = std::make_unique<Impl::TextureUncompressed>(filename, channels);
	}
}

uint32_t Texture::width(int level) const
{
	return m_pimpl->width(level);
}

uint32_t Texture::height(int level) const
{
	return m_pimpl->height(level);
}

bool Texture::isValid() const { return m_pimpl->isValid(); }

//-1 is total size
size_t Texture::size(int level) const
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
