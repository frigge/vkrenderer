#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

#include <string>

#include "debug_helper.h"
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
		auto msg = fmt::format("Failed to load image %s\n", filename);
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
		auto msg = fmt::format("Failed to load image %s\n", filename);
		throw std::runtime_error(msg);
	}
	std::vector<uint8_t> ret(*w * *h * *channels);
	std::copy(data, data + *w * *h * nchannels, ret.begin());

	stbi_image_free(data);
	return ret;
}

}  // namespace

void writeImage(const std::string &       filename,
                const std::vector<float> &img,
                uint32_t                  w,
                uint32_t                  h)
{
	stbi_write_hdr(filename.c_str(), w, h, 4, img.data());
}

void writeImage(const std::string &         filename,
                const std::vector<uint32_t> &img,
                uint32_t                    w,
                uint32_t                    h)
{
	stbi_write_png(filename.c_str(), w, h, 4, img.data(), 0);
}
