#pragma once

#include "glm_include.h"
#include "scene.h"

struct ImportedScene
{
	std::vector<Material>    materials;
	std::vector<std::string> material_names;
	std::vector<std::string> object_names;

	std::vector<uint32_t>  objects;
	std::vector<glm::vec3> vertices;
	std::vector<glm::vec3> normals;
	std::vector<glm::vec2> uvs;
	std::vector<uint32_t>  indices;
	std::vector<uint32_t>  materialIds;
};

namespace assimploader
{
ImportedScene load(std::string filename);
}
