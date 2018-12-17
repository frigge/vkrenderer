#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include <string>

#include "scene.h"

#include "assimploader.h"

class AssimpImporter
{
public:
	AssimpImporter(std::string filename) : filename_(filename) {}

	ImportedScene import()
	{
		Assimp::Importer importer;

		auto flags = aiProcess_JoinIdenticalVertices
			| aiProcess_PreTransformVertices
			| aiProcess_ConvertToLeftHanded
			| aiProcess_GenSmoothNormals
			| aiProcess_Triangulate;
			

		scene = importer.ReadFile(filename_, flags);
		if (!scene)
			throw std::runtime_error("could not open file " + filename_);


		impscene.materials.resize(scene->mNumMaterials);
		impscene.material_names.resize(scene->mNumMaterials);
		for(int i = 0; i < scene->mNumMaterials; ++i) {
			parseMaterial(scene->mMaterials[i], i);
		}

		traverseScene(scene->mRootNode);

		return impscene;
	}

private:
	glm::mat4 convert(const aiMatrix4x4 &ait) const
	{
		return glm::mat4(ait.a1, ait.a2, ait.a3, ait.a4,
							ait.b1, ait.b2, ait.b3, ait.b4,
							ait.c1, ait.c2, ait.c3, ait.c4,
							ait.d1, ait.d2, ait.d3, ait.d4);
	}

	glm::mat4 worldTrans(const aiNode *n)
	{
		glm::mat4 ret(1);
		do {
			ret = convert(n->mTransformation) * ret;
		} while (n = n->mParent);
		return ret;
	}

	void traverseScene(const aiNode *n)
	{
		for (int i = 0; i < n->mNumMeshes; ++i) {
			auto *mesh = scene->mMeshes[n->mMeshes[i]];
			std::string name = tfm::format("%s_mesh%i", n->mName.C_Str(), i);
			impscene.object_names.push_back(name);
			parseMesh(mesh, worldTrans(n));
		}

		for(int i = 0; i < n->mNumChildren; ++i) {
			traverseScene(n->mChildren[i]);
		}
	}

	void parseMesh(aiMesh *aim, glm::mat4 trans)
	{
		auto &verts = impscene.meshData.vertices;
		auto &normals = impscene.meshData.normals;
		auto &uvs = impscene.meshData.uvs;
		auto offset = verts.size();
		auto &polygons = impscene.meshData.indices;
		impscene.meshData.objects.push_back(polygons.size() / 3);


		verts.resize(offset + aim->mNumVertices);
		normals.resize(offset + aim->mNumVertices);

		tfm::printf(
		    "########## DEBUG: Reading Mesh %s with %s vertices and %s "
		    "triangles\n",
			impscene.object_names.back(),
		    aim->mNumVertices,
		    aim->mNumFaces);

		bool has_uvs{false};
		if (aim->mTextureCoords[0]) {
			has_uvs = true;
			uvs.resize(offset + aim->mNumVertices);
		}
		
		for (int i = 0; i < aim->mNumVertices; ++i) {
			auto v            = trans * glm::vec4(aim->mVertices[i].x,
                                       aim->mVertices[i].y,
                                       aim->mVertices[i].z,
                                       1);
			verts[i + offset] = glm::vec3(v.x, v.y, v.z);

			normals[i + offset] = glm::vec3(
			    aim->mNormals[i].x, aim->mNormals[i].y, aim->mNormals[i].z);
			if (has_uvs) {
				uvs[i + offset] = glm::vec2(aim->mTextureCoords[0][i].x,
				                            aim->mTextureCoords[0][i].y);
			}
		}

		for (int i = 0; i < aim->mNumFaces; ++i) {
			auto &face = aim->mFaces[i];
			assert(face.mNumIndices == 3);
			polygons.push_back(offset + face.mIndices[0]);
			polygons.push_back(offset + face.mIndices[1]);
			polygons.push_back(offset + face.mIndices[2]);
			impscene.meshData.materials.push_back(aim->mMaterialIndex);
		}
	}

	void parseMaterial(aiMaterial *aim, uint32_t idx)
	{
		auto &mat = impscene.materials[idx];

		float exponent{1};
		float strength{1};
		aiColor3D diff;
		aiColor3D spec;
		aim->Get(AI_MATKEY_COLOR_DIFFUSE, diff);
		aim->Get(AI_MATKEY_COLOR_SPECULAR, spec);
		aim->Get(AI_MATKEY_SHININESS, exponent);
		aim->Get(AI_MATKEY_SHININESS_STRENGTH, strength);

		aiString ainame;
		aim->Get(AI_MATKEY_NAME, ainame);
		std::string name(ainame.C_Str());
		tfm::printf("material name: %s, size: %i, aiString struct size: %i\n", name, ainame.length, sizeof(aiString));
		impscene.material_names[idx] = name;

		glm::vec3 col(diff[0], diff[1], diff[2]);
		glm::vec3 sp(spec[0], spec[1], spec[2]);
		mat.albedo = col;
		mat.specular = sp;
		if (exponent > 0)
			mat.roughness = 1.f / exponent;
		else
			mat.roughness = 1;
	}

	std::string filename_;
	ImportedScene impscene;
	const aiScene *scene{nullptr};
};

ImportedScene assimploader::load(std::string filename)
{
	AssimpImporter importer(filename);
	return importer.import();
}
