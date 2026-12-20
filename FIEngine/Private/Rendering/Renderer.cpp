#include "Rendering/Renderer.h"

#include "AssetManager/AssetManager.h"
#include "Components/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/MeshComponent.h"
#include "Components/TransformComponent.h"
#include "easy/arbitrary_value.h"
#include "Scene/SceneManager.h"
#include "Window/WindowManager.h"
#include "easy/profiler.h"
#include "Rendering/Validation.h"

Renderer& Renderer::Get()
{
    auto* system = SystemLocator::Get().GetSystem<Renderer>();
    assert(system && "Renderer is not registered");
    return *static_cast<Renderer*>(system);
}

void Renderer::Initialize()
{
    EASY_FUNCTION()

    auto* system = SystemLocator::Get().GetSystem<FIE::WindowManager>();
    if (!system)
    {
        LOG_ERROR("Renderer: Failed to get WindowManager");
        return;
    }
    
    m_windowManager = static_cast<FIE::WindowManager*>(system);
    const auto& window = m_windowManager->GetWindow();
    m_framebufferResizeHandle = window->m_windowCallbacks.m_onFramebufferResized.BindMemberFunction(
        this, &Renderer::OnFramebufferResize);

	
    CHECK_OGL_ERR(gladLoadGL())
    
    CHECK_OGL_ERR(glEnable(GL_MULTISAMPLE))
    
    CHECK_OGL_ERR(glViewport(
        0, 0,
        (GLsizei)window->getFramebufferWidth(),
        (GLsizei)window->getFramebufferHeight()
        ))
    
    constexpr const char* DEFAULT_MATERIAL_PATH = "Materials/DefaultGrid.asset";
    if (!AssetManager::Get().Load<MaterialResource>(DEFAULT_MATERIAL_PATH, m_defaultMaterial))
    {
        LOG_ERROR("Renderer: Failed to load {} material", DEFAULT_MATERIAL_PATH);
    }
}

void Renderer::Update(float deltaTime)
{
    EASY_FUNCTION()

    Render();
}

void Renderer::Deinitialize()
{
    EASY_FUNCTION()

    if (m_windowManager && m_windowManager->GetWindow())
    {
        m_windowManager->GetWindow()->m_windowCallbacks.m_onFramebufferResized.Unbind(m_framebufferResizeHandle);
    }
    m_framebufferResizeHandle.Reset();
    m_windowManager = nullptr;

    m_defaultMaterial.Reset();
    m_backDrawList.clear();
    m_instancesDrawData.Clear();
}

void Renderer::Render()
{
    if (!m_windowManager || !m_windowManager->GetWindow())
    {
        LOG_ERROR("Renderer: No window to render into");
        return;
    }
    const auto& window = m_windowManager->GetWindow();
    if (window->isMinimized())
    {
        return; // 0x0 framebuffer, nothing to draw
    }

    float aspectRatio = window->GetAspectRatio();
    
    glClearColor(0.3f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    
    // Camera
    auto cameraView = SceneManager::Get().View<CameraComponent, TransformComponent>();
    auto cameraEntity = cameraView.begin();                                                    
    if (cameraEntity == cameraView.end())                                                      
    {                                                                          
        return; // no camera in the scene, nothing to render                   
    }   
    const auto& [camera, cameraTransform] = cameraView.get<CameraComponent, TransformComponent>(*cameraEntity);
    glm::mat4 projMat = camera.GetProjectionMatrix(aspectRatio);
    glm::mat4 viewMat = camera.GetViewMatrix(cameraTransform.GetLocalTransform());
    glm::mat4 projViewMat = projMat * viewMat * toLeftHandTransformMat;
    
    m_backDrawList.clear();
    const glm::vec3 cameraGlobalPos = xyz(cameraTransform.GetGlobalTransform()[3]);
    CollectMeshesForDrawing(projViewMat, cameraGlobalPos);

    SortMeshesForDrawing();
    

    // Light
    glm::vec3 lightPos = glm::vec3(0.0f, 0.0f, 0.0f);
    glm::vec3 lightColor = glm::vec3(0.0f, 0.0f, 0.0f);
    auto lightView = SceneManager::Get().View<PointLightComponent, TransformComponent>();
    auto lightEntity = lightView.begin();                                                    
    if (lightEntity != lightView.end())                                                      
    {                                                                          
        const auto& [light, lightTransform] = lightView.get<PointLightComponent, TransformComponent>(*lightEntity);
        lightPos = lightTransform.GetLocalTransform().m_position;
        lightColor = light.m_lightColor;
    }
    
    EASY_BLOCK("Renderer::Render Drawing")
    
    ResourceHandle<MaterialResource> currMaterial;
    for (const auto& instanceDataHandle : m_instancedDrawList)
    {
        const auto& mesh = instanceDataHandle.m_drawDesc.m_mesh;
        const auto& material = instanceDataHandle.m_drawDesc.m_material;

        if (!material.IsValid())
        {
            continue;
        }
        if (currMaterial != material)
        {
            if (currMaterial.IsValid())
            {
                currMaterial->Deactivate();
            }
            currMaterial = material;
            currMaterial->Activate();
            
            const auto& shaderProgram = material->GetShaderProgram();
            shaderProgram->SetUniformMat4("projViewMat", projViewMat);
            shaderProgram->SetUniformFloat3("lightPos", lightPos);
            shaderProgram->SetUniformFloat3("lightColor", lightColor);
            shaderProgram->SetUniformFloat3("viewPos", cameraTransform.GetLocalTransform().m_position);

            m_instancesDrawData.Activate(shaderProgram, "instanceData", 0);
        }

        currMaterial->GetShaderProgram()->SetUniformInt("instanceOffset", instanceDataHandle.m_offset);

        mesh->DrawSubMeshInstanced(instanceDataHandle.m_drawDesc.m_subMeshIndex, instanceDataHandle.m_count);
    }
    if (currMaterial.IsValid())
    {
        currMaterial->Deactivate();
    }
    
    EASY_END_BLOCK
}

void Renderer::OnFramebufferResize(uint32_t width, uint32_t height)
{
    CHECK_OGL_ERR(glViewport(0, 0, (GLsizei)width, (GLsizei)height))
}

bool Renderer::IsBoxVisible(const glm::mat4& PVM, const glm::vec3& center, const glm::vec3& extent)
{
    // Here I test if all corners lying behind clip-space planes. In that case I'm 100% sure that I can't see an object
    // But this approach can cause !!! FALSE POSITIVE !!! results when object is near the frustrum edge or corner, 
    // especially very large objects
    
    const glm::vec4 c  = PVM * glm::vec4(center, 1.0f);                                                        
    const glm::vec4 ax = PVM[0] * extent.x;                                                                    
    const glm::vec4 ay = PVM[1] * extent.y;                                                                    
    const glm::vec4 az = PVM[2] * extent.z;
    
    static constexpr glm::vec4 planes[6] = {          
        {  1,  0,  0, 1 },  // left   : w + x >= 0    
        { -1,  0,  0, 1 },  // right  : w - x >= 0    
        {  0,  1,  0, 1 },  // bottom : w + y >= 0    
        {  0, -1,  0, 1 },  // top    : w - y >= 0    
        {  0,  0,  1, 1 },  // near   : w + z >= 0    (OpenGL -1..1 depth)                                  
        {  0,  0, -1, 1 },  // far    : w - z >= 0    
    };  
    
    for (const glm::vec4& plane : planes)
    {
        const float d = glm::dot(plane, c);
        const float r   = glm::abs(glm::dot(plane, ax))
                        + glm::abs(glm::dot(plane, ay))
                        + glm::abs(glm::dot(plane, az));
        
        if (d + r < 0.0f)
        {
            return false; // whole box outside this plane
        }
    }
    
    return true;
}

void Renderer::CollectMeshesForDrawing(const glm::mat4& projViewMat, const glm::vec3& cameraGlobalPos)
{    
    EASY_FUNCTION()
    
    SceneManager::Get().View<TransformComponent, MeshComponent>().each(
        [&](entt::entity entity, const TransformComponent& transform, const MeshComponent& meshComponent)
        {
            ResourceHandle<MeshResource> mesh = meshComponent.m_meshHandle;
            if (!mesh.IsValid())
            {
                return;
            }
            
            // Find right LOD index
            const glm::vec3 meshGlobalPos = xyz(transform.GetGlobalTransform()[3]);
            const float cameraMeshDist = glm::distance(cameraGlobalPos, meshGlobalPos);
            
            size_t index = mesh->GetLODsCount();
            for (size_t i = 0; i < mesh->GetLODsCount(); i++)
            {
                if (cameraMeshDist < mesh->GetLODDesc(i).m_distance)
                {
                    index = i;
                    break;
                }
            }
            if (mesh->GetLODsCount() == index)
            {
                return;
            }
            
            auto LOD = mesh->GetLODDesc(index);
            glm::mat4 PVM = projViewMat * transform.GetGlobalTransform();
            
            for (size_t i = 0; i < LOD.m_subMeshCount; i++)
            {
                size_t subMeshIndex = i + LOD.m_subMeshOffset;
                const auto& subMesh = mesh->GetSubMesh(subMeshIndex);
                if (!IsBoxVisible(PVM, subMesh.m_boundaryCenter, subMesh.m_boundaryExtent))
                {
                    continue;
                }
                
                const ResourceHandle<MaterialResource>* material = &m_defaultMaterial;
                if (subMesh.m_material.IsValid())
                {
                    material = &subMesh.m_material;
                }
                // I'll remove the ability to define materials inside mesh component for now 
                // if (i < meshComponent.m_materialHandles.size() && meshComponent.m_materialHandles[i].IsValid())
                // {
                //     material = &meshComponent.m_materialHandles[i];
                // }
                
                m_backDrawList.push_back(GeometryDrawDesc {
                    mesh,
                    *material,
                    transform.GetGlobalTransform(),
                    subMeshIndex
                });
            }            
        });
}

void Renderer::SortMeshesForDrawing()
{
    EASY_FUNCTION()

    m_instancedDrawList.clear();
    if (m_backDrawList.empty())
    {
        return;
    }
    
    EASY_VALUE("Num meshes", m_backDrawList.size());
    
    EASY_BLOCK("Geometry sorting")
    std::ranges::sort(m_backDrawList, [](const GeometryDrawDesc& A, const GeometryDrawDesc& B)
    {
        if (A.m_material < B.m_material)
        {
            return true;
        }
        if (A.m_material == B.m_material)
        {
            if (A.m_mesh < B.m_mesh)
            {
                return true;
            }
            if (A.m_mesh == B.m_mesh)
            {
                return A.m_subMeshIndex < B.m_subMeshIndex;
            }
        }
        return false;
    });
    EASY_END_BLOCK
    
    EASY_BLOCK("Instance data preparation")
    
    std::vector<InstanceData> instanceDataArray;
    instanceDataArray.reserve(m_backDrawList.size());

    auto it = m_backDrawList.begin();
    while (it != m_backDrawList.end())
    {
        InstancedDataHandle desc;
        desc.m_drawDesc = *it;
        desc.m_offset = it - m_backDrawList.begin();
        desc.m_count = 0;
        
        while (it != m_backDrawList.end() && *it == desc.m_drawDesc)
        {
            desc.m_count++;
            
            InstanceData data;
            data.m_modelMatrixT = glm::transpose(it->m_transform);
            
            instanceDataArray.push_back(data);
            ++it;
        }
        
        m_instancedDrawList.push_back(desc);
    }
    m_instancesDrawData.Update(instanceDataArray.data(), instanceDataArray.size() * sizeof(InstanceData));
    
    EASY_END_BLOCK
}
