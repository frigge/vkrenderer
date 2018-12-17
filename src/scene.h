#pragma once

#define GLM_FORCE_SWIZZLE
#define GLM_FORCE_RADIANS
#include <glm/glm.hpp>
#include <vector>

#include <tinyformat/tinyformat.h>

struct Material
{
	glm::vec3 albedo{glm::vec3(0.9)};
	glm::vec3 specular{glm::vec3(0.0)};
	glm::vec3 normal{glm::vec3(0, 0, 1)};
	float     roughness{0};

	Material(glm::vec3 albedo    = glm::vec3(0.9),
	         glm::vec3 specular  = glm::vec3(0.0),
	         float     roughness = 0) :
	    albedo(albedo),
	    specular(specular),
	    roughness(roughness)
	{
	}
};

struct Triangle
{
	uint32_t v0idx{~0u};
	uint32_t v1idx{~0u};
	uint32_t v2idx{~0u};

	Triangle(uint32_t v0, uint32_t v1, uint32_t v2) :
	    v0idx(v0),
	    v1idx(v1),
	    v2idx(v2)
	{
	}
};

struct Scene
{
	std::vector<Triangle>  triangles;
	std::vector<uint32_t>  triangleObjects;
	std::vector<glm::vec3> vertices;
	std::vector<glm::vec3> normals;
	std::vector<glm::vec2> textureCoords;
	std::vector<Material>  materials;
};
