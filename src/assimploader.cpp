#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include "debug_helper.h"

#include "assimploader.h"

class AssimpImporter
{
public:
	AssimpImporter(String filename,
	               bool   applyTransformations,
	               bool   renormalizeOrigins,
	               float scale = 1) :
	    filename_(filename),
	    applyTransformations_(applyTransformations),
	    renormalizeOrigins_(renormalizeOrigins),
	    scale_(scale)
	{
	}

	geometryloader::Scene import()
	{
		Assimp::Importer importer;

		auto flags = aiProcess_JoinIdenticalVertices |
		             aiProcess_GenSmoothNormals | aiProcess_CalcTangentSpace |
		             aiProcess_Triangulate | aiProcess_FixInfacingNormals;
        if(scale_ != 1.0) {
		    flags |= aiProcess_GlobalScale;
			importer.SetPropertyFloat("GLOBAL_SCALE_FACTOR", scale_);
		}

		scene = importer.ReadFile(filename_.begin(), flags);
		if (!scene) {
			fprintf(stderr, "could not open file %s\n", filename_.begin());
			exit(EXIT_FAILURE);
		}

		impscene.materials.resize(scene->mNumMaterials);
		impscene.textures.resize(scene->mNumMaterials);
		impscene.material_names.resize(scene->mNumMaterials);
		for (int i = 0; i < scene->mNumMaterials; ++i) {
			parseMaterial(scene->mMaterials[i], i);
		}

		traverseScene(scene->mRootNode);

		return impscene;
	}

private:
	glm::mat4 convert(const aiMatrix4x4& ait) const
	{
		return glm::mat4(ait.a1, ait.b1, ait.c1, ait.d1,
		                 ait.a2, ait.b2, ait.c2, ait.d2,
		                 ait.a3, ait.b3, ait.c3, ait.d3,
		                 ait.a4, ait.b4, ait.c4, ait.d4);
	}

	glm::mat4 worldTrans(const aiNode* n)
	{
		glm::mat4 ret(1);
		do {
			ret = convert(n->mTransformation) * ret;
		} while (n = n->mParent);
		return ret;
	}

	void traverseScene(const aiNode* n)
	{
		for (int i = 0; i < n->mNumMeshes; ++i) {
			auto*       mesh = scene->mMeshes[n->mMeshes[i]];
			String name;
			if (n->mNumMeshes > 1) {
				String strname;
				strname.format("%s_mesh%i", n->mName.C_Str(), i);
				name = strname.begin();
			}
			else {
				name = n->mName.C_Str();
			}
			parseMesh(mesh, worldTrans(n), name);
		}

		for (int i = 0; i < n->mNumChildren; ++i) {
			traverseScene(n->mChildren[i]);
		}
	}

	void parseMesh(aiMesh* aim, glm::mat4 trans, String name)
	{
		auto& uvs    = impscene.meshData.perVertex.uvs;
		auto& verts  = impscene.meshData.perVertex.positions;
		auto  offset = verts.size();

		int   coordsChannel = -1;
		for (int i = 0; i < AI_MAX_NUMBER_OF_TEXTURECOORDS; ++i) {
			if (aim->mTextureCoords[i]) {
				coordsChannel = i;
				uvs.resize(offset + aim->mNumVertices);
				break;
			}
		}
		if (!aim->mNormals || coordsChannel == -1 || !aim->mNumVertices ||
		    !aim->mNumFaces)
			return;

		auto& normals  = impscene.meshData.perVertex.normals;
		auto& tangents = impscene.meshData.perVertex.tangents;
		auto& polygons = impscene.meshData.perTriangle.indices;

		impscene.meshData.perMesh.firstIndex.add(polygons.size());
		impscene.meshData.perMesh.firstVertex.add(offset);
		impscene.meshData.perMesh.vertexCnt.add(aim->mNumVertices);
		impscene.meshData.perMesh.triangleCnt.add(aim->mNumFaces);
		impscene.meshData.perMesh.boundingBoxes.add(BBox());

		impscene.meshData.meshMap.insert(
		    name.begin(), impscene.meshData.perMesh.names.size());
		impscene.meshData.perMesh.names.add(name);

		verts.resize(offset + aim->mNumVertices);
		normals.resize(offset + aim->mNumVertices);
		tangents.resize(offset + aim->mNumVertices);

		if (applyTransformations_) {
			impscene.meshData.perMesh.transformations.add(glm::mat4(1));
		}
		else {
			impscene.meshData.perMesh.transformations.add(trans);
		}

		glm::vec3 origin(0);
		if (!applyTransformations_) {
			for (int i = 0; i < aim->mNumVertices; ++i) {
				auto v = glm::vec3(aim->mVertices[i].x,
				                   aim->mVertices[i].y,
				                   aim->mVertices[i].z);
				origin += v.xyz();
			}
		}
		origin /= float(aim->mNumVertices);

		for (int i = 0; i < aim->mNumVertices; ++i) {
			auto v = glm::vec4(aim->mVertices[i].x,
			                   aim->mVertices[i].y,
			                   aim->mVertices[i].z,
			                   1);
			if (applyTransformations_) {
				v = trans * v;
			} 
			else if (renormalizeOrigins_) {
				v -= glm::vec4(origin, 0);
			}
			verts[i + offset] = v.xyz();
			impscene.meshData.perMesh.boundingBoxes.last() |= Vec3f{v.x, v.y, v.z};

			normals[i + offset] = glm::vec3(
			    aim->mNormals[i].x, aim->mNormals[i].y, aim->mNormals[i].z);
			if (aim->HasTangentsAndBitangents())
				tangents[i + offset] = glm::vec3(aim->mTangents[i].x,
				                                 aim->mTangents[i].y,
				                                 aim->mTangents[i].z);
			if (coordsChannel >= 0) {
				uvs[i + offset] =
				    glm::vec2(aim->mTextureCoords[coordsChannel][i].x,
				              aim->mTextureCoords[coordsChannel][i].y);
			}
		}

		auto translation = impscene.meshData.perMesh.transformations.last()[3].xyz();
		translation += (trans * glm::vec4(origin, 1)).xyz();
		impscene.meshData.perMesh.transformations.last()[3] = glm::vec4(translation, 1);

		for (int i = 0; i < aim->mNumFaces; ++i) {
			auto& face = aim->mFaces[i];
			if (face.mNumIndices != 3) continue;
			polygons.add(offset + face.mIndices[0]);
			polygons.add(offset + face.mIndices[1]);
			polygons.add(offset + face.mIndices[2]);
			impscene.meshData.perTriangle.materials.add(aim->mMaterialIndex);
		}
	}

	String getTexture(aiMaterial* aim, aiTextureType t)
	{
		if (aim->GetTextureCount(t)) {
			aiString path;
			if (aim->GetTexture(t, 0, &path) == AI_SUCCESS) {
				String ret = path.C_Str();
				return ret;
			}
		}
		return "";
	}

	String cleanFilename(String filename)
	{
		size_t pos;
		while ((pos = StringView(filename).find("\\")) < filename.size()) {
			filename = filename.replace("\\", "/");
		}
		return filename;
	}

	PBRTextureFileNames parseTextures(aiMaterial *aim)
	{
		StringView path = StringView(filename_);
		size_t end = 0;
		size_t next = 0;
		while ((next = StringView(filename_.begin() + end, filename_.size() - end).find("/")) < filename_.size()) {
			end += next + 1;
		}
		path = StringView(filename_.begin(), end);
		PBRTextureFileNames  textures;
		auto        albedo    = getTexture(aim, aiTextureType_DIFFUSE);
		auto        emit      = getTexture(aim, aiTextureType_EMISSIVE);
		auto        specular  = getTexture(aim, aiTextureType_SPECULAR);
		auto        normal    = getTexture(aim, aiTextureType_NORMALS);
		auto        roughness = getTexture(aim, aiTextureType_SHININESS);
		if (!albedo.empty()) textures.albedo = cleanFilename((path + albedo).build());
		if (!emit.empty()) textures.emit = cleanFilename((path + emit).build());
		if (!specular.empty())
			textures.specular = cleanFilename((path + specular).build());
		if (!normal.empty()) textures.normal = cleanFilename((path + normal).build());
		if (!roughness.empty())
			textures.roughness = cleanFilename((path + roughness).build());
		return textures;
	}

	void parseMaterial(aiMaterial* aim, uint32_t idx)
	{
		auto& mat = impscene.materials[idx];

		float     exponent{1};
		float     strength{1};
		aiColor3D diff;
		aiColor3D spec;
		aiColor3D emit;
		aim->Get(AI_MATKEY_COLOR_DIFFUSE, diff);
		aim->Get(AI_MATKEY_COLOR_SPECULAR, spec);
		aim->Get(AI_MATKEY_SHININESS, exponent);
		aim->Get(AI_MATKEY_SHININESS_STRENGTH, strength);
		aim->Get(AI_MATKEY_COLOR_EMISSIVE, emit);

		aiString ainame;
		aim->Get(AI_MATKEY_NAME, ainame);
		String name(ainame.C_Str());
		// fmt::printf("material name: %s, size: %i, aiString struct size: %i\n",
		//             name,
		//             ainame.length,
		//             sizeof(aiString));
		impscene.material_names[idx] = name;

		glm::vec3 col(diff[0], diff[1], diff[2]);
		glm::vec3 sp(spec[0], spec[1], spec[2]);
		glm::vec3 e(emit[0], emit[1], emit[2]);
		mat.albedo.value   = col;
		mat.specular.value = sp;
		if (exponent > 0)
			mat.roughness.value = 1.f / exponent;
		else
			mat.roughness.value = 1;
		mat.emit.value         = e;
		impscene.textures[idx] = parseTextures(aim);
	}

	String                filename_;
	geometryloader::Scene impscene;
	const aiScene *       scene{nullptr};
	bool                  applyTransformations_;
	bool                  renormalizeOrigins_;
	float                 scale_;
};

namespace geometryloader
{
Scene load(String filename, bool applyTransformations, bool renormalizeOrigins, float scale)
{
	AssimpImporter importer(filename, applyTransformations, renormalizeOrigins, scale);
	return importer.import();
}
}
