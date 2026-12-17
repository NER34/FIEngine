#pragma once

#include <string>

#include "glad/glad.h"
#include "json.h"
#include "AssetManager/AssetFactory.h"
#include "MaterialParameters/MaterialParamContainer.h"
#include "ResourceManager/ResourceBase.h"
#include "ResourceManager/ResourceHandle.h"
#include "ResourceManager/Resources/ShaderProgramResource.h"

class MaterialResource : public ResourceBase
{
public:

    MaterialResource() = default;
    ~MaterialResource() override;

    MaterialResource(const MaterialResource& other) = delete;
    MaterialResource& operator=(const MaterialResource& other) = delete;

    void Free() override;

    void Activate() const;
    void Deactivate() const;

    bool IsValid() const;

    void SetShaderProgram(const ResourceHandle<ShaderProgramResource>& shaderProgram);
    const ResourceHandle<ShaderProgramResource>& GetShaderProgram() const;
    GLuint GetShaderProgramID() const;
    
    template <typename TParam, typename... TArgs>
    TParam* PushParameter(const std::string& name, TArgs&&... args)
    {
        return m_parameters.PushParameter<TParam>(name, std::forward<TArgs>(args)...);
    }

    template <typename TParam>
    TParam* GetParameter(const std::string& name)
    {
        return m_parameters.GetParameter<TParam>(name);
    }

    template <typename TParam>
    const TParam* GetParameter(const std::string& name) const
    {
        return m_parameters.GetParameter<TParam>(name);
    }

    DECLARE_ASSET_DESERIALIZE_FUNC(Deserialize, MaterialResource);

private:

    bool AddParameter(const nlohmann::json& json);
    
    bool m_bCullFace = true;
    bool m_bDepthTest = true;
    bool m_bEnableBlend = false;

    ResourceHandle<ShaderProgramResource> m_shaderProgram;
    MaterialParamContainer m_parameters;

};
