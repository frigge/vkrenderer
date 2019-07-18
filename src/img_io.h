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
	NONE,
	BYTE,
	FLOAT
};

struct TextureData
{
	TextureData() = default;

	TextureData(
	    uint32_t w, uint32_t h, ImageDataType type, int channels, int levels);

	uint32_t             width{0};
	uint32_t             height{0};
	uint32_t             channels{0};
	uint32_t             levels{0};
	uint32_t             format{0};
	ImageDataType        type{ImageDataType::NONE};

	std::vector<uint8_t> data;
};

TextureData loadImage(std::string filename);

#endif  // IMG_IO_H
