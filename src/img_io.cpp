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

ImageType loadRaw(const char *filename,
             int *       w,
             int *       h,
             int *       channels,
             int         nchannels,
             void **     data)
{
	auto infile = fopen(filename, "rb");

	struct {
		uint32_t width;
		uint32_t height;
		uint8_t channels : 4;
		uint8_t bytes_per_channel : 4;
	} header;

	fread(&header, sizeof(header), 1, infile);
	size_t size = header.width * header.height * header.channels * header.bytes_per_channel;
	*data = malloc(size);
	fread(*data,
	      header.width * header.height,
	      header.channels * header.bytes_per_channel,
	      infile);

	*w = header.width;
	*h = header.height;
	*channels = header.channels;

	//TODO this restriction can be lifted by manually padding with zeros
	assert(nchannels == 0 || nchannels == header.channels);

	switch(header.bytes_per_channel) {
	case 1: return ImageType::BYTE;
	case 2: return ImageType::SHORT;
	case 4: return ImageType::FLOAT;
	default:
		fprintf(stderr, "unsupported data size: %i\n", header.bytes_per_channel);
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
	size_t len = strlen(filename);
	
	if (strstr(filename, ".raw")) {
		return loadRaw(filename, w, h, channels, nchannels, data);
	}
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

void writeRaw(const char *filename,
              const void *data,
              uint32_t    w,
              uint32_t    h,
              uint8_t     channels,
              uint8_t     bytes_per_channel)
{
	auto outfile = fopen(filename, "wb");
	struct {
		uint32_t width;
		uint32_t height;
		uint8_t channels : 4;
		uint8_t bytes_per_channel : 4;
	} header = { w, h, channels, bytes_per_channel};
	fwrite(&header, sizeof(header), 1, outfile);
	fwrite(data, bytes_per_channel * channels, w * h, outfile);
	fclose(outfile);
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
