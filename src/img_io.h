#ifndef IMG_IO_H
#define IMG_IO_H

#include <glm/glm.hpp>

#include <string>

template<typename T>
struct TextureImageHelper
{
	static int   nchannels() { return 0; }
	static float factor() { return 1.f; }
};

template<>
struct TextureImageHelper<uint8_t>
{
	using scalar_type = uint8_t;
	static int     nchannels() { return 1; }
	static uint8_t factor() { return 1; }
};

template<>
struct TextureImageHelper<float>
{
	using scalar_type = float;
	static int   nchannels() { return 1; }
	static float factor() { return 1.f / 255.f; }
};

template<>
struct TextureImageHelper<glm::tvec3<uint8_t>>
{
	using scalar_type = uint8_t;
	static int     nchannels() { return 3; }
	static uint8_t factor() { return 1; }
};

template<>
struct TextureImageHelper<glm::tvec4<uint8_t>>
{
	using scalar_type = uint8_t;
	static int     nchannels() { return 4; }
	static uint8_t factor() { return 1; }
};

template<>
struct TextureImageHelper<glm::vec3>
{
	using scalar_type = float;
	static int   nchannels() { return 3; }
	static float factor() { return 1.f / 255.f; }
};

template<>
struct TextureImageHelper<glm::vec4>
{
	using scalar_type = float;
	static int   nchannels() { return 4; }
	static float factor() { return 1.f / 255.f; }
};

enum class ImageDataType
{
	BYTE,
	FLOAT
};

template<typename T>
struct TextureData
{
	TextureData(uint32_t w, uint32_t h) : width(w), height(h), data(w * h) {}

	uint32_t       width;
	uint32_t       height;
	std::vector<T> data;
};

std::vector<uint8_t> loadImageData(std::string    filename,
                                   ImageDataType* type,
                                   int*           w,
                                   int*           h,
                                   int*           channels,
                                   int            nchannels);

template<typename T>
TextureData<T> loadImage(std::string filename)
{
	int w{0}, h{0}, channels{0};
	int nchannels = TextureImageHelper<T>::nchannels();
	if (nchannels == 0) return TextureData<T>(0, 0);

	ImageDataType type;
	auto data = loadImageData(filename, &type, &w, &h, &channels, nchannels);

	if (type == ImageDataType::FLOAT) {
		float* img = reinterpret_cast<float*>(data.data());
		tfm::printf(
		    "loaded float image from file %s width size (%i, %i) and %i "
		    "channels\n",
		    filename,
		    w,
		    h,
		    nchannels);

		TextureData<T> tx(w, h);
		for (int i = 0; i < w * h; i++) {
			int x = i % w;
			int y = i / w;
			/* int y = h - (i / w) - 1; */
			for (int j = 0; j < nchannels; ++j) {
				reinterpret_cast<typename TextureImageHelper<T>::scalar_type*>(
				    &tx.data[i])[j] =
				    img[y * w * nchannels + x * nchannels + j];
			}
		}
		return tx;
	} else {
		uint8_t* img = data.data();
		tfm::printf(
		    "loading byte image from file %s width size (%i, %i, %i channels) "
		    "...\n",
		    filename,
		    w,
		    h,
		    nchannels);

		TextureData<T> tx(w, h);

		for (int i = 0; i < w * h; i++) {
			int x = i % w;
			int y = i / w;
			/* int y = h - (i / w) - 1; */
			for (int j = 0; j < channels; ++j) {
				reinterpret_cast<typename TextureImageHelper<T>::scalar_type*>(
				    &tx.data[i])[j] =
				    img[y * w * nchannels + x * nchannels + j] *
				    TextureImageHelper<T>::factor();
			}
		}
		tfm::printf("successfully loaded image %s\n", filename);
		return tx;
	}
}

#endif  // IMG_IO_H
