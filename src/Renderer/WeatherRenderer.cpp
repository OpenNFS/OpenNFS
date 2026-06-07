#include "WeatherRenderer.h"
#include "../Config.h"
#include <Shared/FSH/FshFile.h>
#include <stdexcept>

namespace OpenNFS {
    WeatherRenderer::WeatherRenderer() {
        m_shaders.SetVersion(ONFS_GL_VERSION);
        m_program = m_shaders.AddProgramFromExts({"../shaders/Weather.vert", "../shaders/Weather.frag"});
        m_shaders.UpdatePrograms();
    }
    WeatherRenderer::~WeatherRenderer() {
        glDeleteTextures(1, &m_particleTexture);
        glDeleteTextures(1, &m_dropTexture);
        glDeleteBuffers(1, &m_buffer);
        glDeleteVertexArrays(1, &m_vao);
    }
    void WeatherRenderer::Load(std::filesystem::path const &path, NFS3::Precipitation type) {
        LibOpenNFS::Shared::FshArchive archive;
        if (!archive.Load(path.string())) throw std::runtime_error("Cannot load weather archive: " + path.string());
        auto const suffix = type == NFS3::Precipitation::Snow ? "2" : "1";
        auto const *particle = archive.GetTexture(std::string("DRP") + suffix);
        auto const *drop = archive.GetTexture(std::string("SPL") + suffix);
        if (!particle || !drop) throw std::runtime_error("Weather archive is missing particle or splash textures");
        GLint previous;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
        auto upload = [](auto const &source, GLuint &texture) {
            if (!texture) glGenTextures(1, &texture);
            auto const pixels = source.ToRGBA();
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, source.Width(), source.Height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        };
        upload(*particle, m_particleTexture);
        upload(*drop, m_dropTexture);
        glBindTexture(GL_TEXTURE_2D, previous);
        m_type = type;
    }
    void WeatherRenderer::Draw(std::vector<Vertex> const &vertices, GLuint texture) {
        if (vertices.empty()) return;
        glBindTexture(GL_TEXTURE_2D, texture);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    }
    void WeatherRenderer::Render(NFS3::WeatherFrame const &frame, std::vector<NFS3::WeatherDropQuad> const &drops,
                                 float width, float height) {
        if (!m_particleTexture || !m_dropTexture || !m_program || !*m_program || width <= 0 || height <= 0) return;
        std::vector<Vertex> particles, splashes;
        auto append = [](std::vector<Vertex> &output, auto const &vertices, unsigned count, float brightness) {
            constexpr unsigned triangles[]{0,1,2,0,2,3};
            constexpr float u[]{0,1,1,0}, v[]{1,1,0,0};
            for (unsigned i = 0; i < (count == 3 ? 3u : 6u); ++i) {
                unsigned const index = triangles[i];
                auto const &p = vertices[index];
                if (!std::isfinite(p.x) || !std::isfinite(p.y)) return;
            }
            for (unsigned i = 0; i < (count == 3 ? 3u : 6u); ++i) {
                unsigned const index = triangles[i];
                auto const &p = vertices[index];
                // Rain's triangle runs from trail tip to the two lower corners.
                float const textureU = count == 3 ? (index == 2 ? 1.f : 0.f) : u[index];
                float const textureV = count == 3 ? (index == 0 ? 1.f : 0.f) : v[index];
                output.push_back({p.x,p.y,textureU,textureV,brightness});
            }
        };
        particles.reserve(frame.particles.size() * 6);
        for (auto const &particle : frame.particles)
            append(particles, particle.vertices, particle.vertexCount, (m_type == NFS3::Precipitation::Snow ? 200.f : 126.f) / 255.f);
        for (auto const &drop : drops) append(splashes, drop.vertices, 4, float(drop.colour & 255) / 255.f);
        GLint program, vao, buffer, activeTexture, texture, srcRGB, dstRGB, srcAlpha, dstAlpha, equationRGB, equationAlpha;
        GLboolean depthMask;
        glGetIntegerv(GL_CURRENT_PROGRAM,&program); glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buffer); glGetIntegerv(GL_ACTIVE_TEXTURE,&activeTexture);
        glGetIntegerv(GL_BLEND_SRC_RGB,&srcRGB); glGetIntegerv(GL_BLEND_DST_RGB,&dstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA,&dstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB,&equationRGB); glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&equationAlpha);
        glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);
        bool const depth=glIsEnabled(GL_DEPTH_TEST), cull=glIsEnabled(GL_CULL_FACE), blend=glIsEnabled(GL_BLEND);
        glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        if (!m_vao) { glGenVertexArrays(1,&m_vao); glGenBuffers(1,&m_buffer); }
        glBindVertexArray(m_vao); glBindBuffer(GL_ARRAY_BUFFER,m_buffer);
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
        glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void *>(2*sizeof(float)));
        glUseProgram(*m_program);
        glUniform2f(glGetUniformLocation(*m_program,"displaySize"),width,height);
        glUniform1i(glGetUniformLocation(*m_program,"weatherTexture"),0);
        glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND);
        // Black-backed original weather textures use additive light. Exact
        // original rasterizer filtering/blend state still needs comparison.
        glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE,GL_ONE);
        Draw(particles,m_particleTexture); Draw(splashes,m_dropTexture);
        glBlendEquationSeparate(equationRGB,equationAlpha); glBlendFuncSeparate(srcRGB,dstRGB,srcAlpha,dstAlpha);
        glDepthMask(depthMask);
        if (depth) glEnable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE);
        if (!blend) glDisable(GL_BLEND);
        glBindTexture(GL_TEXTURE_2D,texture); glActiveTexture(activeTexture);
        glUseProgram(program); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,buffer);
    }
}
