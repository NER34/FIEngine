#include "ResourceManager/Resources/MeshResource.h"

#include <cassert>

#include "assimp/Importer.hpp"
#include "assimp/postprocess.h"
#include "assimp/scene.h"
#include "easy/profiler.h"

#include "Rendering/Validation.h"
#include "ResourceManager/Resources/MaterialResource.h"
#include "Utilities/Logger.h"
#include "Utilities/ParsingHelpers.h"

MeshResource::~MeshResource()
{
    MeshResource::Free();
}

DEFINE_ASSET_DESERIALIZE_FUNC(Deserialize, MeshResource)
{
    resource.Free();
    
    if (!HasArrayField(data, "lods"))
    {
        LOG_ERROR("Invalid mesh asset file: array of LODs is missing");
        return false;
    }
    
    if (!HasArrayField(data, "materials"))
    {
        LOG_ERROR("Invalid mesh asset file: array of materials is missing");
        return false;
    }
    
    // TODO: Save material refs in mesh resource to be able to override them in mesh component
    std::vector<ResourceHandle<MaterialResource>> materialRefs;
    materialRefs.resize(data["materials"].size());
    size_t index = 0;
    for (const auto& path : data["materials"])
    {
        if (!AssetManager::Get().Load(path, materialRefs[index]))
        {
            LOG_ERROR("Invalid mesh asset file: Failed to load material {}: {}", index, path);
        }
        index++;
    }
    
    for (const auto& lod : data["lods"])
    {
        if (!HasStringField(lod, "path"))
        {
            LOG_ERROR("Invalid mesh asset file: LOD path is missing");
            return false;
        }
        
        LODDesc lodDesc;
        lodDesc.m_subMeshOffset = static_cast<uint32_t>(resource.m_subMeshes.size());
        
        if (!DeserializeFloat(lod, "distance", lodDesc.m_distance))
        {
            LOG_ERROR("Invalid mesh asset file: Failed to deserialize LOD distance");
        }
        
        Assimp::Importer importer;
        std::string fullPath = (GetResourcesPath() / lod["path"].get<std::string>()).string();
        auto* scene = importer.ReadFile(
            fullPath.c_str(),
            aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_FlipUVs | aiProcess_JoinIdenticalVertices
        );
    
        if (!scene)
        {
            LOG_ERROR("Failed to load mesh: {} ({})", fullPath, importer.GetErrorString());
            return false;
        }
    
        if (!HasArrayField(lod, "materials"))
        {
            LOG_ERROR("Invalid mesh asset file: array of materials for lod {} is missing", resource.GetLODsCount());
            return false;
        }

        const auto& materialIndices = lod["materials"];
        for (uint32_t i = 0; i < scene->mNumMeshes; i++)
        {
            aiMesh* aimesh = scene->mMeshes[i];
        
            if (aimesh->mNumVertices == 0)
            {
                LOG_WARN("Mesh loading warning: {}. Empty submesh found. Skipped", fullPath);
                continue;
            }
        
            MeshDesc meshDesc;
            
            // Load material per LOD sub-mesh
            if (i < materialIndices.size())
            {
                if (materialIndices[i].is_number_unsigned())
                {
                    size_t materialIndex = materialIndices[i];
                    if (materialIndex < materialRefs.size())
                    {
                        meshDesc.m_material = materialRefs[materialIndex];
                    }
                    else
                    {
                        LOG_WARN("Mesh loading warning: {}. Invalid material index {} for sub-mesh {}", fullPath, materialIndex, i);
                    }
                }
                else
                {
                    LOG_WARN("Mesh loading warning: {}. Invalid material index for sub-mesh {}. Index must be unsigned int", fullPath, i);
                }
            }
            
            meshDesc.m_numVerts = aimesh->mNumVertices;
            meshDesc.m_vertices.reserve(aimesh->mNumVertices);
            meshDesc.m_normals.reserve(aimesh->mNumVertices);
            meshDesc.m_uvCoords.reserve(aimesh->mNumVertices);

            bool hasUV = aimesh->HasTextureCoords(0);
            aiVector3D zeroUV(0.0f, 0.0f, 0.0f);
        
            glm::vec3 boxMin = { INFINITY, INFINITY, INFINITY };
            glm::vec3 boxMax = { -INFINITY, -INFINITY, -INFINITY };

            for (uint32_t j = 0; j < aimesh->mNumVertices; j++)
            {
                auto& vertex = aimesh->mVertices[j];
                meshDesc.m_vertices.push_back(vertex.x);
                meshDesc.m_vertices.push_back(vertex.y);
                meshDesc.m_vertices.push_back(vertex.z);
            
                boxMin.x = std::min(boxMin.x, vertex.x);
                boxMin.y = std::min(boxMin.y, vertex.y);
                boxMin.z = std::min(boxMin.z, vertex.z);
            
                boxMax.x = std::max(boxMax.x, vertex.x);
                boxMax.y = std::max(boxMax.y, vertex.y);
                boxMax.z = std::max(boxMax.z, vertex.z);

                auto& normal = aimesh->mNormals[j];
                meshDesc.m_normals.push_back(normal.x);
                meshDesc.m_normals.push_back(normal.y);
                meshDesc.m_normals.push_back(normal.z);

                auto& uvCoord = hasUV ? aimesh->mTextureCoords[0][j] : zeroUV;
                meshDesc.m_uvCoords.push_back(uvCoord.x);
                meshDesc.m_uvCoords.push_back(uvCoord.y);
            }
        
            meshDesc.m_boundaryExtent = (boxMax - boxMin) * glm::vec3(0.5);
            meshDesc.m_boundaryCenter = boxMin + meshDesc.m_boundaryExtent;

            for (uint32_t j = 0; j < aimesh->mNumFaces; j++)
            {
                auto& face = aimesh->mFaces[j];
                assert(face.mNumIndices == 3);
                meshDesc.m_indices.push_back(face.mIndices[0]);
                meshDesc.m_indices.push_back(face.mIndices[1]);
                meshDesc.m_indices.push_back(face.mIndices[2]);
            }
            resource.AddSubMesh(meshDesc);
        }
        
        lodDesc.m_subMeshCount = static_cast<uint32_t>(resource.m_subMeshes.size()) - lodDesc.m_subMeshOffset;
        resource.AddLODDesc(lodDesc);
    }
    return true;
}

void MeshResource::Free()
{
    for (auto& subMesh : m_subMeshes)
    {
        DestroySubMesh(subMesh);
    }
    m_subMeshes.clear();
    m_LODs.clear();
}

void MeshResource::AddSubMesh(const MeshDesc& desc)
{
    m_subMeshes.push_back(CreateSubMesh(desc));
}

void MeshResource::AddLODDesc(const LODDesc& desc)
{
    m_LODs.push_back(desc);
}

const MeshResource::SubMesh& MeshResource::GetSubMesh(size_t index) const
{
    assert(index < m_subMeshes.size());
    return m_subMeshes[index];
}

const MeshResource::LODDesc& MeshResource::GetLODDesc(size_t index) const
{
    assert(index < m_LODs.size());
    return m_LODs[index];
}

size_t MeshResource::GetSubMeshCount() const
{
    return m_subMeshes.size();
}

size_t MeshResource::GetLODsCount() const
{
    return m_LODs.size();
}

void MeshResource::DrawSubMesh(size_t index) const
{
    EASY_FUNCTION()
    
    assert(index < m_subMeshes.size());
    const auto& subMesh = m_subMeshes[index];
    
    CHECK_OGL_ERR(glBindVertexArray(subMesh.m_VAO))
    
    CHECK_OGL_ERR(glDrawElements(
        GL_TRIANGLES, 
        static_cast<GLsizei>(subMesh.m_numIndices), 
        GL_UNSIGNED_INT, 
        0
        ))
    CHECK_OGL_ERR(glBindVertexArray(0))
}

void MeshResource::DrawSubMeshInstanced(size_t index, size_t count) const
{
    EASY_FUNCTION()
    
    assert(index < m_subMeshes.size());
    const auto& subMesh = m_subMeshes[index];
    
    CHECK_OGL_ERR(glBindVertexArray(subMesh.m_VAO))
    
    CHECK_OGL_ERR(glDrawElementsInstanced(
        GL_TRIANGLES, 
        static_cast<GLsizei>(subMesh.m_numIndices), 
        GL_UNSIGNED_INT, 
        0, count
        ))
    
    CHECK_OGL_ERR(glBindVertexArray(0))
}

void MeshResource::Draw() const
{
    for (size_t i = 0; i < m_subMeshes.size(); i++)
    {
        DrawSubMesh(i);
    }
}

MeshResource::SubMesh MeshResource::CreateSubMesh(const MeshDesc& desc)
{
    SubMesh subMesh;
    
    subMesh.m_material = desc.m_material;
    subMesh.m_boundaryCenter = desc.m_boundaryCenter;
    subMesh.m_boundaryExtent = desc.m_boundaryExtent;
    
    CHECK_OGL_ERR(glGenVertexArrays(1, &subMesh.m_VAO))
    CHECK_OGL_ERR(glGenBuffers(1, &subMesh.m_VBO_Pos))
    CHECK_OGL_ERR(glGenBuffers(1, &subMesh.m_VBO_Norm))
    CHECK_OGL_ERR(glGenBuffers(1, &subMesh.m_VBO_UV))
    CHECK_OGL_ERR(glGenBuffers(1, &subMesh.m_EBO))

    CHECK_OGL_ERR(glBindVertexArray(subMesh.m_VAO))
    
    auto setupVBO = [numVerts = desc.m_numVerts](GLenum location, GLsizei numFloats, GLuint vbo, const void* data)
    {
        GLsizei bufSize = numVerts * numFloats * sizeof(GLfloat);
        CHECK_OGL_ERR(glBindBuffer(GL_ARRAY_BUFFER, vbo))
        CHECK_OGL_ERR(glBufferData(GL_ARRAY_BUFFER, bufSize, data, GL_STATIC_DRAW))
        CHECK_OGL_ERR(glEnableVertexAttribArray(location))
        CHECK_OGL_ERR(glVertexAttribPointer(location, numFloats, GL_FLOAT, GL_FALSE, numFloats * sizeof(float), (void*)0))	
    };
    
    setupVBO(POSITION_LOCATION, 3, subMesh.m_VBO_Pos, desc.m_vertices.data());
    setupVBO(NORMAL_LOCATION, 3, subMesh.m_VBO_Norm, desc.m_normals.data());
    setupVBO(TEX_UV_LOCATION, 2, subMesh.m_VBO_UV, desc.m_uvCoords.data());
    
    CHECK_OGL_ERR(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, subMesh.m_EBO))
    GLsizei bufSize = desc.m_indices.size() * sizeof(GLuint);
    CHECK_OGL_ERR(glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufSize, desc.m_indices.data(), GL_STATIC_DRAW))
    subMesh.m_numIndices = desc.m_indices.size();
    
    CHECK_OGL_ERR(glBindVertexArray(0))
    CHECK_OGL_ERR(glBindBuffer(GL_ARRAY_BUFFER, 0))
    CHECK_OGL_ERR(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0))
    
    return subMesh;
}

void MeshResource::DestroySubMesh(SubMesh& subMesh)
{
    CHECK_OGL_ERR(glDeleteVertexArrays(1, &subMesh.m_VAO))
    CHECK_OGL_ERR(glDeleteBuffers(1, &subMesh.m_VBO_Pos))
    CHECK_OGL_ERR(glDeleteBuffers(1, &subMesh.m_VBO_UV))
    CHECK_OGL_ERR(glDeleteBuffers(1, &subMesh.m_VBO_Norm))
    CHECK_OGL_ERR(glDeleteBuffers(1, &subMesh.m_EBO))
    
    subMesh = SubMesh();
}

REGISTER_ASSET_FACTORY(MeshResource, MeshResource::Deserialize)
