#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

#include <string>

#include "debug_helper.h"
#include "gli/gli.hpp"
#include "img_io.h"

namespace
{
bool isFloat(std::string filename) { return stbi_is_hdr(filename.c_str()); }

std::vector<uint8_t> loadFloat(
    std::string filename, int *w, int *h, int *channels, int nchannels)
{
	stbi_ldr_to_hdr_scale(1.0f);
	stbi_ldr_to_hdr_gamma(1.0f);
	auto *data = stbi_loadf(filename.c_str(), w, h, channels, nchannels);

	if (*channels != nchannels || !data || !*w || !*h) {
		auto msg = tfm::format("Failed to load image %s\n", filename);
		throw std::runtime_error(msg);
	}

	std::vector<uint8_t> ret(*w * *h * sizeof(float) * *channels);
	std::copy(reinterpret_cast<uint8_t *>(data),
	          reinterpret_cast<uint8_t *>(data + *w * *h * nchannels),
	          ret.begin());

	stbi_image_free(data);
	return ret;
}

std::vector<uint8_t> loadByte(
    std::string filename, int *w, int *h, int *channels, int nchannels)
{
	auto *data = stbi_load(filename.c_str(), w, h, channels, nchannels);
	if (*channels != nchannels || !data || !*w || !*h) {
		auto msg = tfm::format("Failed to load image %s\n", filename);
		throw std::runtime_error(msg);
	}
	std::vector<uint8_t> ret(*w * *h * *channels);
	std::copy(data, data + *w * *h * nchannels, ret.begin());

	stbi_image_free(data);
	return ret;
}

std::vector<uint8_t> loadImageGLI(std::string    filename,
                                  ImageDataType *type,
                                  int *          w,
                                  int *          h,
                                  int *          channels,
                                  int            nchannels,
                                  int *          levels,
                                  int *          format)
{
	auto texture = gli::load(filename);

	auto extent = texture.extent();
	*w          = extent.x;
	*h          = extent.y;

	*format = texture.format();

	auto real_channels = gli::component_count(texture.format());
	bool is_normal_map{false};
	size_t size{texture.size(0)};


	if (real_channels == 2) {
		is_normal_map = true;
		*channels = 3;
		size = size / 2 * 3;
	} else {
		*channels = real_channels;
	}

	bool is_float = gli::is_float(texture.format());
	*type         = is_float ? ImageDataType::FLOAT : ImageDataType::BYTE;

	std::vector<uint8_t> ret(size);
	uint8_t *d = texture.data<uint8_t>(0, 0, 0);
	*levels = texture.levels();
	dbout(dbarg(texture.layers()),
	      dbarg(texture.size(0)),
	      dbarg(texture.levels()),
	      dbarg(texture.faces()),
	      dbarg(real_channels),
		  dbarg(*w),
		  dbarg(*h),
		  dbarg(gli::is_compressed(texture.format())));
	if (!is_normal_map) {
		std::copy(d, d + texture.size(0), ret.begin());
	} else {
		for (int i = 0; i < *w * *h; i++) {
			glm::vec3 n{d[i*2], d[i*2+1], 0};
			n.z = sqrt(1.f - n.x * n.x - n.y * n.y);
			ret[i*3]     = n.x;
			ret[i*3 + 1] = n.y;
			ret[i*3 + 2] = n.z;
		}
	}
	return ret;
}

std::vector<uint8_t> loadImageData(std::string    filename,
                                   ImageDataType *type,
                                   int *          w,
                                   int *          h,
                                   int *          channels,
                                   int            nchannels,
                                   int *          levels,
                                   int *          format)
{
	*levels = 1;
	if (filename.find(".dds") != std::string::npos) {
		return loadImageGLI(filename, type, w, h, channels, nchannels, levels, format);
	}
	if (isFloat(filename)) {
		*type = ImageDataType::FLOAT;
		return loadFloat(filename, w, h, channels, nchannels);
	} else {
		*type = ImageDataType::BYTE;
		return loadByte(filename, w, h, channels, nchannels);
	}
}

}  // namespace

TextureData::TextureData(
    uint32_t w, uint32_t h, ImageDataType type, int channels, int levels) :
    width(w),
    height(h),
    channels(channels),
    levels(levels),
    type(type)
{
	uint32_t dsize{1};

	if (type == ImageDataType::FLOAT)
		dsize = 4;

	data.resize(w * h * channels * levels * dsize);
}

TextureData loadImage(std::string filename)
{
	int w{0}, h{0}, channels{0}, levels, format{gli::FORMAT_RGBA8_UINT_PACK8};
	int nchannels = 4;

	ImageDataType type;
	auto data = loadImageData(filename, &type, &w, &h, &channels, nchannels, &levels, &format);

	TextureData tx(w, h, type, channels, levels);
	tx.format = format;
	tx.data = data;
	return tx;
}
