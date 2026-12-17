#include "Components/PointLightComponent.h"

#include "Utilities/ParsingHelpers.h"

DEFINE_COMPONENT_DESERIALIZE_FUNC(Deserialize, PointLightComponent)
{
    auto& component = handle.m_registry.get<PointLightComponent>(handle.m_entity);
    
    ::DeserializeVector3(data, "lightColor", component.m_lightColor);
}

DEFINE_COMPONENT_COPY_FUNC(Copy, PointLightComponent)
{
    auto& to = handle_to.m_registry.get<PointLightComponent>(handle_to.m_entity);
    const auto& from = handle_from.m_registry.get<PointLightComponent>(handle_from.m_entity);
    
    to.m_lightColor = from.m_lightColor;
}

REGISTER_COMPONENT_FACTORY(PointLightComponent, PointLightComponent::Deserialize, PointLightComponent::Copy)
