#include "VehicleParticleRenderer.h"
#include "../Config.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <numbers>

namespace OpenNFS {
    VehicleParticleRenderer::VehicleParticleRenderer() {
        m_shaders.SetVersion(ONFS_GL_VERSION);
        m_shaders.SetPreambleFile(SHADER_PREAMBLE_PATH);
        m_program = m_shaders.AddProgramFromExts({"../shaders/VehicleParticle.vert", "../shaders/VehicleParticle.frag"});
        m_shaders.UpdatePrograms();
    }
    VehicleParticleRenderer::~VehicleParticleRenderer() {
        glDeleteTextures(1, &m_texture); glDeleteBuffers(1, &m_buffer); glDeleteVertexArrays(1, &m_vao);
    }
    void VehicleParticleRenderer::Load(LibOpenNFS::ParticleAssets const &assets) {
        constexpr unsigned Size = 32; // Original tyre sprites; smaller spark images are expanded.
        glGenTextures(1, &m_texture); glBindTexture(GL_TEXTURE_2D_ARRAY, m_texture);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, Size, Size, assets.images.size(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        std::vector<std::uint8_t> pixels(Size * Size * 4);
        for (unsigned layer = 0; layer < assets.images.size(); ++layer) {
            auto const &image = assets.images[layer];
            std::fill(pixels.begin(), pixels.end(), 0);
            if (image.width && image.height)
                for (unsigned y = 0; y < Size; ++y)
                    for (unsigned x = 0; x < Size; ++x) {
                        auto const source = ((y * image.height / Size) * image.width + x * image.width / Size) * 4;
                        std::copy_n(image.rgba.data() + source, 4, pixels.data() + (y * Size + x) * 4);
                    }
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, Size, Size, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    void VehicleParticleRenderer::Render(BaseCamera const &camera, VehicleParticles const &system, FogParameters const &fog) {
        if (!system.ActiveCount() || !m_program || !*m_program) return;
        struct Vertex { glm::vec3 position, uv; glm::vec4 colour; float additive; };
        std::vector<VehicleParticle const *> sorted;
        for (auto const &particle : system.Particles()) if (particle.remaining) sorted.push_back(&particle);
        auto const &view = camera.viewMatrix;
        auto depth = [&](auto const *p) { return -(view * glm::vec4(p->position, 1)).z; };
        std::stable_sort(sorted.begin(), sorted.end(), [&](auto a, auto b) { return depth(a) > depth(b); });
        glm::vec3 const right{view[0][0], view[1][0], view[2][0]}, up{view[0][1], view[1][1], view[2][1]};
        std::vector<Vertex> vertices;
        vertices.reserve(sorted.size() * 6);
        for (auto const *p : sorted) {
            float const angle = p->turns * 2.f * std::numbers::pi_v<float>;
            auto const x = (right * std::cos(angle) + up * std::sin(angle)) * p->size;
            auto const y = (up * std::cos(angle) - right * std::sin(angle)) * p->size;
            glm::vec3 const corners[]{p->position - x + y, p->position - x - y, p->position + x - y, p->position + x + y};
            glm::vec2 const uv[]{{0,0},{0,1},{1,1},{1,0}};
            for (unsigned i : {0u,1u,2u,0u,2u,3u})
                vertices.push_back({corners[i], {uv[i], float(p->type)}, p->colour, system.Assets().definitions[p->type].additive ? 1.f : 0.f});
        }
        GLint program, vao, buffer, active, texture, srcRgb, dstRgb, srcAlpha, dstAlpha, equationRgb, equationAlpha;
        GLboolean depthMask;
        bool const blend = glIsEnabled(GL_BLEND), cull = glIsEnabled(GL_CULL_FACE), depthTest = glIsEnabled(GL_DEPTH_TEST);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer); glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &texture);
        glGetIntegerv(GL_BLEND_SRC_RGB, &srcRgb); glGetIntegerv(GL_BLEND_DST_RGB, &dstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA, &dstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &equationRgb); glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equationAlpha);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        if (!m_texture) Load(system.Assets());
        if (!m_vao) { glGenVertexArrays(1, &m_vao); glGenBuffers(1, &m_buffer); }
        glBindVertexArray(m_vao); glBindBuffer(GL_ARRAY_BUFFER, m_buffer);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
        for (unsigned attribute = 0; attribute < 4; ++attribute) glEnableVertexAttribArray(attribute);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void *>(offsetof(Vertex, position)));
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void *>(offsetof(Vertex, uv)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void *>(offsetof(Vertex, colour)));
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void *>(offsetof(Vertex, additive)));
        glUseProgram(*m_program); glBindTexture(GL_TEXTURE_2D_ARRAY, m_texture);
        auto const matrix = camera.projectionMatrix * view;
        glUniformMatrix4fv(glGetUniformLocation(*m_program, "viewProjection"), 1, GL_FALSE, glm::value_ptr(matrix));
        glUniformMatrix4fv(glGetUniformLocation(*m_program, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniform1i(glGetUniformLocation(*m_program, "sprites"), 0);
        glUniform1i(glGetUniformLocation(*m_program, "fogEnabled"), fog.enabled);
        glUniform3fv(glGetUniformLocation(*m_program, "fogColour"), 1, glm::value_ptr(fog.colour));
        glUniform1fv(glGetUniformLocation(*m_program, "fogTable"), static_cast<GLsizei>(fog.table.size()), fog.table.data());
        glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
        glDepthMask(depthMask); if (!depthTest) glDisable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE); if (!blend) glDisable(GL_BLEND);
        glBlendFuncSeparate(srcRgb, dstRgb, srcAlpha, dstAlpha); glBlendEquationSeparate(equationRgb, equationAlpha);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture); glActiveTexture(active);
        glUseProgram(program); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, buffer);
    }
}
