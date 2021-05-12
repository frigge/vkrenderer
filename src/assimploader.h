#pragma once

#if defined(__GNUC__) || defined(__GNUG__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#include "glm_include.h"
#pragma GCC diagnostic pop
#else
#include "glm_include.h"
#endif //__GNUC__

#include <vector>
#include "hashmap.h"
#include "str.h"
#include "vec.h"

struct VertexData
{
	Array<glm::vec3> positions;
	Array<glm::vec3> normals;
	Array<glm::vec3> tangents;
	Array<glm::vec2> uvs;
};

struct TriangleData
{
	Array<uint32_t> indices;
	Array<uint32_t> materials;
};

struct MeshData
{
	Array<uint32_t>  firstIndex;
	Array<uint32_t>  firstVertex;
	Array<uint32_t>  vertexCnt;
	Array<uint32_t>  triangleCnt;
	Array<String>    names;
	Array<glm::mat4> transformations;
	Array<BBox>		 boundingBoxes;
};

struct PBRTextureFileNames
{
	String albedo;
	String specular;
	String roughness;
	String emit;
	String normal;
};

struct Meshes
{
	VertexData                perVertex;
	TriangleData              perTriangle;
	MeshData                  perMesh;
	hashmap<String, uint32_t> meshMap;
};

template<typename T>
struct MaterialProperty
{
	MaterialProperty()                              = default;
	MaterialProperty(const MaterialProperty &other) = default;
	MaterialProperty &operator=(const MaterialProperty &other) = default;

	explicit MaterialProperty(T value) : value(value), texture(~0u) {}

	MaterialProperty &operator=(T value)
	{
		value = value;
		return *this;
	}

	uint32_t texture{~0u};
	T        value{0};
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

namespace geometryloader
{
struct Scene
{
	Array<Material> materials;
	Array<String>   material_names;

	Array<PBRTextureFileNames> textures;
	Meshes                     meshData;
};

Scene load(String filename,
           bool   applyTransformations = true,
           bool   renormalizeOrigins   = false,
           float  scale                = 1.0);
}  // namespace geometryloader
