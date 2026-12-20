#pragma once

#include "Buffer.h"
#include "SystemBase/SystemLocator.h"

#include "ResourceManager/ResourceHandle.h"
#include "ResourceManager/Resources/MaterialResource.h"
#include "ResourceManager/Resources/MeshResource.h"
#include "Window/WindowManager.h"

struct GeometryDrawDesc
{
    GeometryDrawDesc() = default;
    GeometryDrawDesc(
        const ResourceHandle<MeshResource>& mesh, 
        const ResourceHandle<MaterialResource>& material,
        size_t subMeshIndex
        )
        : m_mesh(mesh)
        , m_material(material)
        , m_subMeshIndex(subMeshIndex)
    {}
    
    GeometryDrawDesc(
        const ResourceHandle<MeshResource>& mesh, 
        const ResourceHandle<MaterialResource>& material, 
        const glm::mat4& transform,
        size_t subMeshIndex
        ) 
        : m_mesh(mesh)
        , m_material(material)
        , m_transform(transform)
        , m_subMeshIndex(subMeshIndex)
    {}
    
    GeometryDrawDesc(const GeometryDrawDesc& other) = default;
    GeometryDrawDesc& operator=(const GeometryDrawDesc& other) = default;
    
    GeometryDrawDesc(GeometryDrawDesc&&) noexcept = default;
    GeometryDrawDesc& operator=(GeometryDrawDesc&&) noexcept = default;
    
    bool operator==(const GeometryDrawDesc& other) const
    {
        return m_mesh == other.m_mesh 
            && m_material == other.m_material 
            && m_subMeshIndex == other.m_subMeshIndex;
    }
    
    ResourceHandle<MeshResource> m_mesh;
    ResourceHandle<MaterialResource> m_material;
    glm::mat4 m_transform;
    size_t m_subMeshIndex = 0;
};

class Renderer : public ISystemBase
{
public:
    
    static Renderer& Get();
    
    Renderer() = default;
    
    void Initialize() override;
    void Update(float deltaTime) override;
    void Deinitialize() override;
    
    void Render();
    
private:
    static bool IsBoxVisible(const glm::mat4& PVM, const glm::vec3& center, const glm::vec3& extent);
    
    void OnFramebufferResize(uint32_t width, uint32_t height);
    
    void CollectMeshesForDrawing(const glm::mat4& projViewMat, const glm::vec3& cameraPos);
    void SortMeshesForDrawing();
    
    std::vector<GeometryDrawDesc> m_backDrawList;
    
    ResourceHandle<MaterialResource> m_defaultMaterial;
    FIE::WindowManager* m_windowManager = nullptr;
    FIE::DispatcherHandle m_framebufferResizeHandle;
    
    struct InstanceData
    {
        glm::mat3x4 m_modelMatrixT;
    };
    
    struct InstancedDataHandle
    {
        GeometryDrawDesc m_drawDesc;
        uint32_t m_count = 0;
        uint32_t m_offset = 0;
    };
    Buffer m_instancesDrawData;
    std::vector<InstancedDataHandle> m_instancedDrawList;
};
