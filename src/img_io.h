#pragma once

enum class ImageType
{
	BYTE,
	SHORT,
	FLOAT
};

void writeImage(const char *filename, const float *img, uint32_t w, uint32_t h);
void writeImage(const char *    filename,
                const uint32_t *img,
                uint32_t        w,
                uint32_t        h);

ImageType loadImage(const char *filename,
                    int *       w,
                    int *       h,
                    int *       channels,
                    int         nchannels,
                    void **     data);
