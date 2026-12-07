#include "Rendering/Buffer.h"

#include <algorithm>
#include <cstring>

#include "easy/profiler.h"
#include "Rendering/Validation.h"
#include "ResourceManager/Resources/ShaderProgramResource.h"


Buffer::~Buffer()
{
    Clear();
}

Buffer::Buffer(Buffer&& other) noexcept
{
    m_bufferHandle = other.m_bufferHandle;
    m_capacity = other.m_capacity;
    m_underusedFrames = other.m_underusedFrames;
    
    other.m_bufferHandle = 0;
    other.m_capacity = 0;
    other.m_underusedFrames = 0;
}

Buffer& Buffer::operator=(Buffer&& other) noexcept
{
    if (&other != this)
    {
        Clear();
        m_bufferHandle = other.m_bufferHandle;
        m_capacity = other.m_capacity;
        m_underusedFrames = other.m_underusedFrames;
    
        other.m_bufferHandle = 0;
        other.m_capacity = 0;
        other.m_underusedFrames = 0;
    }
    return *this;
}

void Buffer::Update(const void* data, uint32_t size)
{
    EASY_FUNCTION()
    
    if (m_bufferHandle == 0)
    {
        CHECK_OGL_ERR(glGenBuffers(1, &m_bufferHandle))
        Allocate(s_initialCapacity);
    }
    
    if (size > m_capacity)
    {
        uint32_t newCapacity = std::max(m_capacity << 1, s_initialCapacity);
        while (newCapacity < size)
        {
            newCapacity <<= 1;
        }
        Allocate(newCapacity);
        m_underusedFrames = 0;
    }
    else if (size < (m_capacity >> 2) && m_capacity > s_initialCapacity)
    {
        if (++m_underusedFrames >= s_shrinkDelayFrames)
        {
            Allocate(std::max(m_capacity >> 1, s_initialCapacity));
            m_underusedFrames = 0;
        }
    }
    else
    {
        m_underusedFrames = 0;
    }

    if (size == 0)
    {
        return;
    }

    CHECK_OGL_ERR(glBindBuffer(GL_COPY_WRITE_BUFFER, m_bufferHandle))
    CHECK_OGL_ERR(glBufferData(GL_COPY_WRITE_BUFFER, m_capacity, nullptr, GL_STREAM_DRAW))
    GLvoid* p = nullptr;
    CHECK_OGL_ERR(p = glMapBuffer(GL_COPY_WRITE_BUFFER, GL_WRITE_ONLY))
    if (!p)
    {
        LOG_ERROR("Failed to map buffer");
        return;
    }
    memcpy(p, data, size);
    CHECK_OGL_ERR(glUnmapBuffer(GL_COPY_WRITE_BUFFER))
}

void Buffer::Clear()
{
    if (m_bufferHandle != 0)
    {
        CHECK_OGL_ERR(glDeleteBuffers(1, &m_bufferHandle))
        m_bufferHandle = 0;
        m_capacity = 0;
        m_underusedFrames = 0;
    }
}

void Buffer::Activate(ResourceHandle<ShaderProgramResource> shaderProgramRes, const char* storageBlockName, uint32_t bindingIndex)
{
    GLuint shaderProgram = shaderProgramRes->GetShaderProgramID();
    GLuint blockIndex = GL_INVALID_INDEX;
    CHECK_OGL_ERR(blockIndex = glGetProgramResourceIndex(shaderProgram, GL_SHADER_STORAGE_BLOCK, storageBlockName))
    if (blockIndex == GL_INVALID_INDEX)
    {
        LOG_ERROR("Failed to find shader program resource: {}", storageBlockName);
        return;
    }
    CHECK_OGL_ERR(glShaderStorageBlockBinding(shaderProgram, blockIndex, bindingIndex))
    CHECK_OGL_ERR(glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bindingIndex, m_bufferHandle))
    
}

void Buffer::Allocate(uint32_t capacity)
{
    m_capacity = capacity;
    CHECK_OGL_ERR(glBindBuffer(GL_COPY_WRITE_BUFFER, m_bufferHandle))
    CHECK_OGL_ERR(glBufferData(GL_COPY_WRITE_BUFFER, m_capacity, nullptr, GL_STREAM_DRAW))
    CHECK_OGL_ERR(glBindBuffer(GL_COPY_WRITE_BUFFER, 0))
}
