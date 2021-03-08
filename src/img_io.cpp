#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

#include "debug_helper.h"
#include "img_io.h"

bool isFloat(const char *filename) { return stbi_is_hdr(filename); }

bool is16Bit(const char *filename) { return stbi_is_16_bit(filename); }

namespace {
void loadFloat(const char *filename,
               int *       w,
               int *       h,
               int *       channels,
               int         nchannels,
               void **     data)
{
	stbi_ldr_to_hdr_scale(1.0f);
	stbi_ldr_to_hdr_gamma(1.0f);
	if (*channels > 0) nchannels = *channels;
	*data = stbi_loadf(filename, w, h, channels, nchannels);

	if (!*channels || !*data || !*w || !*h) {
		printf("Failed to load image %s\n", filename);
		assert(false);
		exit(EXIT_FAILURE);
	}
}

void loadByte(const char *filename,
              int *       w,
              int *       h,
              int *       channels,
              int         nchannels,
              void **     data)
{
    *data = stbi_load(filename, w, h, channels, nchannels);
    if (!*channels || !*data || !*w || !*h) {
        printf("Failed to load image %s\n", filename);
        assert(false);
        exit(EXIT_FAILURE);
    }
}
void loadShort(const char *filename,
              int *       w,
              int *       h,
              int *       channels,
              int         nchannels,
              void **     data)
{
    *data = stbi_load_16(filename, w, h, channels, nchannels);
    if (!*channels || !*data || !*w || !*h) {
        printf("Failed to load image %s\n", filename);
        assert(false);
        exit(EXIT_FAILURE);
    }
}
}  // namespace

ImageType loadImage(const char *filename,
                    int *       w,
                    int *       h,
                    int *       channels,
                    int         nchannels,
                    void **     data)
{
	if (isFloat(filename)) {
		loadFloat(filename, w, h, channels, nchannels, data);
		return ImageType::FLOAT;
	}
	else if(is16Bit(filename)) {
        loadShort(filename, w, h, channels, nchannels, data);
        return ImageType::SHORT;
	} else {
		loadByte(filename, w, h, channels, nchannels, data);
		return ImageType::BYTE;
	}
}

void writeImage(const char *filename, const float* img, uint32_t w, uint32_t h, uint32_t channels)
{
	int success = stbi_write_hdr(filename, w, h, channels, img);
	if(!success) {
        printf("Failed to save image %s: %i\n", filename, success);
        assert(false);
        exit(EXIT_FAILURE);
	}
}

void writeImage(const char *    filename,
                const uint32_t *img,
                uint32_t        w,
                uint32_t        h)
{
	stbi_write_png(filename, w, h, 4, img, 0);
}
