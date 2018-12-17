#pragma once

#define GLM_FORCE_SWIZZLE
#define GLM_FORCE_RADIANS
#include <glm/glm.hpp>

struct MeshObject
{
	std::vector<glm::vec3>   vertices;
	std::vector<glm::vec3>   normals;
	std::vector<glm::vec2>   uvs;
	std::vector<uint32_t>    objects;
	std::vector<uint32_t>    indices;
	std::vector<uint32_t>    materials;
};

struct Material;
struct ImportedScene
{
	std::vector<Material>   materials;
	std::vector<std::string> material_names;
	std::vector<std::string> object_names;
	MeshObject               meshData;
};

namespace assimploader
{
ImportedScene load(std::string filename);
}
