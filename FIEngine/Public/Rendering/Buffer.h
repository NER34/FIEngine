#pragma once
#include <cstdint>

#include <glad/glad.h>

#include "ResourceManager/Resources/ShaderProgramResource.h"

class Buffer
{
public:
    
    Buffer() = default;
    ~Buffer();
    
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    
    Buffer(Buffer&&) noexcept;
    Buffer& operator=(Buffer&&) noexcept;
    
    void Update(const void* data, uint32_t size);
    void Clear();
    
    void Activate(ResourceHandle<ShaderProgramResource> shaderProgramRes, const char* storageBlockName, uint32_t bindingIndex);
    
private:
    
    void Allocate(uint32_t capacity);
    
    uint32_t m_capacity = 0;
    uint32_t m_underusedFrames = 0;
    GLuint m_bufferHandle = 0;

    static constexpr uint32_t s_initialCapacity = 1024u;
    static constexpr uint32_t s_shrinkDelayFrames = 120u;
    
};

