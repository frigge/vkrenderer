#pragma once

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#include <glm/glm.hpp>
#pragma GCC diagnostic pop

#include <vector>

struct MeshObject
{
	std::vector<glm::vec3> vertices;
	std::vector<glm::vec3> normals;
	std::vector<glm::vec3> tangents;
	std::vector<glm::vec2> uvs;
	std::vector<uint32_t>  objects;
	std::vector<uint32_t>  indices;
	std::vector<uint32_t>  materials;
};

struct TextureMap
{
	std::string albedo;
	std::string specular;
	std::string roughness;
	std::string emit;
	std::string normal;
};

template<typename T>
struct MaterialProperty
{
	MaterialProperty()                              = default;
	MaterialProperty(const MaterialProperty &other) = default;
	MaterialProperty &operator=(const MaterialProperty &other) = default;

	explicit MaterialProperty(T value) : value(value), texture(~0u) {}
	uint32_t texture{~0u};
	T        value{0};

	MaterialProperty &operator=(T value)
	{
		value = value;
		return *this;
	}
};

struct Material
{
	MaterialProperty<glm::vec3> albedo{glm::vec3(0.9)};
	MaterialProperty<glm::vec3> emit{glm::vec3(0.0)};
	MaterialProperty<glm::vec3> specular{glm::vec3(0.0)};
	MaterialProperty<glm::vec3> normal{glm::vec3(0, 0, 1)};
	MaterialProperty<float>     roughness{0};
	float                       ior{1.0};

	Material(glm::vec3 albedo    = glm::vec3(0.9),
	         glm::vec3 emit      = glm::vec3(0.0),
	         glm::vec3 specular  = glm::vec3(0.0),
	         float     roughness = 0) :
	    albedo(albedo),
	    emit(emit),
	    specular(specular),
	    roughness(roughness),
	    ior(1.0)
	{
	}
};

struct ImportedScene
{
	std::vector<Material>   materials;
	std::vector<TextureMap> textures;

	std::vector<std::string> material_names;
	std::vector<std::string> object_names;
	MeshObject               meshData;
};

namespace geometryloader
{
ImportedScene load(std::string filename);
}
