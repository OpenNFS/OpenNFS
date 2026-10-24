#include "GLTrackModel.h"

#include <utility>
#include <cmath>

#include "../../Util/Utils.h"

GLTrackModel::GLTrackModel(GLTrackModel &&other) noexcept
    : GLModel(), TrackGeometry(std::move(other)), m_vertexBuffer(other.m_vertexBuffer), m_uvBuffer(other.m_uvBuffer),
      m_textureIndexBuffer(other.m_textureIndexBuffer), m_shadingDataBuffer(other.m_shadingDataBuffer),
      m_normalBuffer(other.m_normalBuffer), m_debugBuffer(other.m_debugBuffer), m_textureSeconds(other.m_textureSeconds) {
    // Transfer ownership of GL resources from base class
    VertexArrayID = other.VertexArrayID;
    buffersGenerated = other.buffersGenerated;
    enabled = other.enabled;
    ModelMatrix = other.ModelMatrix;
    RotationMatrix = other.RotationMatrix;
    TranslationMatrix = other.TranslationMatrix;
    // Invalidate source
    other.VertexArrayID = 0;
    other.m_vertexBuffer = 0;
    other.m_uvBuffer = 0;
    other.m_textureIndexBuffer = 0;
    other.m_shadingDataBuffer = 0;
    other.m_normalBuffer = 0;
    other.m_debugBuffer = 0;
    other.buffersGenerated = false;
}

GLTrackModel &GLTrackModel::operator=(GLTrackModel &&other) noexcept {
    if (this != &other) {
        // Clean up existing resources
        if (buffersGenerated) {
            glDeleteBuffers(1, &m_vertexBuffer);
            glDeleteBuffers(1, &m_uvBuffer);
            glDeleteBuffers(1, &m_textureIndexBuffer);
            glDeleteBuffers(1, &m_shadingDataBuffer);
            glDeleteBuffers(1, &m_normalBuffer);
            glDeleteBuffers(1, &m_debugBuffer);
            glDeleteVertexArrays(1, &VertexArrayID);
        }
        // Move base class
        TrackGeometry::operator=(std::move(other));
        // Transfer ownership
        m_vertexBuffer = other.m_vertexBuffer;
        m_uvBuffer = other.m_uvBuffer;
        m_textureIndexBuffer = other.m_textureIndexBuffer;
        m_shadingDataBuffer = other.m_shadingDataBuffer;
        m_normalBuffer = other.m_normalBuffer;
        m_debugBuffer = other.m_debugBuffer;
        m_textureSeconds = other.m_textureSeconds;
        VertexArrayID = other.VertexArrayID;
        buffersGenerated = other.buffersGenerated;
        enabled = other.enabled;
        ModelMatrix = other.ModelMatrix;
        RotationMatrix = other.RotationMatrix;
        TranslationMatrix = other.TranslationMatrix;
        // Invalidate source
        other.VertexArrayID = 0;
        other.m_vertexBuffer = 0;
        other.m_uvBuffer = 0;
        other.m_textureIndexBuffer = 0;
        other.m_shadingDataBuffer = 0;
        other.m_normalBuffer = 0;
        other.m_debugBuffer = 0;
        other.buffersGenerated = false;
    }
    return *this;
}

GLTrackModel::~GLTrackModel() {
    if (buffersGenerated) {
        glDeleteBuffers(1, &m_vertexBuffer);
        glDeleteBuffers(1, &m_uvBuffer);
        glDeleteBuffers(1, &m_textureIndexBuffer);
        glDeleteBuffers(1, &m_shadingDataBuffer);
        glDeleteBuffers(1, &m_normalBuffer);
        glDeleteBuffers(1, &m_debugBuffer);
    }
}

void GLTrackModel::UpdateMatrices() {
    if (!buffersGenerated) {
        buffersGenerated = true;
        CHECK_F(GenBuffers(), "Unable to generate GL Buffers for %s Model", name.c_str());
    }
    RotationMatrix = glm::toMat4(orientation);
    TranslationMatrix = glm::translate(glm::mat4(1.0), position);
    ModelMatrix = TranslationMatrix * RotationMatrix;
}

void GLTrackModel::Render() {
    if (enabled) {
        glBindVertexArray(VertexArrayID);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m_vertices.size());
        glBindVertexArray(0);
    }
}

void GLTrackModel::AdvanceTextures(float seconds) {
    if (textureAnimations.empty() || !buffersGenerated || seconds <= 0) return;
    double const previous = m_textureSeconds;
    m_textureSeconds += seconds;
    bool changed = false;
    for (auto const &animation : textureAnimations)
        if (!animation.frames.empty() && animation.frameSeconds > 0)
            changed |= size_t(std::floor(previous / animation.frameSeconds)) % animation.frames.size() !=
                       size_t(std::floor(m_textureSeconds / animation.frameSeconds)) % animation.frames.size();
    if (!changed) return;
    auto indices = m_textureIndices;
    auto uvs = m_uvs;
    for (auto const &animation : textureAnimations) {
        if (animation.frames.empty() || animation.frameSeconds <= 0) continue;
        auto frameAt = [&](double time) {
            return size_t(std::floor(time / animation.frameSeconds)) % animation.frames.size();
        };
        auto const &frame = animation.frames[frameAt(m_textureSeconds)];
        CHECK_F(animation.firstVertex + frame.uvs.size() <= uvs.size(), "Invalid animated texture vertex range");
        for (size_t i = 0; i < frame.uvs.size(); ++i) {
            indices[animation.firstVertex+i] = frame.texture;
            uvs[animation.firstVertex+i] = frame.uvs[i];
        }
    }
    GLint previousBuffer{};
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_textureIndexBuffer);
    glBufferSubData(GL_ARRAY_BUFFER, 0, indices.size()*sizeof(uint32_t), indices.data());
    glBindBuffer(GL_ARRAY_BUFFER, m_uvBuffer);
    glBufferSubData(GL_ARRAY_BUFFER, 0, uvs.size()*sizeof(glm::vec2), uvs.data());
    glBindBuffer(GL_ARRAY_BUFFER, previousBuffer);
}

bool GLTrackModel::GenBuffers() {
    auto const trackGeometry = dynamic_cast<LibOpenNFS::TrackGeometry *>(this);

    glGenVertexArrays(1, &VertexArrayID);
    glBindVertexArray(VertexArrayID);
    // 1st attribute buffer : Vertices
    glGenBuffers(1, &m_vertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, m_vertices.size() * sizeof(glm::vec3), m_vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0,              // attribute
                          3,              // size
                          GL_FLOAT,       // type
                          GL_FALSE,       // normalized?
                          0,              // stride
                          (void *)nullptr // array buffer offset
    );
    glEnableVertexAttribArray(0);
    // 2nd attribute buffer : UVs
    glGenBuffers(1, &m_uvBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_uvBuffer);
    glBufferData(GL_ARRAY_BUFFER, m_uvs.size() * sizeof(glm::vec2), m_uvs.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1,              // attribute
                          2,              // size
                          GL_FLOAT,       // type
                          GL_FALSE,       // normalized?
                          0,              // stride
                          (void *)nullptr // array buffer offset
    );
    glEnableVertexAttribArray(1);
    // 3rd attribute buffer : TrackModel Normals
    glGenBuffers(1, &m_normalBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_normalBuffer);
    glBufferData(GL_ARRAY_BUFFER, m_normals.size() * sizeof(glm::vec3), m_normals.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(2,              // attribute
                          3,              // size
                          GL_FLOAT,       // type
                          GL_FALSE,       // normalized?
                          0,              // stride
                          (void *)nullptr // array buffer offset
    );
    glEnableVertexAttribArray(2);
    // 4th attribute buffer : Texture Indices
    glGenBuffers(1, &m_textureIndexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_textureIndexBuffer);
    glBufferData(GL_ARRAY_BUFFER, trackGeometry->m_textureIndices.size() * sizeof(uint32_t), trackGeometry->m_textureIndices.data(),
                 GL_STATIC_DRAW);
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_INT, 0, (void *)nullptr);
    glEnableVertexAttribArray(3);
    // 5th attribute buffer : NFS Shading Data
    glGenBuffers(1, &m_shadingDataBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_shadingDataBuffer);
    glBufferData(GL_ARRAY_BUFFER, trackGeometry->m_shadingData.size() * sizeof(glm::vec4), trackGeometry->m_shadingData.data(),
                 GL_STATIC_DRAW);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 0, (void *)nullptr);
    glEnableVertexAttribArray(4);
    // 6th attribute buffer : Debug Data
    // Normals
    glGenBuffers(1, &m_debugBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_debugBuffer);
    glBufferData(GL_ARRAY_BUFFER, trackGeometry->m_debugData.size() * sizeof(uint32_t), trackGeometry->m_debugData.data(), GL_STATIC_DRAW);
    glVertexAttribIPointer(5, 1, GL_UNSIGNED_INT, 0, (void *)nullptr);
    glEnableVertexAttribArray(5);
    // Lets not affect any state
    glBindVertexArray(0);
    return true;
}
