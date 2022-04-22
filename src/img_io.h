#pragma once

enum class ImageType
{
	BYTE,
	SHORT,
	FLOAT
};

void writeImage(const char *filename, const float *img, uint32_t w, uint32_t h, uint32_t channels = 4);
void writeImage(const char *    filename,
                const uint32_t *img,
                uint32_t        w,
                uint32_t        h);

void writeRaw(const char *filename,
              const void *data,
              uint32_t    w,
              uint32_t    h,
              uint8_t     channels,
              uint8_t     bytes_per_channel);

ImageType loadImage(const char *filename,
                    int *       w,
                    int *       h,
                    int *       channels,
                    int         nchannels,
                    void **     data);
